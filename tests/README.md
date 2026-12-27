# 固件测试

[驱动回归与上板步骤](../docs/drivers/manual.md#上板和恢复) · [最新实测结果](../docs/drivers/validation.md)。执行 `node --test tests/config/docs.test.cjs` 检查仓库内的文档路径与标题链接。运行 `./tools/package.ps1` 完成主机测试、八个预设的构建及打包。解压复核命令见[手册](../docs/drivers/manual.md#快速开始)。

## Efls 片内 Flash 实板回归

[测试源码](efls/board.c) 通过 Efls 对外接口验证片内 Flash。测试镜像有独立的入口，使用和应用相同的链接脚本与驱动。刷入后先等 GDB 触发，然后备份 Efls 区、执行用例并恢复数据。

| 用例 | 检查内容 |
| --- | --- |
| 参数与边界 | 空区间、末字节、越界偏移、长度溢出、缓冲区地址回绕、空指针、写入对齐、读入 Flash 和写入源与 Efls 重叠 |
| 擦除与时基 | 模拟核心时钟不可用时拒绝擦写并保留内容，正常擦除后整扇区判空 |
| 写入与校验 | 非对齐源、多块写入、跨块读取、末尾编程、比较相同和不同内容 |
| Flash word 规则 | 全 `0xFF` 块可在同次擦除后继续编程。重复编程和混合空块、已写块的请求会被预检拒绝 |
| 恢复 | 第 7 扇区恢复后再次比较。GDB 检查控制器空闲并已上锁 |

### 构建与执行

在 Windows PowerShell 中从项目根目录运行。构建环境与项目的 Release 预设相同。脚本使用 CubeProgrammer 2.23.0、ST-LINK GDB Server 7.14.0+st.2、GNU GDB 和 Arm GCC 14.3.1+st.2。工具包根目录可用 `-Bundles` 指定。 [命令行工具链](../docs/toolchain/stlink-gdb-cli.md)

```powershell
cmake --preset EflsBoardTest
cmake --build --preset EflsBoardTest
$bundles = Join-Path $env:LOCALAPPDATA 'stm32cube/bundles'
$programmer = Join-Path $bundles 'programmer/2.23.0/bin/STM32_Programmer_CLI.exe'
& $programmer -l stlink
$probe = Read-Host '输入 NUCLEO-H7S3L8 对应的 ST-LINK SN'
.\tests\efls\run-board.ps1 -ProbeSerial $probe
```

脚本拒绝固件装载段越过前 56 KiB。默认直接烧录，结束后保留测试镜像。测试固件在第 7 扇区做擦写并恢复原字节。仅追加 `-RestoreFlash` 时，主机脚本才备份片内 64 KiB，按实际 LOAD 覆盖范围恢复完整的相关扇区并比较整片读回的 SHA-256。备份与日志保存在项目已忽略的 `flash-backups/efls-tests/` 下。测试期间保持板卡供电并关闭占用该探针的其他调试会话。

通过时 `failureLine` 为 0、`backupStatus` 和 `restoreStatus` 均为 `EFLS_OK`。失败时先看 `test.log` 和 `test.err`。只有恢复模式提供 `internal-before.bin` 和整片恢复校验结果。`failureLine` 指向源码中失败的断言，`actual` 和 `expected` 分别记录实测值和预期值。若整片恢复校验失败，保留原始备份，定位差异扇区后再恢复。 [Efls 接口与实板记录](../docs/firmware/efls.md)

## Cdd_Nor 外置 NOR 实板回归

兼容原有 FlsBoardTest 预设，入口为 [tests/nor/board.c](nor/board.c)。它测试外置 Cdd_Nor。片内 Fls、Mem 测试在 [EflsBoardTest](efls/board.c)。外置 NOR 专项默认仅构建。测试在两个 GDB 检查点分别判定只读和擦写结果。先比较备份样本，再放行已核对的实验扇区。 [第 2 步实测与复现](../docs/history/hboot1-step2.md)

## App A 镜像主机测试

在项目根目录执行 `node --test tests/boot/pack.test.cjs`。测试检查打包端的 CRC、ELF 装载地址与头字段、越界、非法栈和非法复位向量。 [第 3 步构建与实板记录](../docs/history/hboot1-step3.md)
