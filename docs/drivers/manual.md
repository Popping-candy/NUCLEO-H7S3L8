# H7Drivers 用户手册

[设计与标准差距](design.md) · [实板报告](validation.md) · [接线](../board/hardware.md)

## 快速开始

使用 PowerShell 7.3 或以上版本、Node.js 18 或以上版本、CMake 3.20 或以上版本、Ninja、Arm GNU GCC。硬件脚本按本机 STM32Cube Bundle 版本定位工具，工具版本见[报告](validation.md)。从仓库根目录运行下列脚本可在 `build/packages/<时间>/` 生成完整 ZIP，过程只在主机上构建、测试和打包，不访问板卡。

```powershell
.\tools\package.ps1
```

对本项目生成的可信 ZIP 可运行 `.\tests\sdk\verify.ps1 -Archive <ZIP路径>`。脚本会在独立目录展开文件、校验清单、重新构建三个应用镜像并比较装载字节，再用公开接口执行整库链接。同时编译本手册的全部 C 示例。该测试会执行包内构建文件，仅用于可信产物。

若要核对本版实板结果是否适用，运行 `.\tests\sdk\verify.ps1 -Archive <ZIP路径> -RequireBoardBaseline`。也可以在源码根目录单独运行 `.\tests\sdk\baseline.ps1`。它们只在本机重新构建，根据[实测基线](baseline.json) 比较九个镜像的装载字节和两份槽文件，不访问探针。工具链、源代码或配置发生变化时哈希可能不同。若不匹配，请重新验收，不能直接沿用旧报告。SHA-256 清单用于核对内容一致性，不提供发布者身份验证。

