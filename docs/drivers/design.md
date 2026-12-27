# H7Drivers 驱动包设计

[配置与回调约束](integration.md) · [操作手册](manual.md) · [测试证据](validation.md) · [需求与检查](trace.md) · [项目首页](../../README.md)

本文描述当前代码。APP 使用外置 NOR 作为标准存储驱动主设备的[目标架构](../firmware/hboot1-app.md#标准存储接口与迁移)仍待实现，现有片内接口地址保持不变。

## 适用范围

目标为 NUCLEO-H7S3L8，STM32H7S3L8H6，Cortex-M7 单核特权态，GCC C11。板级配置按 MB1737-H7S3L8-B02，硅片实测 Rev B。选取 AUTOSAR Classic R24-11 的接口和行为作为设计基线。仅覆盖下表中的能力。配置结构、回调绑定和工程集成由本项目定义。交付定位为板级开发与集成验证，不能据此声明 AUTOSAR 一致性、车规器件资格、ASIL 等级或量产放行。

## 组件和数据流

```text
片内 main                  Hboot1 → App A
    └── NucleoDemo ←───────────────┘
        ├── Gpt → TIM2/TIM5      Icu → EXTI13
        ├── Cdd_Vcp → Uart → USART3
        └── Port + Dio → GPIO
独立调用方
    ├── Adc / Pwm / Ocu / Wdg / Can / Eth / Spi
    ├── Fls / Mem / Cdd_Record / Efls → Efls_Drv → 片内扇区 7
    ├── Cdd_Nor → Xspi → MX25UW25645G
    └── Cdd_Lan8742 / Cdd_I2c
共享服务     Mcu、Det、SchM、Crc、Delay、Platform_Types
```

[构建清单](../../cmake/drivers.cmake) 将驱动和板级配置编译为 `libH7Drivers.a`。启动、向量表、链接脚本、主循环和镜像选择留在应用。链接器按节回收未引用的模块。底层寄存器封装沿用现有 DRV/REG，新增模块将专用状态与寄存器访问放在同一编译单元，定时器共用寄存器定义。向量表使用弱默认处理函数，引用模块初始化 API 后，其实现对象提供同名强中断入口。

## 配置和运行约束

- [板级配置](../../Board/DriverConfig.json) 由[生成器](../../tools/configure-drivers.cjs) 按 [JSON Schema](../../Board/DriverConfig.schema.json) 及跨字段规则校验。CMake 在配置阶段生成 `generated/Driver_Cfg.h`，修改配置或生成器后重新生成。引脚只接受本板支持的路线，检查重复信号、越界参数、拼写错误和看门狗周期关系。板级常量见 [Board_Drivers.c](../../Board/Board_Drivers.c)、[Board_Spi.c](../../Board/Board_Spi.c) 和 [Port_PBcfg.c](../../Board/Port_PBcfg.c)。测试镜像使用固定向量，不随应用负载设置改变。
- 默认 HSE 24 MHz，PLL1 目标 600 MHz，HCLK 300 MHz，PCLK1 150 MHz。仅支持项目已有的 APB1 /1、/2 分频组合，TIM2/3/4/5/6/15 以 1 MHz 计数。TIM12 CH1 接 HSI/1024，周期和时间戳以 4 MHz 采集。保持 HSI 作为 CLKP 和 I²C1 的来源。定时器、串口、CAN 和存储作业期间不得切换根时钟。600 MHz 档的 SRAM ECC 约束及回退见 [Mcu](../firmware/mcu-clock.md)。根时钟仅允许启动阶段修改。运行期门控由各驱动在独占或临界区内操作。
- 所有实例静态分配。初始化、去初始化、传输和主函数由同一前台任务串行调用。各模块不支持任意多任务并发。`SchM_Enter/Exit` 保存并恢复 PRIMASK，支持嵌套，只用于本核可屏蔽中断。NMI、HardFault、DMA 仍能运行。该实现未接入 OS 或 RTE 的 SchM。
- TIM2/4/5/6/12/15、EXTI13 和 SPI1 分别为 IRQ 51/53/54/55/113/116、29 和 58，优先级字节 `0x80`。定时器中断回调只更新标志、计数或时间戳。SPI 根据异步模式在主循环或 IRQ58 通知。不得在回调内擦写、等待串口或重新初始化外设。ADC、Fls、CAN 和以太网回调由主函数或轮询 API 同步调用，须在返回前消费借用的数据。
- Det 使用 16 条静态循环记录，保存序号、模块、实例、服务、错误、开发/运行/瞬态分类。覆盖最旧记录。复位或 Det_Init 后清空，Det_Init 后立即记录。Det_Start 保留为空操作。无持久化、Dem、外部看门狗或安全状态管理。超时由 DWT 或有限次寄存器轮询控制，循环上限不能作为精确时限。

## 模块与标准差距

| 模块 | 已实现的配置 | 限制及需补充的证据 |
| --- | --- | --- |
| [Mcu](https://www.autosar.org/fileadmin/standards/R24-11/CP/AUTOSAR_CP_SWS_MCUDriver.pdf) | 时钟选择、PLL 分配、复位、两段应用 RAM 初始化和 WFI 浅睡眠 | 深睡眠、时钟故障监视及复位原因完整验证待补。复位位可能累积，按看门狗、软件、上电、欠压、引脚的顺序解码 |
| [Port](https://www.autosar.org/fileadmin/standards/R24-11/CP/AUTOSAR_CP_SWS_PortDriver.pdf) / [Dio](https://www.autosar.org/fileadmin/standards/R24-11/CP/AUTOSAR_CP_SWS_DIODriver.pdf) | 批量校验、方向变更、方向刷新、通道/端口/组、掩码及翻转 | 仅 LD1 组。动态 AF 使用项目扩展。单通道输入写预装 ODR。Port_Init 需要显式配置表 |
| [Gpt](https://www.autosar.org/fileadmin/standards/R24-11/CP/AUTOSAR_CP_SWS_GPTDriver.pdf) | 两个 32 位通道，连续/单次、通知、已过/剩余时间、停止保留计数 | 最小间隔 100 µs。没有唤醒和预定义定时器。长临界区可合并更新中断 |
| [Ocu](https://www.autosar.org/fileadmin/standards/R24-11/CP/AUTOSAR_CP_SWS_OCUDriver.pdf) | TIM15 两路比较、绝对和相对阈值、通知 | 只用内部事件，无输出引脚。目标与读数同 tick 时保守返回区间外 |
| [Icu](https://www.autosar.org/fileadmin/standards/R24-11/CP/AUTOSAR_CP_SWS_ICUDriver.pdf) / [Pwm](https://www.autosar.org/fileadmin/standards/R24-11/CP/AUTOSAR_CP_SWS_PWMDriver.pdf) | B2 锁存、TIM12 周期与占空比测量、时间戳、边沿计数，LD2 PWM 联合预装载和边沿通知 | 内部信号互斥，无外部捕获和唤醒，停用 PWM 后重新初始化 Port 恢复 Dio |
| [Adc](https://www.autosar.org/fileadmin/standards/R24-11/CP/AUTOSAR_CP_SWS_ADCDriver.pdf) | 单组、软件或 TIM3 触发、校准、单轮缓冲、复制或指针读取、完成通知 | 两个内部通道顺序采样，轮询推进。无 DMA 连续流和外部通道 |
| [Wdg](https://www.autosar.org/fileadmin/standards/R24-11/CP/AUTOSAR_CP_SWS_WatchdogDriver.pdf) | IWDG 快慢两档，独立 TIM6 扣减喂狗授权 | 启动后禁止关闭。LSI 误差、极限温度、窗口模式和任务监控待验证 |
| [Spi](https://www.autosar.org/fileadmin/standards/R24-11/CP/AUTOSAR_CP_SWS_SPIHandlerDriver.pdf) | Level 2 子集，8 位全双工，同步、异步轮询和 IRQ，EB/IB、2 作业和 3 序列，支持取消和通知 | 仅 SPI1 主机，单设备配置，不可抢占序列，不支持并发同步请求，无 DMA、Dem 或外部从机实测 |
| [Can](https://www.autosar.org/fileadmin/standards/R24-11/CP/AUTOSAR_CP_SWS_CANDriver.pdf) | FDCAN1 Classic、FD、FD+BRS 内部回环，标准/扩展 ID，单个在途请求，模式和收发轮询 | 仅回环，HSE 24 MHz，仲裁 500 kbit/s，BRS 数据相位 2 Mbit/s。未接 CanIf、收发器，未验证总线关闭恢复 |
| [Eth](https://www.autosar.org/fileadmin/standards/R24-11/CP/AUTOSAR_CP_SWS_EthernetDriver.pdf) | MAC 内部回环，1 队列，收发各 4 个 DMA 描述符，缓冲申请、撤销预借、确认及接收 | D-Cache 必须关闭。无外部数据通路、EthIf、VLAN 或时间同步。PHY 管理由 CDD 实现 |
| [Mem](https://www.autosar.org/fileadmin/standards/R24-11/CP/AUTOSAR_CP_SWS_MemoryDriver.pdf) | 固定物理区、读、单页写、整区擦除、判空、错误传播和作业结果 | 单实例。无硬件 ECC 测试、硬件暂停或动态加载 |
| [Fls](https://www.autosar.org/fileadmin/standards/R24-11/CP/AUTOSAR_CP_SWS_FlashDriver.pdf) | 单作业、擦写读、比较、判空、取消、结果和通知 | R24-11 中已标过时的传统 Fls 接口。未实现 MemAcc、Fee、NvM、并发调度和掉电事务 |
| [Crc](https://www.autosar.org/fileadmin/standards/R24-11/CP/AUTOSAR_CP_SWS_CRCLibrary.pdf) / [Det](https://www.autosar.org/fileadmin/standards/R24-11/CP/AUTOSAR_CP_SWS_DefaultErrorTracer.pdf) | CRC8/H2F、16/ARC、32/P4、64，三类错误记录 | 七种软件算法、两种硬件扩展，软件服务要求数据指针有效。DET 已审查部分服务，项目扩展使用本地编号 |
| CDD | VCP 收发队列、板载 NOR、LAN8742A 管理、I²C1、追加记录、RTC 只读接管、异常现场记录 | 板级 API，未生成 RTE 端口。Delay、Uart、Xspi、Efls 为硬件支持层 |

## 状态、缓冲和失败处理

1. Gpt 保存目标值、运行位、通知位和停止快照。重复启动运行中的通道报运行错误并保持原配置。单次溢出先固定已过值为目标值，再调用通知。禁用通知仍维护通道状态。
2. Adc 从 IDLE 进入 BUSY，每次前台检查 EOC/EOS，通过临时数组收齐两次转换后才发布结果。若 ADSTP 超时则锁存停止请求，后续轮询不再发布结果，须重试对应停止接口。读取成功返回 IDLE。一次采样超过检查预算时停止并上报。未完成的组不会向目标缓冲发布半组数据。
3. Fls 同一时间只接受一项请求。默认模式读、比较和判空每轮最多 128 B，快速模式 512 B。写操作分轮预检整个目标后，每轮编程上限分别为 16 B 和 64 B。擦除在一轮内同步操作一扇区。Fls_MainFunction 仍可能阻塞，Efls 擦写有长临界区。取消仅阻止后续轮次，已经编程的内容不会撤销。Mem、Efls、Fls 和 Cdd_Record 共用单个跨轮次占用标志。终态释放并清空内部地址和缓冲指针后再通知。中断停顿、喂狗时限与擦写最长耗时须联合评估。
4. CAN 的消息 RAM 从 `0x4000AC00` 起，RX FIFO0 和 TX 区分别从第 44、158 个 32 位字开始。发送时复制数据，接收回调收到的是临时缓冲。Eth 的描述符和帧缓冲位于 AXI SRAM，32 字节对齐，DMB 后移交 OWN。每次只借出一个发送缓冲。接收回调返回后缓冲立即归还 DMA。拒绝在启用 D-Cache 的情况下启动。
5. NOR 间接访问、XIP 映射互斥。App 的 BSS 与启动器独立，AppA 归档编译期固定保护，通用归档通过 VTOR 判断外存执行，拒绝重配 PLL、XSPI2 时钟、NOR 和 GPIO N。安装版通用静态库在自行搬移向量表时必须用 AppA 目标重新编译。Hboot1 验证镜像范围、向量、头和载荷 CRC，App A 核对 MPU 后仅把区域 2 改为可缓存只读并开启 I-Cache。区域 3 仍禁止头区执行。CRC 只能检测损坏，不提供真实性或防回滚。

## 链接分段和故障现场

[MemMap.h](../../Inc/MemMap.h) 采用 [AUTOSAR Memory Mapping](https://www.autosar.org/fileadmin/standards/R24-11/CP/AUTOSAR_CP_SWS_MemoryMapping.pdf) 的成对开始与结束请求。当前为 GCC 工程子集，声明须附 `MCAL_SECTION`，尚未生成标准的模块专属映射头。预处理器检查重复开启、未匹配的结束及同一请求多选。单独缺失文件结尾的结束标记仍需代码评审。

| 请求族 | 链接输出及使用者 | 启动行为 |
| --- | --- | --- |
| EFLS_*_SEC_CODE_RAM | .RamFunc，片内擦写控制例程 | 与 .data 连续复制，ELF 只读可执行 |
| MCU_*_SEC_VAR_CLEARED_32 | .mcal_ram，两段 256 B 应用缓冲 | 启动清零，按段显式填充并读回核对 |
| ETH_*_SEC_VAR_CLEARED_DMA | .mcal_dma，AXI SRAM 中的描述符与帧 | 32 B 对齐，包含在 _sbss 至 _ebss 清零范围。仍要求关闭 D-Cache |
| CDD_FAULT_*_SEC_VAR_NO_INIT_32 | .fault_record，DTCM 低地址 | 不复制、不清零，跨镜像共享版本及 CRC |

[FaultEntry.S](../../Src/FaultEntry.S) 为 HardFault、MemManage、BusFault 和 UsageFault 提供强入口，切换到专用 448 B MSP 后调用 [Cdd_Fault_Save](../../Drivers/Cdd_Fault/Cdd_Fault.c)。当 EXC_RETURN 对应 MSP、基本或浮点扩展栈帧整体位于已知主栈且未出现压栈、退栈和延迟保存错误时，保存 PC、LR、xPSR。故障寄存器包括 CFSR、HFSR、MMFAR、BFAR，后两个地址必须结合 CFSR 的 MMARVALID 和 BFARVALID 判断。先使旧标志失效，写入版本、数据与 CRC32P4，屏障后最后提交标志。默认停在 Cdd_Fault_Stop，专用测试覆盖该弱入口请求复位。此功能依赖处理器还能从当前映像取指、访问 DTCM 和执行异常入口。不能保证在电源丢失、二次异常、NMI、外存总线失效或存储损坏时留下记录。

[内存审计](../../tools/audit-memory.cjs) 检查 ELF 分段、故障向量和 DTCM 边界。[栈估算](../../tools/stack-report.cjs) 汇总 GCC 的可见调用链。McalBoardTest 绑定定时器、EXTI、ADC、Spi、Can、Eth、Det 钩子及版本函数表。EflsBoardTest 绑定 Fls 完成和错误通知。关联按源文件后缀和函数名核对。Can、Eth、Det、Fls 各按源码中的防重入标志建模。嵌套调用仍累计入口和所有直接调用的帧，只有进入同组回调后的再次分发被排除。其余递归、找不到绑定或出现歧义时报告错误。估算值为 main 可见最深路径加最大的已链接强外设中断路径，再加 108 B 异常压栈预算，考虑扩展浮点上下文和对齐字。单独列出启动和故障记录函数。未解析的库函数、函数指针、编译器未建模的汇编、尾调用和中断嵌套需要单独评审。启动早期和专用故障栈都不能从主程序栈水位推断。

时钟、寄存器和处理器依据见 [ST H7RS 驱动](https://github.com/STMicroelectronics/stm32h7rsxx-hal-driver)、[Cortex-M7 编程手册 PM0253](https://www.st.com/resource/en/programming_manual/dm00237416-stm32f7-series-and-stm32h7-series-cortexm7-processor-programming-manual-stmicroelectronics.pdf) 和[存储布局](../firmware/memory-storage.md)。

## 物理存储驱动

[Mem](../../Drivers/Mem/Mem.c) 使用[通用模块表](https://www.autosar.org/fileadmin/standards/R24-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=97)中的模块号 91。地址与作业结果采用 [Memory Access](https://www.autosar.org/fileadmin/standards/R24-11/CP/AUTOSAR_CP_SWS_MemoryAccess.pdf) 定义的 32 位地址选项及六个结果值。MemAcc_GeneralTypes.h 只定义共享类型。服务不可用的数值 2 为本项目约定。Fls 和 Mem 入口独立，均直接使用 Efls_Drv。不会把 Fls 的偏移直接当成物理地址。

`Mem_Init(NULL)` 检查链接区起点，页和扇区几何在编译时核对。提交前先检查实例、地址、长度、缓冲，再取得与 Fls、Efls、Cdd_Record 共用的互斥标志。请求合法后发布 PENDING。主函数执行一次底层操作，然后清空请求、发布结果并释放。空闲时的反初始化和错误上报不会释放另一条路径占用的资源。保留板级 Efls 的预检与读回校验，和 SWS_Mem_00088 对验证责任的划分有差异。

不提供多实例、动态装载、供应商命名变体、硬件挂起、系统级 ECC 检测与恢复。软件错误传播测试只覆盖调度前的取消与结果更新。单次物理擦写仍可能长时间阻塞。现阶段仅在片内镜像实测。AppA 的链接脚本同样导出片内区域符号，示例未使用这些服务。

## SPI 调度及错误路径

队列只存每个序列的状态和两个作业的占用位。两个独立作业都等待时，0 优先于 1。序列 2 一次申请两个作业，直到结束才释放。一次服务至多推进一个作业。同步调用复用同一状态机。SPI1 中断和轮询不能同时推进数据，前台在短临界区更改请求、模式和缓冲关系。中断模式下周期监督只触发服务中断，不直接搬运数据。IRQ 入口、配置与片选函数分别位于驱动和板级独立目标文件中。未引用 Spi 的普通镜像无须链接中断处理程序。

硬件错误和服务超时使当前序列失败，独立序列仍可继续。跳过的作业保留原结果。Det 运行错误 0x80 为项目扩展。尚未实现 Dem 事件接口、任意任务并行、复杂调度或外部片选时间保证。内部缓冲和通知的契约见[集成说明](integration.md#spi1-调度)。

## 量产前需关闭的差距

[后续开发与验收清单](../ROADMAP.md)

尚缺具体 ECU 需求、目标芯片订货等级及勘误评审、全量 ECUC 定义和 ARXML 互操作、完整 MemMap 工具链、SWS 逐条追踪、适配实际 OS/RTE/BSW 的并发保护、MISRA C 审核与偏差记录、代码覆盖和独立验证、故障注入与长期压力、WCET/栈上界、EMC 与环境验证。未评估 ISO 26262 安全生命周期。未实现的 LIN、FlexRay、USB、SDMMC、RTC 冷启动与校时等不能从现有 API 推断支持。后续按目标 ECU 和台架确定选装范围。

寄存器依据为 [RM0477](https://www.st.com/resource/en/reference_manual/rm0477-stm32h7rx7sx-armbased-32bit-mcus-stmicroelectronics.pdf)、[DS14359](https://www.st.com/resource/en/datasheet/stm32h7s3l8.pdf)、[UM3276](https://www.st.com/resource/en/user_manual/dm01032590.pdf)、[ST CMSIS 器件头](https://github.com/STMicroelectronics/cmsis-device-h7rs/blob/main/Include/stm32h7s3xx.h) 及 [ST H7RS 驱动](https://github.com/STMicroelectronics/stm32h7rsxx-hal-driver)。本项目不依赖 ST HAL 源码构建。
