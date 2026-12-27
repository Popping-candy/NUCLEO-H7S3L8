# 用 ST-LINK 和 GDB 从命令行调试

[返回项目首页](../../README.md) · [上电、启动与调试](../firmware/bringup-debug.md) · [VS Code 中文指南](stm32cubeide-vscode-zh.md)

这套流程在 **NUCLEO-H7S3L8、硅版本 Rev B** 的实板上验证过。以 SWD 附加正在运行的片内固件，读寄存器并单步一条指令。板上固件与本地 ELF 应来自同一次构建，地址和源码才能对应。

## 1. 准备

- 板卡通过 **CN5** 接电脑，退出占用探针的 VS Code 调试会话或 CubeProgrammer。
- 从固件项目根目录运行，准备 STM32Cube 工具包和与板上固件匹配的 ELF。下文示例使用 `build/Release/NUCLEO-H7S3L8.elf`。
- 本机实测的包为 GDB Server `7.14.0+st.2`、GNU GDB `14.3.1+st.2`、CubeProgrammer `2.23.0`。安装版本变化后，在 `$env:LOCALAPPDATA\stm32cube\bundles` 下核对路径。

## 烧录、校验与复位

先核对目标板及 ELF 的装载范围。对每个带数据的 `LOAD` 段，用 `PhysAddr` 和 `FileSiz` 确认实际占用的扇区。当前链接脚本的固件区是 `0x08000000–0x0800DFFF`，第 7 扇区留给 Efls。2026-12-27 复测的 Release 载荷为 10,296 B，覆盖第 0、1 扇区。日常直接下载、校验后复位，保留新镜像。仅恢复专项使用 [手册](../drivers/manual.md#上板和恢复) 中的 `-RestoreFlash`。 [600 MHz 实板记录](../firmware/clock-600mhz-report.md)

用探针列表确认板名，多个探针时在连接参数加 `sn=` 对应序列号。

```powershell
$stm32Bundles = Join-Path $env:LOCALAPPDATA 'stm32cube\bundles'
$cube = Join-Path $stm32Bundles 'programmer\2.23.0\bin\STM32_Programmer_CLI.exe'
$elf = '.\build\Release\NUCLEO-H7S3L8.elf'
arm-none-eabi-readelf -lW $elf
& $cube -l stlink
& $cube -c port=SWD ap=1 freq=1000 mode=UR -d $elf -v -rst
```

成功日志应有 Download verified successfully 和 MCU Reset。工具会擦除镜像覆盖的扇区。随后用同一 ELF 附加调试。

本机 GDB Server 7.14.0 的 compare-sections 曾在 CubeProgrammer 校验成功后仍报告不匹配。遇到这种情况，用 GDB 的 dump binary memory 读回对应段，用 arm-none-eabi-objcopy -O binary --only-section 提取 ELF 对应段，再比对字节或哈希。

## 2. 启动 GDB Server

在第一个 PowerShell 窗口执行：

```powershell
$stm32Bundles = Join-Path $env:LOCALAPPDATA 'stm32cube\bundles'
$stlinkServer = Join-Path $stm32Bundles 'stlink-gdbserver\7.14.0+st.2\bin\ST-LINK_gdbserver.exe'
$cubeProgrammerBin = Join-Path $stm32Bundles 'programmer\2.23.0\bin'
& $stlinkServer -cp $cubeProgrammerBin -d -m 1 -g -p 61234 --frequency 1000
```

看到 `Waiting for debugger connection...` 后再启动客户端。`-d` 选择 SWD，**`-m 1` 选择调试访问端口 AP 1**，`-g` 附加运行中的目标。本次测试用 1 MHz SWD。保持服务在本机使用。

## 3. 连接、读寄存器和单步

在第二个 PowerShell 窗口进入固件项目根目录并执行：

```powershell
$stm32Bundles = Join-Path $env:LOCALAPPDATA 'stm32cube\bundles'
$armGdb = Join-Path $stm32Bundles 'gnu-gdb-for-stm32\14.3.1+st.2\bin\arm-none-eabi-gdb.exe'
& $armGdb -nx .\build\Release\NUCLEO-H7S3L8.elf
```

在 GDB 提示符中依次输入：

```gdb
target remote 127.0.0.1:61234
info registers pc sp lr xpsr
x/2i $pc
stepi
info registers pc
x/i $pc
detach
quit
```

实测空工程停在 `main.c:24` 的 `for(;;);`。单指令步进后，PC 从 `0x08000414`（`nop`）变为 `0x08000416`（跳回指令），源码行号仍为 24。其他构建的地址以当前 ELF 为准。结束后，在第一个窗口用 Ctrl+C 关闭仍在运行的服务。

## 排查

| 现象 | 先检查 |
| --- | --- |
| `Target unknown error 32` | 核对 `-m 1`、探针占用和目标供电。本机省略 `-m 1` 时复现过该错误 |
| 找不到 CubeProgrammer | `-cp` 指向包含 `STM32_Programmer_CLI.exe` 的目录 |
| 源码级单步一直在运行 | 当前示例是单行死循环，改用 `stepi` 检查每条指令 |

[ST 对本板 AP 1 的说明](https://community.st.com/stm32cubeprogrammer-mcus-30/stlink-gdb-server-and-nucleo-h73sl8-132248)

## 2026-12-19 实板复查：串口正常但找不到探针

NUCLEO-H7S3L8，STM32H7S3L8 Rev B（设备 ID `0x485`），ST-LINK V3J17M10。COM7 能回显，Windows 显示 ST-Link Debug 已启动，但 CubeProgrammer 2.23.0 和 2.24.0 均提示 `No ST-Link detected!`，GDB Server 也找不到探针。

### 恢复 Windows 调试接口

1. 关闭占用探针的程序，用 `Get-PnpDevice -PresentOnly -FriendlyName 'ST-Link Debug' | Format-List InstanceId,Status` 找到目标。用 `pnputil /enum-devices /instanceid "<调试子设备实例 ID>" /interfaces /relations` 核对父设备序列号和已启用的接口。本次调试子设备为 `VID_0483&PID_3754&MI_00`，未列出接口。串口属于另一个子设备 `MI_01`。
2. 确认设备身份后，在管理员 PowerShell 中用 `pnputil /remove-device "<调试子设备实例 ID>"` 仅移除该设备实例，再用 `pnputil /scan-devices /instanceid "<父设备实例 ID>"` 重新扫描。两个占位符分别替换为上一步查到的完整实例 ID。保留驱动包和串口设备。
3. 本次重新枚举后出现两个已启用接口，仍使用原有的 `winusb.inf`。两版 CubeProgrammer 的 `-l stlink` 均重新识别板卡。接口最初消失的原因尚未确定。

### 双镜像调试结果

使用提交 `ba3f954` 的 [Hboot1 和 App A](../firmware/hboot1-step3.md)，CubeProgrammer 2.24.0、ST-LINK GDB Server 7.14.0、GNU GDB 工具包 14.3.1+st.2，SWD AP 1、1 MHz。预期 Hboot1 校验成功后跳至外置 App A，断点可命中，退出调试后应用继续运行。

- 热附加读到 3.27 V、VTOR `0x70001000`。GDB 由 `0x08000000` 回读 8,440 B，由 `0x70000000` 回读 9,456 B，分别与 Hboot1 ELF 提取的装载字节和 `AppA.slot.bin` 逐字节一致。
- 以 `build/Hboot1/Hboot1.elf` 启动 GDB，附加后执行 `add-symbol-file build/AppA/AppA.elf`。用 `monitor reset` 复位，硬件断点命中 `BootJump_Enter`，R0/R1/R2 分别为 `0x70001000`、`0x20010000`、`0x700018A9`。
- 删除交接断点后，App A 的硬件断点命中 [Dio_WriteChannel](../../Drivers/Dio/hal/Dio.c#L20)，`stepi` 从 `0x7000216C` 进入 [Dio_DrvWriteChannel](../../Drivers/Dio/drv/Dio_Drv.c#L60) 的 `0x700021B8`。两个镜像包含同名函数，可用 `arm-none-eabi-nm -n build/AppA/AppA.elf` 查本次构建的地址，再用 `hbreak *地址` 指定外置代码。
- COM7（115200 8N1）记录到 CRC、XIP 向量和运行时自检通过，App 报告 600 MHz。删除断点、`detach` 并关闭本次 Server 后，完整回显 `GDB-OK-123`。板卡留在 App A 运行，未擦写 Flash。
