# MB1737 启动、外存和恢复机制

[正式方案](../firmware/hboot1-app.md) · [板卡引脚](hardware.md) · [实板证据](../drivers/validation.md) · [待办](../ROADMAP.md)

本页记录 STM32H7S3L8H6 Rev B 的硬件能力、资料依据和验证条件。BOOT 与 APP 是工程固件，无 AUTOSAR Module ID。下文的 XSPI、XSPIM 为硬件控制器和引脚管理器。ST 原生固件不属于 AUTOSAR BSW。除明确关联实测的条目外，均为资料核对或板级推导。

## 恢复入口如何选择

| 入口 | 能解决什么 | 板级限制和证据 |
| --- | --- | --- |
| ST-LINK / SWD | 在应用无法运行时写片内固件，借助匹配板卡的外部加载器写 NOR | 当前开发板上已实测。需允许调试访问。[操作与回读](../drivers/manual.md#上板和恢复) |
| System Memory Bootloader | 用户 Flash 入口损坏时，在产品状态和启动条件允许时独立进入 ST 引导器，优先评估修复片内 BOOT | [AN2606 Rev 71 表 2、`65](https://www.st.com/resource/en/application_note/an2606-stm32-microcontroller-system-memory-boot-mode-stmicroelectronics.pdf#page=357) 指定 Pattern 17。Open 状态下 BOOT0 拉高复位可选系统引导器，Provisioning 为另一条件。不可推断任意产品状态均可进入。项目未实测 |
| STiRoT | STM32H7S 的片上不可变信任根，可为下一启动阶段提供安全启动和安全更新 | 需用户 Flash 中的 iLoader 和外存管理代码适配板卡，下一阶段加载至 SRAM。需重新评估镜像格式、密钥配置、内存占用和生命周期。[ST 安全机制说明](https://wiki.st.com/stm32mcu/wiki/Security%3ASecurity_features_on_STM32H7RS_MCUs) |
| OEMiRoT | 评估以厂商自有的受保护启动代码作为信任根 | 需单独设计保护、更新和生产配置。现有 CRC 启动器未达到这项要求。未启用或验证 |

### 开发板原生恢复候选

1. 对照 [AN2606 表 149](https://www.st.com/resource/en/application_note/an2606-stm32-microcontroller-system-memory-boot-mode-stmicroelectronics.pdf#page=357) 与[板级接线](hardware.md)。BOOT0 在 CN11.7，默认下拉。B2 是工程按键，不能替代 BOOT0。片内 BOOT 已损坏时，B2 检查代码也无法执行。
2. 首选 CN5 的 ST-LINK VCP。PD8 TX、PD9 RX 与系统引导器 USART3 匹配。原生串口协议使用偶校验，不能用应用的 8N1 回显证明原生恢复可用。板载 VCP 仍依赖 ST-LINK 的 USB 串口桥，但无需通过 SWD 操作目标。
3. AN2606 列出的 USB FS DFU 使用 PM12/PM11，板上 CN2 的 USB HS 数据线为 PM5/PM6。不能直接把 CN2 当作该 DFU 接口。原生 FDCAN2 列出 PB5/PB1，也不能用工程现有的内部回环代替外部接线验证。
4. 首次验收只读核对产品状态、引导条件及接口占用，按板卡电平要求选择硬件复位入口。用串口工具读取引导器版本和芯片 ID，恢复默认启动条件后确认原应用正常。另行验证片内修复和 NOR 修复。系统引导器能通信不代表其原生支持本板 NOR，现有外存恢复证据来自 SWD 加载器。
5. [AN2606 `65.4](https://www.st.com/resource/en/application_note/an2606-stm32-microcontroller-system-memory-boot-mode-stmicroelectronics.pdf#page=363) 指出 xSPICKP 或 FMCCKP 时钟保护可能使软件跳转后的时钟重配挂起。先验证硬件入口，不能把从外存直接跳入系统固件作为已验证恢复方式。

## 片内资源和掉电边界

- [DS14359 `3.3 及工作条件](https://www.st.com/resource/en/datasheet/stm32h7s3l8.pdf#page=26) 列出 64 KiB 用户 Flash、128 KiB 系统 Flash 和 1 KiB OTP。系统区不能分配给用户程序。OTP 只适合评审过的一次性生产数据。板上 U10 eFuse 是供电保护。Option Bytes 控制启动、保护等硬件策略，和循环写入的日志分开管理。
- 当前 MAP 划分 ITCM 64、DTCM 64、AXI 455+1、AHB 32、备份 SRAM 4 KiB。可选 SRAM ECC 会使总容量从 620 降至 548 KiB，VOS High 的 CPU 上限从 600 降至 400 MHz。启用前需重新核对链接边界、内存初始化、总线时钟与外存时序。[DS14359 表 26](https://www.st.com/resource/en/datasheet/stm32h7s3l8.pdf#page=161)
- 暖复位邮箱可评估 NOLOAD SRAM，备份 SRAM 需核对独立供电和保持使能。邮箱必须校验并防止重复消费。已确认槽、剩余试启动次数等断电必需信息不能仅放 RAM。启动前后的跨镜像静态变量不共享。
- MPU 可以约束 CPU 访问。DMA、其他总线主设备、Cache 和预取须单独管理。移动单个函数到 ITCM 不足以保证能安全关闭外存，需同时覆盖常量、调用链、向量和异常入口。

## 外存读写并行及初始化

板上 U18 为 32 MiB MX25UW25645G。XSPI1 和 XSPI2 通过 XSPIM 共享 Port 2 的物理总线。Bank 0～3 偏移依次为 0、8、16、24 MiB。[ST 板级示例地址](https://github.com/STMicroelectronics/STM32CubeH7RS/blob/main/Projects/NUCLEO-H7S3L8/Examples/XSPI/XSPI_NOR_ReadWhileWrite_DTR/Appli/Inc/main.h)

- [ST BOOT 示例](https://github.com/STMicroelectronics/STM32CubeH7RS/blob/main/Projects/NUCLEO-H7S3L8/Examples/XSPI/XSPI_NOR_ReadWhileWrite_DTR/Boot/Src/main.c) 配置两路控制器和共享引脚。ST 的 [HAL_XSPIM_Config](https://github.com/STMicroelectronics/stm32h7rsxx-hal-driver/blob/main/Src/stm32h7rsxx_hal_xspi.c) 会关闭两路 XSPI 后再配置。XIP 期间重调它会中断取指路径。
- [ST APP 示例](https://github.com/STMicroelectronics/STM32CubeH7RS/blob/main/Projects/NUCLEO-H7S3L8/Examples/XSPI/XSPI_NOR_ReadWhileWrite_DTR/Appli/Src/main.c) 单独设置 XSPI1，通过 WRBI、WRCT、WRCF 进行写缓冲操作。目标 Bank 忙时不能普通读取。现有单线普通页编程不能直接视为已验证的后台写入方案。设备各配置寄存器的易失性、忙态限制和跨复位协议恢复仍须核对完整型号资料。[AN6228](https://www.st.com/resource/en/application_note/an6228-how-to-implement-xspi-readwhilewrite-feature-on-stm32-mcus-stmicroelectronics.pdf)
- **XSPI 死锁专题待讲解、待板测。** [ES0596 `2.4.2](https://www.st.com/resource/en/errata_sheet/es0596-stm32h7rxx7sxx-device-errata-stmicroelectronics.pdf#page=16) 适用于本项目 Rev B。下次结合取指和写入的时序图解释总线相互等待、FIFO 空间、MAXTRAN 拆分和写使能限制。验收覆盖双向升级、Cache 未命中、中断压力、复位中断擦写、最大响应延迟及异常恢复。项目尚无此问题已复现或已消除的证据。