安装包中的 `build-audit.csv` 以 MatchesBoardImage 表示本次固件装载字节与基线的关系。Debug 和 FlsBoardTest 没有本轮上板证据。栈估算的假设和限制见[设计](design.md#链接分段和故障现场)。

已配置 PATH 时，也可单独构建或导出 SDK。

```powershell
cmake --preset Release
cmake --build --preset Release
cmake --install build/Release --prefix build/sdk
node --test tests/boot/pack.test.cjs tests/config/profile.test.cjs
cmake --preset AppA -B build/analysis -DDRIVER_ANALYSIS=ON
cmake --build build/analysis
```

`include/` 提供公开头文件，`lib/libH7Drivers.a` 面向 GCC Cortex-M7、Thumb、FPv5-D16、hard-float、小端。ZIP 还包含工程源码、文档、主机与板测脚本、`images/` 下的 ELF、MAP 和 App A 槽文件、各配置的 LOAD 数量及最大编译器栈帧记录 `build-audit.csv`、调用链估算 `stack/*.json`、`SHA256SUMS`。SDK 集成须使用相同 ABI、启动向量和分区符号。复用仓库中的 CMake 目标最直接。MemMap.h 是重复包含的特殊头，只能搭配起止请求使用。不要重复编译驱动源码后再链接同名归档，不要覆盖已使用的 TIM2/4/5/6/12/15、SPI1 或 EXTI13 入口。

| 预设 | 内容 | 写入范围 |
| --- | --- | --- |
| Debug / Release | 片内应用，默认灯光、按键消抖、VCP | 从 `0x08000000` 开始。与 Hboot1 互斥 |
| Hboot1 | 校验槽 A 并建立只读映射 | 从 `0x08000000` 开始。B2 按下保持恢复入口 |
| AppA | 外存应用 | `AppA.slot.bin` 从 `0x70000000` 开始，向量 `0x70001000`。ELF 用于调试 |
| McalBoardTest | 集成回归 | 仅片内测试镜像。读 NOR 标识，使用扩展口信号 |
| EflsBoardTest | 片内同步和异步存储测试 | **会擦写第 7 扇区**，测试前备份，正常结束后恢复 |
| WdgBoardTest | 看门狗 | 片内测试，收到触发字节后主动超时复位 |
| FlsBoardTest | 保留旧预设名，测试 Cdd_Nor | [专门的外存测试](../firmware/hboot1-step2.md)，勿任意放行写入 |

[定时器通道、CAN FD、回调所有权和 ECUC 导入导出](integration.md) 包含本轮新增服务和限制。

### 查询需求和测试证据

在解压目录的 `config/Requirements.trace.json` 中查找 `coverage.SWS_Mem_00061`，根据 `file` 和 `line` 打开用例，再按 `image` 查询 `images` 中对应镜像。`matched` 表示此次打包的镜像是否与实测基线的 SHA-256 一致。若为 `false`，导出器省略日志索引和摘要。不要将旧报告作为新固件的实测结果。SDK 验证脚本会根据源码、实测基线和构建清单重建追踪文件并比对。此映射仅覆盖所列行为。

## 初始化与调度

修改 [DriverConfig.json](../../Board/DriverConfig.json) 后重新构建。[配置规则](../../Board/DriverConfig.schema.json) 可用于编辑器校验，生成器额外要求快档小于慢档且引脚不重复。`clock` 可选 `HSI`、`PLL1_192MHZ`、`PLL1_600MHZ`。串口脚本和板测基线固定 115200，CAN 测试依赖 HSE，先按默认配置验证。`Mcu_Init` 现在接收配置指针，初始化时钟与分配 PLL 的返回值改为 `Std_ReturnType`。下方例子用于片内启动，外置 App A 直接接管启动器配置，不能重新切换时钟。

```c
#include "Board_Drivers.h"
#include "Det.h"
#include "Port.h"
#include "Dio.h"
#include "Delay.h"
#include "Cdd_Vcp.h"

Std_ReturnType BringUp(void)
{
    Det_Init(NULL);
    Det_Start();
    Mcu_Init(&Mcu_Config);
    if (Mcu_ApplyClock(BOARD_CLOCK, MCU_PLL_POLL_LIMIT) != E_OK) {
        return E_NOT_OK;
    }
    Port_Init(&Port_Config);
    if (Det_GetCount() != 0U || !Delay_Init() ||
        Cdd_Vcp_Init(BOARD_BAUD) != UART_OK) {
        return E_NOT_OK;
    }
    Dio_WriteChannel(DioConf_DioChannel_LD1, STD_HIGH);
    return E_OK;
}
```

主循环实例见 [NucleoDemo.c](../../Board/NucleoDemo.c)。周期节拍通过 GPT 通知维护。前台持续调用 `Cdd_Vcp_MainFunction()`，按时间差推进三灯。Icu 捕捉 PC13 下降沿，20 ms 后采样仍低才计入 `mcuBootReport.buttonPresses`。按键恢复分支位于 Hboot1，应用阶段的按键不会触发重启。

| 操作 | 调用顺序与数据所有权 |
| --- | --- |
| GPIO | 默认配置对应三颗 LED 和 B2。自定义 `Port_PinConfigType` 的末字段指定是否可变方向。非变向引脚由 `Port_RefreshPortDirection` 恢复。复用配置会移除 Dio 权限 |
| Gpt | `Gpt_Init` 后按需使能通知，`Gpt_StartTimer(0U, 1000U)` 为 1 ms。通道模式在初始化时选择。停止全部通道后才可 DeInit |
| Ocu | 对 TIM15 初始化后设置通知和相对或绝对目标，再启动比较。停止比较不停止计数，关闭两路后方可反初始化 |
| Pwm | `Pwm_Init(&Board_PwmConfig)` 接管 LD2，`Pwm_SetDutyCycle(0U, 0x4000U)` 为 50%。周期 2–65535 µs，满量程 `0x8000`。退出时 `Pwm_DeInit()` 后恢复 Port 配置 |
| Icu | `Icu_Init` → `Icu_EnableEdgeDetection(0)`，可选通知。`Icu_GetInputState(0)` 第一次读取返回 ACTIVE 后清除锁存，多次边沿可能合并 |
| Adc | 配置通知后准备 `uint16 buf[2]`，`Adc_SetupResultBuffer`、`Adc_StartGroupConversion`，前台频繁调用 `Adc_MainFunction`，状态 STREAM_COMPLETED 时 `Adc_ReadGroup`。数组顺序为 VREFINT、温度原始码。停止或 DeInit 前保持数组有效 |
| Wdg | 显式调用 `Wdg_Init(&Board_WdgConfig)` 才启动。TIM6 每毫秒检查剩余授权。快/慢硬件周期标称 100/500 ms。任务正常时定期调用 `Wdg_SetTriggerCondition(授权毫秒)`，传 0 停止喂狗。授权耗尽后仍需等待硬件周期。勿与长擦写共用未经评估的时限 |
| CAN | `Can_Init` 后请求 STARTED，调 `Can_MainFunction_Mode` 完成，再 `Can_Write(0, &pdu)`。轮询 Write/Read 主函数。扩展 ID 置位 `CAN_EXTENDED_ID`，经典帧长度 0–8，FD 模式加 `CAN_FD_ID` 支持 0–64。忙时保留旧请求。仅内部回环 |
| Ethernet | `Cdd_Lan8742_Init` 和 `Cdd_Lan8742_GetStatus` 读 PHY。`Eth_Init` 后切 ACTIVE，申请缓冲、填载荷、Transmit、TxConfirmation、Receive，结束切 DOWN。仅内部回环，接收长度含以太网最小帧填充，不含帧头与 FCS |
| SPI | 启动时选用 `Board_InitSpi1()`，它会重装含 CS 的 Port 表。`Spi_SetupEB(0, tx, rx, n)` 后 `Spi_SyncTransmit(0)`。空 tx 发送填充值，空 rx 丢弃。默认 CLKP 64 MHz / 64，模式 0。由应用核对实际接线 |
| I²C | `Cdd_I2c_Init` 后 `Cdd_I2c_Transfer(addr, tx, txSize, rx, rxSize)`。未移位的 7 位地址，单向最长 255 B，写后读使用重复起始。双零长度仅探测。区分 NACK、仲裁丢失、忙和超时 |
| VCP | 队列各 256 B，单次主函数最多收发各 16 B。写入原子接受整段或返回 E_NOT_OK，接收队列满时丢弃新字节。用 `Cdd_Vcp_GetStats` 查看积压、溢出和线路错误，队列运行时不要混用同步 Uart 读写 |

## 从首版迁移

重新编译所有调用者。Mcu、Icu、Pwm、Can、Spi 的配置结构已扩展，建议指定字段名初始化。旧配置文件须增加 `"adc": { "triggerPeriodUs": 0 }`。板级实例 `Board_AdcConfig` 使用此值且默认不绑定通知。`Adc_ConfigType` 和 `Det_ConfigType` 增加字段。`Port_Init(NULL)` 会报告失败，默认板级表改用 `&Port_Config`。输入通道单独写入会预装锁存值，方向切换前应确认该值适合外部负载。`Mcu_InitClock` 不再等待 PLL 锁定。启动代码可用 `Mcu_ApplyClock`，分步流程见[时钟说明](../firmware/mcu-clock.md)。App A 不调用切换接口。

`Det_Init(NULL)` 后立即记录事件。按需传入开发错误及运行错误回调，两者均不得阻塞。`Det_ReadRecent(0, &event)` 读取最新事件。默认开发错误返回，`-DDET_STOP_ON_ERROR=ON` 会停止调用上下文。该选项仅用于定位故障，负例套件应使用默认构建。`Det_Start` 不清空记录。

### SPI1 异步传输

外接模块前先核对[板上走线](../board/hardware.md)，检查外设对时钟暂停、片选间隔及供电的要求。以下示例假定时钟稳定，`Delay_Init()` 成功，独占总线，应用已准备好驱动 MOSI 和片选。先执行一次 `StartReadPair()`，成功后周期调用 `ServiceReadPair()`。示例演示两个分开片选的作业。具体协议由应用确定。

```c
#include "Board_Drivers.h"
#include "SchM_Spi.h"

static uint8 first[4], second[SPI_IB_SIZE];

Std_ReturnType StartReadPair(void)
{
    if (Board_InitSpi1() != E_OK) { return E_NOT_OK; }
    if (Spi_SetupEB(0U, NULL, first, sizeof first) == E_OK &&
        Spi_WriteIB(1U, NULL) == E_OK &&
        Spi_AsyncTransmit(2U) == E_OK) { return E_OK; }
    (void)Spi_DeInit();
    return E_NOT_OK;
}

Spi_SeqResultType ServiceReadPair(void)
{
    Spi_MainFunction_Handling();
    Spi_SeqResultType rc = Spi_GetSequenceResult(2U);
    if (rc == SPI_SEQ_OK && Spi_ReadIB(1U, second) != E_OK) { return SPI_SEQ_FAILED; }
    return rc;
}
```

- 返回 `SPI_SEQ_PENDING` 时保留缓冲，成功后消费两组数据。失败或取消时丢弃本轮数据。取消请求 `Spi_Cancel(2U)` 后继续服务到终态。只读外部缓冲可用序列 0，只用内部缓冲可用序列 1。下轮直接提交或重新设缓冲，全部结束后调用 `Spi_DeInit()`。
- 默认轮询。若使用 IRQ，在初次提交前调用 `Spi_SetAsyncMode(SPI_INTERRUPT_MODE)` 并检查 E_OK，保留周期主函数监督停滞。建议主循环间隔小于 1 ms，按从机要求缩短。10 ms 为单次无进展判据，实际检查依赖调度。超过限制后不会由硬件自动断开 CS。任务停顿不能跨过 DWT 计数器整圈。
- SPI 配置对象新增 jobEnd 和 sequenceEnd。请全量重编译，使用指定字段初始化。`SPI_SEQ_CANCELLED` 兼容旧拼写，新代码用 `SPI_SEQ_CANCELED`。回调和互斥规则见[集成说明](integration.md#spi1-调度)。

### 定时采样与周期测量

`Adc_ConfigType` 的 `triggerPeriodUs` 为 0 时使用软件启动。200–65535 时独占 TIM3，每个更新事件触发一个通道。示例要求已完成时钟和 Delay 初始化。两次采样间有一个设定周期的偏移。前台轮询间隔应显著小于该周期。

```c
#include "Adc.h"
static Adc_ValueGroupType samples[ADC_GROUP_SAMPLES];
static const Adc_ConfigType adc = {.notification = NULL, .triggerPeriodUs = 1000U};

Std_ReturnType ArmSamples(void)
{
    Adc_Init(&adc);
    if (Adc_SetupResultBuffer(0U, samples) != E_OK) { return E_NOT_OK; }
    Adc_EnableHardwareTrigger(0U);
    return Adc_GetGroupStatus(0U) == ADC_BUSY ? E_OK : E_NOT_OK;
}
```

持续调 `Adc_MainFunction()`，到 STREAM_COMPLETED 后用 `Adc_ReadGroup` 取出两个值，重复采样直接调用 `Adc_EnableHardwareTrigger`。取消用 `Adc_DisableHardwareTrigger`。显式停止或取消自动关闭通知，重新采集前按需使能。中途停止、溢出或过期均不发布半组。若停止本身失败，保持忙状态并上报，禁止复用目标缓冲，需由上层处理故障。若下层已恢复，可重试对应的停止接口并检查是否回到 IDLE。

`Icu_Init` 后在通道 1 调用 `Icu_StartSignalMeasurement`。`Icu_GetTimeElapsed(1U)` 以 4 MHz 计数，返回最近捕获的完整周期。无新周期时返回 0。`Icu_StopSignalMeasurement(1U)` 释放 TIM12。通道 0 仍处理按键边沿。时间戳、计数、占空比依次使用逻辑通道 2、3、4。通道 1–4 共享 TIM12，同一时刻只启动其中一个。

### 超时与恢复

CAN 和 Eth 发送依赖 `Delay_Init` 后持续运行的 DWT。每毫秒调度一次 `Can_MainFunction_Write` 和 `Eth_TxConfirmation(0U)`，并调度各自的接收处理。10 ms 预算在轮询时检查，已完成的请求优先处理。未完成时禁止盲目重发。所有模式请求及轮询由同一前台任务串行执行。

- CAN 报 0x84 时核对控制器状态。若为 STOPPED，确认原因后重新请求 STARTED 并运行 Mode 主函数。若停机失败报 0x85，需重做初始化。超时请求不产生成功确认。
- Eth 报 0x82 后控制器转 DOWN，借出的指针全部失效。重新切 ACTIVE 会重建收发环。0x83 表示复位超时，恢复参考时钟后重做 Eth_Init。接收回调中不得切模式或借用已归还的帧。
- 硬件 CRC 可调用 `Crc_CalculateHardware32(CRC_AUTOSAR_P4, src, len, 0U, TRUE, &result)`。续算传上次结果和 FALSE。另一多项式用 CRC_IEEE。门控已开时返回 E_NOT_OK 且不改结果，可改调同种软件算法。禁止其他所有者绕过驱动抢占 CRC。
- `Cdd_Rtc_GetTime` 仅读取已配置的 LSE、24 小时制 BCD 影子日历，按 UTC 解释 2000–2099 年并校验星期。返回 DISABLED 或 NOT_READY 时输出无效。不会自动启动 LSE、设时间或复位备份域。

## 存储迁移

旧 `Fls_*` 外置 NOR 调用全部迁移到 `Cdd_Nor_*`，头文件 `Cdd_Nor.h`，枚举前缀 `CDD_NOR_`。旧的 `Fls_Init()` 不能直接替换为新的 `Fls_Init(&cfg)` 继续使用原地址。外置 NOR 的偏移范围是 32 MiB，页 256 B，擦除 4 KiB。先初始化时钟和 Delay，调用 `Cdd_Nor_Init` 后用 ReadId、ReadSfdp 和 Read 校验目标，再决定写入分区。禁止在外存取指时进行间接擦写。

新的 `Fls` 偏移 0 对应 `0x0800E000`，长度 8192 B。写入按 16 B 对齐；擦除仅允许 `Fls_Erase(0, FLS_TOTAL_SIZE)`。示例为只读作业。

```c
#include "Fls.h"
static uint8 data[256];
static const Fls_ConfigType flash = {NULL, NULL};

Std_ReturnType StartRead(void)
{
    if (Fls_GetStatus() == MEMIF_UNINIT) { Fls_Init(&flash); }
    return Fls_Read(0U, data, sizeof data);
}
```

`E_OK` 表示受理。每轮主循环调用 `Fls_MainFunction()`，等 `Fls_GetJobResult()` 离开 `MEMIF_JOB_PENDING`。成功为 `MEMIF_JOB_OK`。比较不一致或非空为 `MEMIF_BLOCK_INCONSISTENT`。缓冲不能提前释放或改写。取消后部分已写数据可能存在，检查后再决定是否擦除。

Fls 只初始化一次。重复初始化报 0x0B。空闲时调用 Fls_SetMode 选择 MEMIF_MODE_SLOW（默认）或 MEMIF_MODE_FAST。读、比较、判空与写前检查每轮上限分别为 128 B 或 512 B，编程分别为 16 B 或 64 B。全扇区写入慢档需要最多 64 轮判空和 512 轮编程。快速模式可能延长单次屏蔽中断时间。回调中可以提交下一项，主函数要等回调返回后再调。前置判空失败报告运行错误 07，写后校验失败报告 08。擦除仍同步占用一整轮。

### Mem 物理地址接口

仅适用于为片内数据区提供链接符号的固件。`Mem_Init(NULL)` 使用预编译配置，实例号为 0。与 Fls 使用的偏移不同，Mem 接受物理地址 `0x0800E000–0x0800FFFF`。调用者必须提供有效的连续 RAM 目标或可读源。以下只读示例在初始化后启动一次，循环调用 `PollPhysicalRead` 直到结果离开 PENDING。只有 OK 才使用数据。

```c
#include "Mem.h"
#include "SchM_Mem.h"

static uint8 bytes[16];
Std_ReturnType StartPhysicalRead(void)
{
    Mem_Init(NULL);
    return Mem_Read(MEM_INSTANCE, MEM_DATA_BASE, bytes, sizeof bytes);
}

MemAcc_MemJobResultType PollPhysicalRead(void)
{
    Mem_MainFunction();
    return Mem_GetJobResult(MEM_INSTANCE);
}
```

每个请求只处理一个物理操作。读、判空允许 1–128 B，写只接受一页 16 B，源指针和目标地址都要按 16 B 对齐。擦除只接受整扇区。上层负责拆分、保护不同数据格式及追加校验。判空遇到已用字节返回 `MEM_INCONSISTENT`，写非空页返回 `MEM_JOB_FAILED`。其他路径占用区域时报 06。缓冲要保持到终态。

暂停、恢复和厂商扩展作业均不支持，返回 `E_MEM_SERVICE_NOT_AVAIL`。只能从同一前台任务串行调用。`Mem_DeInit` 可在调度前撤销请求，`Mem_PropagateError` 仅支持前台输入错误。禁止从真实 NMI 或正在执行的物理操作中重入。尚未接系统 ECC 处理、MemAcc 调度或 NvM。

### 可选的 12 字节追加记录

`Cdd_Record.h` 提供 `Cdd_Record_ReadLatest(&record)` 和 `Cdd_Record_Append(&record)`。一旦使用，须将整个第 7 扇区专用于此格式。调用前先确认分区用途并备份，禁止与其他 Fls/Efls 操作并发。每次调用扫描最多 256 槽，写入同步完成。空区可直接追加。读取为 OK 或 RECOVERED 才可消费结果，后者表示跳过了异常尾槽。CORRUPT 或 FULL 时应先导出检查，驱动不会自动擦除。格式和故障边界见[存储布局](../firmware/memory-storage.md)。

## 上板和恢复

用 CN5 连接，保持默认供电和跳线，确认只有预期板卡，关闭串口终端和调试会话。先移除不兼容的扩展板，特别是 PA5/PA6、PB8/PB9。用 `STM32_Programmer_CLI -l stlink` 确认序列号，设备管理器确认对应 COM 口。以下为可复现的测试，按实际设备替换示例。每次按同一套源码先构建再执行。

```powershell
foreach ($p in 'Release','Hboot1','AppA','McalBoardTest','EflsBoardTest','WdgBoardTest') {
    cmake --preset $p
    if ($LASTEXITCODE) { throw $p }
    cmake --build --preset $p
    if ($LASTEXITCODE) { throw $p }
}
$sn = Read-Host 'ST-LINK SN'
$port = 'COM7'
.\tests\run-board.ps1 -Suite mcal -ProbeSerial $sn
.\tests\run-board.ps1 -Suite efls -ProbeSerial $sn
.\tests\run-board.ps1 -Suite wdg -ProbeSerial $sn -VcpPort $port
.\tests\boot\run-vcp.ps1 -ProbeSerial $sn -Port $port
```

**默认直接写入，测试结束或失败后均不回刷旧固件。** 脚本核对板卡、芯片和镜像范围并验证下载。片内测试保留测试程序，复位后可能等待 GDB、停机或触发看门狗。Efls 固件内部仍验证第 7 扇区的数据恢复。串口测试保留 Hboot1 和所选 App A，写入前临时合并 NOR 首块以保留槽尾，结束后删除临时块。需要运行普通应用时，最后烧录 Release 或普通 Hboot1 与 App A。

仅需复现历史恢复验收时，为各上板命令追加 `-RestoreFlash`。该模式下前 3 项按 ELF 的 LOAD 段检查范围，备份 64 KiB，按 8 KiB 向上取整恢复固件，核对整片哈希。最后一项还临时覆盖 NOR 首个 64 KiB 块并核对前 128 KiB。**测试期间不要断电**。主机脚本的 finally 不能保证断电或硬件故障后的恢复。失败时停止后续写入，保留 `flash-backups/` 对应时间目录，用同一探针重新读取并比较，按差异恢复受影响扇区。Efls 用例如果在目标恢复前异常退出，主机只恢复固件扇区，第 7 扇区应从该次 `internal-before.bin` 偏移 `0xE000` 恢复。外存使用匹配的 `MX25UW25645G_NUCLEO-H7S3L8.stldr`，先恢复外存再恢复启动器。

### 故障和 Det 专项

以下两个固件均为独立片内测试。按上一节设置探针变量，依次运行。第一项在收到 GDB 启动标志后主动执行未定义指令，触发 HardFault，并在提交记录后执行一次软件复位。第二项在版本空指针错误后停机。脚本检查现场后断开 GDB。不要将这两个测试镜像用于应用部署。

```powershell
cmake --preset Release -B build/FaultBoardTest -DFAULT_BOARD_TEST=ON
cmake --build build/FaultBoardTest
.\tests\run-board.ps1 -Suite fault -ProbeSerial $sn
cmake --preset McalBoardTest -B build/DetBoardTest -DDET_STOP_ON_ERROR=ON
cmake --build build/DetBoardTest
.\tests\run-board.ps1 -Suite det -ProbeSerial $sn
```

应用可在复位后用 `Cdd_Fault_Read(&ctx)` 获取上一条有效记录，取证结束后调用 `Cdd_Fault_Clear()`。根据 `ctx.vectorBase` 和当时镜像版本选择匹配的 ELF，用 `arm-none-eabi-addr2line -e <ELF> -f -C <PC>` 查找位置。只有 `frameValid` 为 1 时才使用 PC、LR、xPSR。备份域和 Flash 不承担故障记录持久化。自定义工程要一并链接 `Src/FaultEntry.S`，保持链接脚本中故障记录区、专用栈和普通堆的边界。

### XIP 保护专项

另建含负例的 App A。沿用上面的串口和探针变量，先构建 Release 和 Hboot1。此项也会写入外存，默认留下专项镜像，日志应有 `XIP guard OK`。不要将专项测试镜像部署为应用。

```powershell
cmake --preset AppA -B build/XipGuard -DXIP_GUARD_TEST=ON
cmake --build build/XipGuard
.\tests\boot\run-vcp.ps1 -ProbeSerial $sn -Port $port -GuardTest
```

永久部署时按 [ST-LINK 操作](../toolchain/stlink-gdb-cli.md) 核对当前 ELF 范围。片内演示只刷 Release。双镜像先按[槽 A 流程](../firmware/hboot1-step3.md) 合并保留首块尾部、写入并验证 App A，再刷 Hboot1。不要把 VCP 验收脚本作为永久安装程序。

### 从实测生成候选基线

以下流程仅适用于七项命令均带 `-RestoreFlash` 的恢复验收。直接烧录不生成恢复凭证，不能更新此基线。每次恢复验收将连接信息、目标字节和日志留在本机 flash-backups。片内测试使用快照 test.elf，校验、测试和恢复全部成功才生成 pass.json。外存保留 slot.bin 和实际合成块。只在同一板、同一备份内容、同一批构建的七个成功目录间汇总。示例中的时间戳来自 2026-12-19 实测，重新验收时换成本地目录名。

```powershell
node tools/board-evidence.cjs mcal=20261219-151846-255 efls=20261219-152652-020 wdg=20261219-151900-964 det=20261219-151905-314 fault=20261219-151910-701 app=20261219-151914-172 guard=20261219-151925-462 > build/candidate.json
if ($LASTEXITCODE) { throw 'Evidence check failed' }
```

核对候选文件、固件来源和实测结果，再更新 docs/drivers/baseline.json 和验证记录。日志摘要可检测误配，不能证明记录真实性。外置载荷按槽文件的 PT_LOAD 段间填充 FF 计算，片内按 objcopy 二进制计算。无硬件时用 SDK 离线核验，不能凭重建结果生成实测基线。
