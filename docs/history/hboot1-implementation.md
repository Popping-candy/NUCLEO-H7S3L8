# Hboot1 与 App 实施计划

[启动架构与分区](../firmware/hboot1-app.md) · [外设路线图](../ROADMAP.md) · [现有测试](../../tests/README.md)

本文保留初版设计。外存 Fls 现称 Cdd_Nor，阶段 4、5 尚未交付。当前接口、分区与烧录步骤见[驱动手册](../drivers/manual.md)。

## 目标与首版范围

第一版交付片内 Hboot1 和外置 App A。Hboot1 从片内 `0x08000000` 启动，配置 XSPI2，检查镜像后跳到 `0x70001000` 的 App 向量表。App 迁移现有流水灯和 USART3 回显。首次分开烧录使用 SWD 和 ST 板级外部 loader。单槽冷启动通过后，再实现 Hboot1 维护升级和 A/B 回滚。跨 Bank 后台升级安排在 A/B 验收之后。 [架构与地址表](../firmware/hboot1-app.md) · [ST 板级 XIP 模板](https://github.com/STMicroelectronics/STM32CubeH7RS/tree/main/Projects/NUCLEO-H7S3L8/Templates/Template_XIP)

## 代码结构

下列路径说明各阶段的代码职责。现有 `Src/main.c` 和片内调试预设用于在迁移期间回归，`tests/efls/` 继续使用自己的测试入口。

```text
Src/
  startup_stm32h7sxx.S            复用向量表定义与 C 运行时启动代码
  sysmem.c、syscall.c            各镜像按需复用
  main.c                        现有片内演示入口，供迁移期间对照
Hboot1/
  main.c                        启动顺序、失败诊断与恢复入口
  BootImage.c                   校验镜像头、CRC、地址范围和向量
  BootJump.S                    设置核心状态后跳到 App Reset_Handler
  BootState.c、BootUpdate.c     A/B 阶段加入，管理试启动、确认、回滚和维护写入
App/
  main.c                        App 外设初始化、流水灯与回显
  Update.c                      RWW 阶段加入，下载、写入并校验非活动槽
Board/
  NucleoXspi.c                  板载 NOR 引脚
  NucleoConsole.c、NucleoDemo.c VCP 与流水灯演示，按镜像复用
Drivers/
  Mcu、Port、Dio、Delay、Uart、Efls  沿用现有模块
  Xspi/{hal,drv,reg}/           控制器、XSPIM、间接传输和映射状态
  Fls/{hal,drv,reg}/            NOR 复位、器件识别、状态轮询、页编程和擦除
Inc/
  ImageFormat.h                 镜像格式定义与约束
ld/
  Image.ld.in                   按构建预设生成链接参数，复用公共段定义
  MemoryLayout.h.in             生成 C 侧的分区常量
  ImageFormat.h.in              生成镜像头格式常量
tools/
  pack-image.cjs                打包 App 头和载荷，校验产物范围
tests/
  fls/                          外存读写、边界及跨页回归
  boot/                         镜像解析、向量校验、跳转与升级回归
```

### 构建与链接怎么改

- **CMake 按镜像选入口和链接脚本。** 增加 `Hboot1`、`AppA` 预设，A/B 阶段再加 `AppB`。各预设使用独立构建目录，产生各自的 ELF、MAP 和必要的烧录文件。迁移期间保留 `Debug`、`Release`、`EflsBoardTest` 的用法。当前编译和链接配置中绑定了固定目标、链接脚本和 MAP 路径，先把目标名、入口、链接脚本和 MAP 路径设为每镜像参数，再共用 Cortex-M7 编译设置。
- **分区只维护一份。** 在工程内维护一份分区定义，供 CMake 生成 C 常量与链接参数，打包工具使用同一份输入。Hboot1 链接上限为 56 KiB，测试镜像的烧录范围按用途单独检查。App 槽头保留 4 KiB，`AppXip.ld.in` 由 A/B 槽基址生成 `0x70001000` 与 `0x70801000` 的向量地址。通过链接断言约束向量对齐、片内 RAM 区域和装载范围。
- **区分装载地址和运行地址。** App 的 `.data` 在片内 RAM 运行，初值存放在 NOR。打包读取 ELF 的装载地址并包含这段初值，检查载荷起点、终点和空洞，避免把 SRAM 运行地址拼入烧录文件。烧录文件的目标地址是槽基址，调试 ELF 的 App 向量地址是槽基址加 `0x1000`。
- **复用启动汇编，按目标审查 SystemInit。** 当前 `SystemInit()` 只设置 VTOR、FPU 与屏障，可先复用。`Mcu_Init()` 已能从实时 RCC 更新 `SystemCoreClock`，App 入口可沿用。Hboot1 调用 `Mcu_ApplyClock()` 完成有界锁定等待及分配，App 沿用它留下的 PLL、XSPI 与映射。App 栈和堆各有链接边界，预留给 BootInfo 的地址须在双方启动清零范围之外。 [当前启动源码](../../Src/startup_stm32h7sxx.S) · [Mcu 驱动](../../Drivers/Mcu/drv/Mcu_Drv.c) · [ST 时钟交接说明](https://www.st.com/resource/en/user_manual/um3294-getting-started-with-stm32cubeh7rs-for-stm32h7sx7rx-mcus-stmicroelectronics.pdf)
- **Efls 保持片内数据语义。** 首版 App A 无需链接 Efls。日后 App 要用 Efls 时，独立定义片内用户 Flash 与 Efls 的地址符号，保持驱动按片内地址判界，同时验证 RAM 擦写例程和 Cache 约束。 [现有 Efls 实现](../../Drivers/Efls/drv/Efls_Drv.c)

### 模块之间的调用关系

| 调用方 | 负责的接口与状态 |
| --- | --- |
| Hboot1 | 通过 Fls 读镜像，再由 BootImage 校验。通过 Fls 进入 XIP 读映射，配置 MPU 和核心状态后交给 BootJump。Hboot1 管 B2 恢复入口及串口诊断。 |
| Mcu、Port、Board | Mcu 启用 XSPI/XSPIM 门控并提供有效内核时钟。Port 配置 AF 与电气属性。Board 保存板级引脚表和目标配置。 |
| Xspi | 接收控制器实例、命令格式和数据传输请求，管理超时、间接模式及映射模式。 |
| Fls | 管理 MX25UW25645G 的命令、协议状态、容量、页和擦除边界。间接接口接收器件内偏移，执行映射供 App 取指和读取资源。 |
| App | 读取启动后的时钟，初始化自己的业务驱动、中断和应用数据。在 RWW 阶段通过 XSPI1 写非活动槽，使用 XSPI2 保持本槽取指。 |
| BootState、BootUpdate | 持久状态记录、候选确认与回滚归 Hboot1。BootUpdate 负责片内维护写入，App 后台升级复用 Fls、镜像格式和候选交接约定。 |

### 启动接口约定

- Fls 对外使用器件偏移和长度，例如读取 B 槽头使用偏移 0x00800000。BootImage 从分区定义取得槽的物理偏移及 XIP 地址，校验成功后输出 VTOR、MSP 和 Thumb 入口。BootJump 只接收已校验的交接参数，从特权线程模式跳转，设置 MSP 后直接分支。
- 首个 App A 在串口报告实际核心时钟，并用带初值的全局变量和零初始化变量检查 .data 与 .bss。测试版增加一次可控中断，用于核对向量表和中断重新启用。Hboot1 的诊断日志分别记录所选槽及失败阶段。
- 串口恢复、候选更新和回滚继续复用相同镜像格式。A/B 阶段先明确启动记录的写入所有权。App 只通过跨复位邮箱提交候选或确认请求，Hboot1 负责落盘并在复位后处理。


## 按提交推进

| 顺序 | 代码变更 | 完成条件 |
| --- | --- | --- |
| 1. 构建基础 | 参数化 CMake 入口、链接脚本和输出名，建立分区定义、Hboot1 和 App A 两个构建入口 | 三个已有预设回归通过。新 ELF 的向量、装载段、栈和镜像大小检查通过。Hboot1 目标优先控制在 32 KiB，片内硬上限为 56 KiB。 |
| 2. XSPI2 外存间接读写 | 补 Mcu 门控/时钟查询、Port 复用与板级配置。实现 Xspi 轮询及 Fls 初始化、JEDEC ID、SFDP、读、页编程、擦除。 | 先做只读对比。通过 16 MiB 边界和 32 MiB 容量末端校验。再在明确选择并备份的实验扇区验证跨页写、擦除边界和忙超时，读回确认恢复。 |
| 3. 单槽 XIP | 把打包工具接到 App A 构建，加入 BootImage 校验和只读映射。加入 BootJump，清理启动中断状态并交接 VTOR/MSP。迁移 LED/Uart 行为。 | 主机测试覆盖坏头、长度回绕、CRC 错、非法栈和向量。实板核对间接与映射读，断电重上电后观察两段日志，验证 App 的 `.data`、`.bss`、中断和原应用行为。退出调试会话后用 CN5 供电，验证在无 GDB 会话时独立运行。无有效镜像或按 B2 时留在 Hboot1。 |
| 4. 片内维护与 A/B | 加入 App B 链接、Hboot1 串口恢复、双扇区启动状态、试启动次数和确认邮箱，保证看门狗由候选 App 接续。 | 在非活动槽擦写、镜像头发布和状态切换时分别验证掉电。覆盖确认、回滚、双槽失效，以及看门狗复位后的恢复入口。 |
| 5. App 后台升级 | 增加 XSPI1 间接写和 XSPIM 仲裁，App 负责接收和写入。Hboot1 继续负责验证与启动选择。签名和版本策略通过验证后再接受不可信来源的更新。 | A 写 B、B 写 A 均通过，还要覆盖持续取指、只读资源访问、Cache 一致性、中断延迟和更新中断恢复。两个控制器的读写仍受同一 NOR 物理 Bank 和共享总线约束。 [ST 板级 RWW 例程](https://github.com/STMicroelectronics/STM32CubeH7RS/tree/main/Projects/NUCLEO-H7S3L8/Examples/XSPI/XSPI_NOR_ReadWhileWrite_DTR) |

**V1 的结束点是第 3 步。** App 的 I2c、Spi、Gpt、Adc 等业务驱动可以从这一点开始接入。CAN、USB、以太网及 DMA 的配套初始化留在 App 的板级配置和驱动中。Hboot1 随恢复需求增加必要依赖。

首次刷写迁移镜像前核对两个 ELF 的目标地址和擦除边界，备份片内用户 Flash 和外置 NOR。硬件验证以各阶段报告的实测记录为准。 [ST-LINK 调试流程](../toolchain/stlink-gdb-cli.md)

## 阶段报告

- [第 1 步 · CMake 与分区](hboot1-step1.md)
- [第 2 步 · XSPI2 与 Fls](hboot1-step2.md)
- [第 3 步 · App A 单槽 XIP](hboot1-step3.md)
