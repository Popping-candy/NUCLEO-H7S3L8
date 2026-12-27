# Hboot1 与 App 启动架构

[开发笔记](../README.md) · [内存与存储](memory-storage.md) · [外设路线图](../ROADMAP.md) · [实施步骤与代码结构](../history/hboot1-implementation.md)

当前实现为 Hboot1 和 App A 单槽启动。下文的维护协议、App B、回滚和后台升级属于设计规划，进度见[路线图](../ROADMAP.md)。

## 方案选择

在片内用户 Flash 放置 **Hboot1**，在板载 32 MiB NOR 放置 **App**。默认开放启动配置下，STM32 复位后从 `0x08000000` 进入 Hboot1。Hboot1 初始化外存、选择并校验镜像，再跳到 App 的复位入口。ST 出厂 System Memory Bootloader 作为独立的维护入口。

第一版从 NOR 直接执行 App（XIP）。向量表、代码、只读常量和已初始化变量的初值存放在 NOR，运行中的变量、栈、堆和 DMA 缓冲区放在片内 RAM。后续可把实测有实时性要求的少量代码放进 ITCM/SRAM。整镜像 LRUN 要占用更多片内 RAM，留给规模已知、确有需求的独立镜像。 [ST AN6101](https://www.st.com/resource/en/application_note/an6101-introduction-to-external-memory-manager-and-external-memory-loader-middleware-for-boot-flash-mcu-stmicroelectronics.pdf) · [NUCLEO-H7S3L8 XIP 模板](https://github.com/STMicroelectronics/STM32CubeH7RS/tree/main/Projects/NUCLEO-H7S3L8/Templates/Template_XIP)

```mermaid
flowchart LR
    R[上电或复位] --> H[片内 Flash 的 Hboot1]
    H --> F[初始化 XSPI2 和 NOR]
    F --> V[选择并校验 App]
    V -->|通过| A[NOR 上的 App Reset_Handler]
    V -->|无可用镜像| U[Hboot1 恢复模式]
    F -->|外存初始化失败| U
    A --> M[初始化 C 运行时及应用模块]
```

本文定义架构和验收边界。片内演示保留在 Debug / Release，Hboot1 和 AppA 各自独立构建。NOR 间接读写已由项目驱动实测。 [外存实测](../history/hboot1-step2.md) · [单槽 XIP 验收](../history/hboot1-step3.md)

## 存储分区提案

| 片内用户 Flash | 范围 | 用途 |
| --- | --- | --- |
| 第 0～6 扇区 | `0x08000000–0x0800DFFF`，56 KiB | Hboot1 向量表、代码和只读内容。链接器和打包检查同时限制镜像范围 |
| 第 7 扇区 | `0x0800E000–0x0800FFFF`，8 KiB | 继续保留 Efls 数据区与现有内容。应用启动和选择恢复路径均可独立于此区 |

前期目标是在 32 KiB 内完成 Hboot1 的读取、校验和跳转，给后续恢复协议留空间。56 KiB 是链接硬边界。栈、静态 RAM 使用以及烧录 ELF 覆盖的实际扇区需单独检查。日常仅写镜像涉及的扇区，烧录策略见[手册](../drivers/manual.md#上板和恢复)。

外存地址由 XSPI2 窗口基址 `0x70000000` 加下表偏移得到。板载 NOR 实际容量为 32 MiB，窗口内超出容量的地址一律拒绝。下表各分区使用左闭右开的区间，按擦除边界对齐。首版只使用 App A，其余从一开始保留。板载 MX25UW25645G 的页编程为 256 B，擦除支持 4 KiB 与 64 KiB，首版使用 4 字节地址命令，尤其要测过 16 MiB 边界。 [板卡硬件](../board/hardware.md) · [ST MX25UW25645G 器件定义](https://github.com/STMicroelectronics/stm32-mx25uw25645g/blob/main/mx25uw25645g.h)

| 分区 | NOR 偏移区间 | 容量 | 写入管理 |
| --- | --- | ---: | --- |
| App A | `[0x00000000, 0x00800000)` | 8 MiB | 初始由 ST loader 烧录。启用 A/B 后由 Hboot1 按槽升级 |
| App B | `[0x00800000, 0x01000000)` | 8 MiB | 后续候选或回退槽 |
| 只读资源 | `[0x01000000, 0x01800000)` | 8 MiB | App 可读。升级时明确资源与 App 的兼容版本 |
| 配置、日志及业务数据 | `[0x01800000, 0x01F00000)` | 7 MiB | App 管逻辑格式，擦写交给片内维护阶段 |
| 启动记录与保留 | `[0x01F00000, 0x02000000)` | 1 MiB | 划出两个独立 4 KiB 扇区保存启动记录，其余保留。由 Hboot1 写入 |

每个 App 槽的前 4 KiB 放镜像头，向量表固定在槽起点加 `0x1000`。A 的向量地址为 `0x70001000`，B 为 `0x70801000`。该间隔满足现有向量表的空间与对齐需求，并使镜像头可用单独擦除扇区管理。普通 Cortex-M 镜像包含绝对地址，启用 B 槽时由同一源码分别链接 A/B 两套产物，并在镜像头记录目标槽。单槽验收时只需构建 A。

镜像头采用显式字节顺序和固定宽度字段，定义魔数、头版本、板型、目标槽、App 版本、启动接口版本、载荷长度、向量偏移、载荷 CRC32 和头校验。打包工具与 Hboot1 共用格式定义及 CRC 测试向量。载荷从向量表起算，包含 NOR 中的代码和初始化数据装载内容。校验时先验证头和范围，再做 CRC。CRC32 可检出意外损坏。接受不可信来源的更新之前，另实现签名验证及防降级策略。

## 启动与交接约定

1. **Hboot1 启动。** 通过自己的 `Reset_Handler` 初始化片内向量、栈和 C 运行时。保存复位原因，配置 LED/B2、DWT、USART3。建立已验证的 MCU 时钟档，保留 HSI 下的诊断能力。B2 在启动时稳定按下可进入维护模式，错误原因通过 LED 和串口输出。
2. **建立外存读路径。** Mcu 负责时钟门控和内核时钟，Port 负责 AF 与电气属性，Xspi 负责 XSPI2/XSPIM 传输，Cdd_Nor 负责 NOR 指令与容量。同时考虑 NOR 冷上电和 MCU 单独复位。先按器件支持的方式识别或恢复可通信的协议，等待仍在运行的擦写在规定时间内结束，再建立读路径。验证冷启动、映射运行后复位以及擦写期间复位后的行为。首版选择实测稳定的保守速率，固定 XSPI 时钟来源和分频。Octal DTR、DQS 和 I/O 补偿在基础读路径稳定后单独验证。 [ST 芯片勘误 ES0596](https://www.st.com/resource/en/errata_sheet/es0596-stm32h7rxx7sxx-device-errata-stmicroelectronics.pdf)
3. **校验并启用执行。** 通过间接读验证镜像头、边界及载荷 CRC。进入只读映射后，对比映射读与间接读。检查初始 MSP 指向 App 链接布局允许的栈区，且满足 8 字节对齐。检查复位向量的 Thumb 位为 1，掩去该位后的地址必须落在本槽允许执行的载荷内。任何一项失败均保留在 Hboot1，报告具体错误。
4. **交接核心状态。** Hboot1 停止自身使用的 SysTick、定时器和 DMA，禁用并清理相关 NVIC 使能与挂起状态，清除外设中断源，完成串口发送。双方约定初始 Cache/MPU 状态，保证 App 取指以及调试读数一致。外存映射建立前，MPU 阻止该窗口被提前访问。映射有效后，按 MPU 区域粒度给当前 App 槽开放执行权限，用高优先级区域将镜像头标为不可执行。其他槽和外存数据区保持不可执行。配置 VTOR、使用屏障，并由无栈尾部的汇编交接设置 MSP、进入 App 的 `Reset_Handler`。App 接管后在自己的中断初始化完成时解除全局屏蔽。
5. **App 启动。** App 建立自己的向量表和 C 运行时。从 NOR 复制自己的 `.data`，清零 `.bss`，然后进入 App 的 `main()`。新增初始化路径从实时 RCC 读回刷新 `SystemCoreClock`，随后初始化 Delay 和外设。禁止直接复用当前 `main()` 里的 `Mcu_ApplyClock()` 提频流程，否则会经过 HSI、停止 PLL，可能改变 XIP 取指所依赖的时钟。外存运行期间，保持 XSPI 的时钟、引脚、协议和映射。 [ST UM3294 §6.30](https://www.st.com/resource/en/user_manual/um3294-getting-started-with-stm32cubeh7rs-for-stm32h7sx7rx-mcus-stmicroelectronics.pdf)

首版通过约定寄存器状态和 RCC 读回完成交接。A/B 阶段若 App 需要启动槽、版本或试运行信息，再增加带版本和校验的 BootInfo。为其在双方链接脚本中预留固定 RAM 区，保证 App 清零 `.bss` 时不会覆盖它。BootInfo 只传递当前启动上下文，持久启动状态由 Hboot1 管理。

## 各模块在哪个阶段使用

| 模块 | Hboot1 | App |
| --- | --- | --- |
| Mcu、Port | 建立系统及 XSPI 时钟、配置 NOR 引脚和 B2/LED/VCP 复用 | 接管已有时钟，初始化其他引脚。为 XIP 保留既有 XSPI 时钟和复用 |
| Delay、Dio、Uart | 启动超时、读取 B2、LED 错误状态、轮询串口诊断，后续支持串口恢复 | 应用时基、GPIO 与日志。业务需要时再加入 UART 中断、DMA 或缓冲 |
| Xspi、Cdd_Nor | Xspi 管控制器与读映射，Cdd_Nor 管器件初始化、间接读、页编程和扇区擦除。恢复维护阶段独占外存 | 通过只读映射访问代码和资源。写操作提交给独立维护流程 |
| Efls | 可选读取独立的板级配置。首版启动不依赖第 7 扇区 | 可选保存低频小数据。当前擦写实现要求 D-Cache 关闭，正式开启缓存后再独立设计和验证 |
| 镜像校验、启动选择 | 首版软件 CRC 和向量检查，后续管理试启动、回滚和恢复 | 完成应用自检后报告确认结果 |
| Wdg、Rtc、Gpt、Icu、Pwm、Adc | 首版用 DWT 和 B2 轮询。引入回滚时加入看门狗 | App 管定时、捕获、PWM、采样及 RTC，按启动约定接续看门狗 |
| I2c、Spi、Can、Usb、Eth、SDMMC | 首版只使用现有 VCP 和 SWD 路径 | 业务驱动、总线和协议栈。可用于记录或传递升级请求 |
| Dma、MPU、Cache | 首版用轮询建立读路径，明确映射和交接状态 | 验证 DMA 可达性、Cache 一致性和缓冲区所有权后启用 DMA。再测 XIP 性能与实时性 |

两套固件分别构建和链接，复用模块源码和寄存器定义，使用独立板级配置和入口。各自拥有静态变量、驱动状态和链接产物。Hboot1 的驱动状态不会自动成为 App 的驱动状态。

## 升级、掉电恢复和数据写入

- **V1 单槽开发版。** 用 SWD 写片内 Hboot1，用已经和本板匹配的 ST 外部 loader 写 App A，再独立校验镜像。Hboot1 的诊断可区分外存初始化失败、空槽、格式或 CRC 错误。失败时保持板载恢复入口，用工具修复后重启。
- **V2 A/B 更新。** App 从 XIP 运行时接收升级请求，重启到片内 Hboot1 维护模式后，由串口流式写入非活动槽。更新按 256 B 页面切分，目标槽擦除、写入、完整读回校验通过后才发布候选记录。写入中断或候选头不完整时继续使用旧的确认槽。
- **试运行与回退。** 每次跳入候选 App 前持久化扣减一次试运行额度并启动看门狗。App 完成最小自检后通过经验证的跨复位邮箱提交确认，再执行受控复位。邮箱带版本、槽及尝试标识。Hboot1 核对当前候选及标识后更新持久记录。邮箱丢失或断电时按未确认处理。额度耗尽时回到原确认槽。两槽都无法校验时进入 Hboot1 恢复。
- **启动记录。** Hboot1 独占双扇区记录，以序号、CRC、最后写入的提交标记选择最新有效状态。换扇区时先写并校验新记录，再回收旧扇区。初始配套烧录应建立已确认槽，普通启动不按最高镜像版本自动选槽。对记录损坏或没有已确认镜像提供可诊断的恢复路径。
- **业务数据。** App 可以从映射区读资源。若业务需要持久写入，首版通过明确的维护请求交给片内代码。持续日志可先选用 SDMMC 等独立存储。后台写入可采用下述跨 Bank RWW 路径，访问目标 Bank 的资源读取须等擦写完成。

### 跨 Bank RWW 与后台升级

板载 MX25UW25645G 支持跨 Bank 并行读和擦写。ST 的 NUCLEO-H7S3L8 示例从 Bank 0 执行 App，同时擦写 Bank 1。示例将 XSPI2 用于 XIP，XSPI1 用于间接操作，XSPIM 把两个控制器复用到板上的同一组 NOR 引脚。正在擦写的 Bank 需等操作完成再访问。两路事务共享串行总线，后台擦写时还需测取指和中断延迟。 [Macronix 产品目录](https://www.macronix.com/en-us/products/NOR-Flash/Serial-NOR-Flash) · [ST 板级 RWW 示例](https://github.com/STMicroelectronics/STM32CubeH7RS/tree/main/Projects/NUCLEO-H7S3L8/Examples/XSPI/XSPI_NOR_ReadWhileWrite_DTR) · [ST AN6228](https://www.st.com/resource/en/application_note/an6228-how-to-implement-xspi-readwhilewrite-feature-on-stm32-mcus-stmicroelectronics.pdf)

| NOR 物理 Bank | 器件内偏移 | XSPI2 映射地址 |
| --- | --- | --- |
| Bank 0 | `0x00000000–0x007FFFFF` | `0x70000000–0x707FFFFF` |
| Bank 1 | `0x00800000–0x00FFFFFF` | `0x70800000–0x70FFFFFF` |
| Bank 2 | `0x01000000–0x017FFFFF` | `0x71000000–0x717FFFFF` |
| Bank 3 | `0x01800000–0x01FFFFFF` | `0x71800000–0x71FFFFFF` |

Bank 边界由 NOR 器件确定。STM32 固定的映射窗口基址分别为 XSPI2 的 `0x70000000` 和 XSPI1 的 `0x90000000`。当前设计通过 XSPI2 映射整颗有效容量，XSPI1 在 RWW 方案中通过命令传入器件内偏移。App A/B 是软件分区，目前恰好对应 Bank 0/1。切换启动槽时，Hboot1 选择该槽自己的向量表和入口。 [ST 示例中的 Bank 地址](https://github.com/STMicroelectronics/STM32CubeH7RS/blob/main/Projects/NUCLEO-H7S3L8/Examples/XSPI/XSPI_NOR_ReadWhileWrite_DTR/Appli/Inc/main.h) · [ST AN5050 §2.2.3](https://www.st.com/resource/en/application_note/dm00407776-octospi-interface-on-stm32-microcontrollers-stmicroelectronics.pdf)

先实现片内维护模式，建立无 App 也能恢复的路径。RWW 验证通过后，可让 App 负责网络下载和非活动槽擦写，Hboot1 继续负责候选镜像复核、启动选择、试运行确认和回退。App 完成写入并读回后提交候选信息，Hboot1 在复位后验证并试启动。验收需覆盖 A 写 B、B 写 A，以及取指和资源读取避开正在擦写的 Bank。业务数据与启动记录同在 Bank 3，需协调擦写与读取。板级示例证明了硬件路径，本项目仍需验证控制器仲裁、缓存、复位后的协议状态和掉电恢复。

## 开发顺序与验收

| 阶段 | 交付 | 验收 |
| --- | --- | --- |
| 1. 外存读通 | `Xspi`、`Cdd_Nor`、时钟与复用配置 | JEDEC ID/SFDP、间接读，与现有备份对比。验证 16 MiB 边界及容量末端。只在备份后选定的实验区验证擦写、跨页编程和超时 |
| 2. 单槽 XIP | 独立的 Hboot1 与 App A 构建、链接脚本及镜像打包工具 | 检查 ELF/MAP 装载段、入口和镜像上限。真断电冷启动后看到 Hboot1、App 两段串口日志，能在两套 ELF 中对应断点。覆盖无镜像、CRC 错、非法向量、B2 维护和 MCU 复位 |
| 3. 可恢复升级 | App B、镜像选择、双扇区状态、看门狗、串口恢复 | 在擦除、编程、验证和提交记录各阶段注入断电。测试候选成功确认、启动失败回滚、邮箱丢失及双槽无效 |
| 4. 应用扩展 | I2c、Spi、Gpt/Adc/Pwm，再扩展 CAN、USB、以太网与 DMA | 从外存运行时检查时钟、GPIO、串口、DMA 缓冲一致性、响应时延及冷启动回归 |

单槽 XIP 通过后，如果近期要验证固件更新，优先实现 A/B；只开发板上业务功能时，可先继续完善 App 驱动。首个 App 直接迁移当前流水灯和 USART3 回显，分别观察 Hboot1 与 App 的日志。这样可以用已验证的应用行为定位问题落在外存初始化、镜像加载还是启动交接。
