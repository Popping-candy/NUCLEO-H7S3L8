# Hboot1 实现第 2 步：板载 NOR 间接访问

本文保留历史验证。当前外存调用前缀为 Cdd_Nor_，测试预设保留 FlsBoardTest。新 Fls 操作片内数据扇区，见[迁移说明](../drivers/manual.md#存储迁移)。

## 实现

- `Mcu` 打开 XSPI2、XSPIM 和 IO Port 2 电源域，内核时钟选择 HCLK。600 MHz CPU 档下 HCLK 为 300 MHz，XSPI 以 19 分频运行，实际约 15.79 MHz。低速单线 STR 是这一阶段的工作配置。
- 板级代码通过 `Port_ConfigureAlternate` 配置 GPIO AF9。PN1 为 NCS1，PN2/PN3 为 IO0/IO1，PN6 为 CLK。检测到 JEDEC ID 不匹配时，驱动尝试发送 Octal DTR 复位命令，之后重新读 ID。
- `Xspi` 处理指令、地址、dummy cycles 和 FIFO，区分传输错误和超时。`Fls` 提供 JEDEC ID、SFDP、读、页编程及 4 KiB 扇区擦除。读写使用显式 32 位地址指令。写入自动分页，检查 WEL、WIP 和器件的 P_FAIL/E_FAIL。调用方按外置 NOR 偏移传参，并负责写后读回校验。
- 控制器轮询上限为 100 ms，NOR WIP 轮询上限为 1 s。模块由启动阶段串行调用。超时路径已实现，实际故障注入和单独证明 Octal DTR 恢复分支仍待补充。

## 实板验收

| 检查 | 实测结果 |
| --- | --- |
| 目标与工具 | NUCLEO-H7S3L8，MCU Rev B，经 ST-LINK SWD，STM32CubeProgrammer 2.23.0 |
| 备份 | 片内 64 KiB 与外置 NOR 32 MiB 均完整读取，备份位于本机忽略目录 `flash-backups/hboot1-v1/` |
| 器件识别 | JEDEC `C2 81 39`，SFDP 签名 `53 46 44 50` |
| 只读对比 | 偏移 `0x00000000`、`0x00FFFF80`、`0x01FFFF00` 各 256 B，与写入前备份逐字节一致。第二组跨 16 MiB 边界，第三组读到 32 MiB 末字节 |
| 软件边界 | 越过容量末端的读、起点或长度未对齐的擦除、从容量末端开始的写均返回 `FLS_INVALID` |
| 编程和擦除 | Bank 3 的 `0x01FFE000` 扇区经备份和本机驱动确认全 FF。以页内偏移 253 写 550 B，跨四页。读回校验整个 4 KiB，随后擦除并校验全 FF |
| 恢复确认 | 用 ST 标准 loader 独立读回实验扇区和两侧邻区共 12 KiB，与备份一致。片内测试结束后恢复 Sector 0，读回全部 64 KiB 并核对 SHA-256 一致 |

两份原始备份 SHA-256：

- 片内 `AFC8ABF4A0B0D13A5C7CB1D16AFA1F10DDF54678CAA20D188D54C7AC8CD496BA`
- 外置 `1C9FD15BDE02F4EA528A27B760A8E3882D21A8D544EF4FE9720B9C0475FA7803`

## 复现

构建 `cmake --preset FlsBoardTest` 和 `cmake --build --preset FlsBoardTest`。核对 ELF 的全部非空 LOAD 段都在片内 Sector 0，完整备份后烧录。GDB 在 `FlsTest_Checkpoint` 断下，先检查 `flsTestStage == 1` 和 `flsTestFailure == 0`，将 `flsTestSamples` 和外存备份比对。只在确认 Bank 3 有可用的已备份空白扇区后写入其偏移到 `flsTestSector`，继续执行并等待阶段 2。恢复片内 Sector 0，检查整片片内 Flash 与外置实验范围的读回数据。[调试命令](../toolchain/stlink-gdb-cli.md)

[ST 板卡 XIP 初始化示例](https://github.com/STMicroelectronics/STM32CubeH7RS/tree/main/Projects/NUCLEO-H7S3L8/Templates/Template_XIP) · [ST 的 MX25UW25645G 器件驱动和指令定义](https://github.com/STMicroelectronics/stm32-mx25uw25645g)
