# H7Drivers · NUCLEO-H7S3L8 驱动包

[进展与规划](docs/ROADMAP.md) · [代码导航](docs/firmware/project-layout.md) · [用户手册](docs/drivers/manual.md) · [架构及 AUTOSAR 差距](docs/drivers/design.md) · [实板验收](docs/drivers/validation.md) · [需求追踪](docs/drivers/trace.md) · [配置与回调约束](docs/drivers/integration.md)

以 AUTOSAR Classic R24-11 为接口基线，在单核裸机环境实现选定的 MCAL 和 CDD 功能。开发验证版，未完成量产或功能安全评定。运行 `.\tools\package.ps1` 可构建源代码、静态库、公开头文件、镜像和资料包。

目标为 MB1737 上的 STM32H7S3L8H6。应用依次点亮、熄灭 LD1、LD2、LD3。Debug / Release 提供片内演示，Hboot1 / AppA 提供片内启动器和外置 NOR 执行的双镜像构建。稳态每步间隔约 1 秒。通过 CN5 的板载 VCP 输出启动信息并进行字节回显。

## 交付状态

2026-12-27 完成 7 项实板回归，包括 MCAL、片内 Flash、看门狗、严格 Det、异常记录、双路径回显和 XIP 保护。CAN、以太网为内部回环。下一阶段优先验证[启动恢复和外置 NOR 标准驱动方案](docs/firmware/hboot1-app.md)，验收条件见[路线图](docs/ROADMAP.md)。

日常上板保留新镜像。仅恢复验收显式使用 `-RestoreFlash`。执行前查看[上板说明](docs/drivers/manual.md#上板和恢复)。

## 模块索引

| 模块 | 当前能力 |
| --- | --- |
| [Mcu](docs/firmware/mcu-clock.md) | 浅睡眠与 RAM 分区初始化，配置 HSE 与 PLL1，默认 CPU 600 MHz，记录时钟与复位诊断，失败时尝试回退 HSI。提供 USART3 时钟使能与频率查询。 |
| [Port / Dio](docs/firmware/autosar-gpio.md) | 数字输入和推挽输出，支持通道、端口、通道组与掩码访问。封装引脚表覆盖 152 个 GPIO 球位，支持指定 AF 和电气属性。 |
| [Uart](docs/firmware/uart.md) | 板载 USART3 VCP，115200 8N1，轮询收发、超时和错误处理。 |
| [Delay](docs/firmware/project-layout.md#阻塞延时) | 基于 DWT 的微秒和毫秒阻塞延时。 |
| [Cdd_Nor / Xspi](Drivers/Cdd_Nor/hal/Cdd_Nor.h) | 板载 32 MiB NOR 的间接读、页编程、4 KiB 扇区擦除，以及 App A 只读映射。 |
| [Efls](docs/firmware/efls.md) | 片内读取、判空、扇区擦除和 16 字节编程。前 56 KiB 用于固件，末尾 8 KiB 用于数据。 |
| Gpt / Ocu / Icu / Pwm / Wdg | 两路计时、两路比较、按键边沿、内部周期与高电平捕获、时间戳、计数、LD2 边沿通知及 IWDG 超时复位 |
| Adc / Spi / Cdd_I2c | ADC1 软件与 TIM3 触发内部组、同步和异步 SPI 主机和 I²C1 组合读写 |
| Can / Eth / Cdd_Lan8742 | Classic CAN、CAN FD 与 MAC DMA 内部回环和 PHY 管理。外部总线待验证 |
| Mem / Fls / Crc / Det | 片内物理请求和两档分轮调度、七种软件校验、两种 CRC32 硬件计算、错误记录和回调 |
| Cdd_Record / Cdd_Rtc | 片内追加记录与校验恢复、已配置 RTC 的只读日历接管 |
| Cdd_Fault / MemMap | 处理器异常取证、专用异常栈、DMA 与 RAM 代码分段，见[存储布局](docs/firmware/memory-storage.md) |

## 构建与调试

在提供 Node.js、CMake、Ninja 和 STM32 ARM GCC 的终端中，从项目根目录执行以下命令。构建产物位于 `build/Debug/`，发布构建使用 `Release` 预设。

```powershell
cmake --preset Debug
cmake --build --preset Debug
```

- [Hboot1 与 App A 构建、烧录和验收](docs/drivers/manual.md#上板和恢复)
- [文档索引与历史报告](docs/README.md) · [MCU 时钟](docs/firmware/mcu-clock.md)
- [工程布局与工具链配置](docs/firmware/project-layout.md) · [Efls 实板回归](tests/README.md)
- [ST-LINK 命令行烧录与调试](docs/toolchain/stlink-gdb-cli.md)
- [板卡硬件](docs/board/hardware.md) · [寄存器表](docs/reference/registers/README.md) · [ST 原文与中文资料](docs/reference/references.md)
