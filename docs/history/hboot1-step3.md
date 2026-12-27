# Hboot1 实现第 3 步：App A 单槽 XIP

本文为重构前的阶段记录。新工程的外存 Fls 已改为 Cdd_Nor，App A 启动时增加 MPU 校验与 I-Cache 设置。更新的镜像尺寸、烧录与回退流程见[驱动包手册](../drivers/manual.md#上板和恢复)。

## 交付

| 产物 | 用途 |
| --- | --- |
| `build/Hboot1/Hboot1.elf` | 片内启动器，向量表 `0x08000000` |
| `build/AppA/AppA.elf` | 外置可执行镜像及 GDB 符号，向量表 `0x70001000` |
| `build/AppA/AppA.slot.bin` | SWD loader 写到 `0x70000000` 的打包镜像，由 4 KiB 保留头区和载荷组成 |

[镜像格式数据](../../Board/ImageFormat.json)与[板级地址](../../Board/MemoryLayout.json)同时供 CMake 和 Node.js 打包工具读取。镜像头使用定长 32 位小端字段。首 40 B 按顺序存放魔数 `0x31414248`（文件字节 `HBA1`）、头格式版本、板型、槽号、App 版本、启动 ABI、载荷长度、向量偏移、载荷 CRC32 和头 CRC32。头 CRC32 覆盖前 36 B，载荷 CRC32 从向量表起覆盖完整的 ELF 装载内容及填充空洞。App 版本默认 1，可通过 AppA 配置的 `APP_VERSION` 指定。

Hboot1 先在间接模式检查头、范围、初始 MSP、Thumb 入口和载荷 CRC，再配置 XSPI2 的单线只读映射并比对映射读的前两个向量字。MPU 在映射前挡住整个 XSPI2 窗口，映射后 App A 槽中头区后的地址允许取指，其余有效 NOR 可读，超过器件容量仍受保护。首版保持 Cache 关闭。启动交接停止 SysTick、禁用并清理 NVIC 挂起，设置 VTOR、交接 MSP。App 接收已有时钟并使用自己的 C 运行时，串口报告核心频率及 `.data`、`.bss`、PendSV 自检结果，随后运行原 LD1/LD2/LD3 序列和字节回显。B2 或镜像错误走 Hboot1 的诊断停留路径。

## 验证记录

- 六个 CMake 预设构建通过，打包端四组测试全部通过。Hboot1 的 Flash 装载量为 8,440 B，App A 载荷为 5,360 B，打包后为 9,456 B。EflsBoardTest 的 RAM 擦写段保留原有的 RWX LOAD 链接警告。
- GDB 在交接入口采得 VTOR 参数 0x70001000、MSP 0x20010000、Thumb 入口 0x700018A9，XSPI2_CR 为 0x30000001。App 启动后 VTOR 为 0x70001000，`.data` 和 `.bss` 检查通过，PendSV 计数为 1。App 的 `.data` 运行地址为 0x24000000，NOR 装载地址为 0x700024E4。
- 打包工具的四组主机测试全部通过，覆盖 CRC32 标准样本、ELF 物理装载地址与 `.data`、段越界与重叠、坏头、错误板型、长度回绕、错误 CRC、非法 MSP 及 Thumb 入口。主机测试执行的是打包端逻辑。
- NUCLEO-H7S3L8 Rev B 重插 CN5 后恢复连接。使用 CubeProgrammer 2.23.0、SWD AP 1、1 MHz 和板级外部 loader，先核对片内 64 KiB 与外存开头 128 KiB 均与原备份一致，再写入首个 NOR 擦除块和片内 Sector 0–1。两份新镜像均通过校验。
- 无 GDB 会话时，MCU 复位后 COM7 依次收到 Hboot1 校验和交接日志、App 600 MHz 日志及运行时自检。第一次短突发回显只收到 `O`。启用 USART3 收发 FIFO 后，连续发送 `r7z-ECHO_012345` 的 14 个字节，收到完整原样回显。
- GDB 跟踪 PD10、PD13、PB7 的输出，验证 LD1→LD2→LD3 依次点亮和熄灭。稳定阶段的 DWT 采样差约 6 亿周期，对应约 1 秒一步。
- 空槽、载荷 CRC 错和非法 MSP 分别得到 `empty slot A`、`payload CRC`、`App vector`，三次均停在 Hboot1。负例结束后重刷有效镜像。
- 最终读回片内 64 KiB 和外置 NOR 开头 128 KiB。新镜像字节与构建产物一致，片内 Sector 2–7（含 Efls）和外存读取范围内镜像以外的字节均与原备份一致。Hboot1 烧录擦除了 Sector 0–1，Sector 1 的旧固件尾部保留在备份中。
- 用 GDB 将两次 B2 采样模拟为低电平后，Hboot1 输出 `stay: B2`，GPIOB ODR bit 7 置位（LD3），随后正常复位重回 App A。B2 实体按键和烧录新镜像后的真断电重上电还有待现场核对。

最终产物 SHA-256：

- Hboot1 装载字节 `72F31F6B5DCA9FF15F9FDF81796EB06FFF60A62186AC1BC7C6FECCD0EC01E305`
- App A 打包镜像 `468C1E31C1F787111D80B2FE9FAD3C75BE581F2E8FB7367A2EEC12CD95343694`

## 使用

```powershell
cmake --preset Hboot1
cmake --build --preset Hboot1
cmake --preset AppA
cmake --build --preset AppA
node --test tests/boot/pack.test.cjs
```

构建 App A 要求 Node.js 可执行文件在 PATH 上。烧录前备份片内 64 KiB 和外置 NOR。用同板型的 `MX25UW25645G_NUCLEO-H7S3L8.stldr` 将 App A 打包文件写入槽基址，并校验。先确认 loader 实际擦除的范围，在受影响的擦除块中保留打包文件之外的原始数据。用 SWD 单独写 Hboot1 ELF，验证后复位。通过 CN5 打开 VCP，使用 115200 8N1；App 的 GDB 符号从 App A 的 ELF 加载。 [命令行调试](../toolchain/stlink-gdb-cli.md)
