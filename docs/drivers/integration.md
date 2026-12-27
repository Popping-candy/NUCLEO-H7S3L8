# 板级配置和回调集成

[手册](manual.md) · [设计](design.md) · [需求编号](trace.md) · [实板证据](validation.md)

适用于本板单核裸机、同一前台任务串行调用、驱动 IRQ 优先级相同的配置。生产系统需要重新分析抢占和资源归属。下述引脚和内部路由汇总在[外设分配表](../board/peripherals-io.md)。

## ECUC 参数交换

CMake 配置阶段从同一个 Board/DriverConfig.json 生成 C 常量、BoardValues.arxml 和 BoardValues.trace.json。ZIP 的 config 目录包含后两项。格式参考 [R24-11 建模示例](https://www.autosar.org/fileadmin/standards/R24-11/CP/AUTOSAR_CP_TR_ModelingShowCases.pdf#page=34) 和[各模块 SWS](design.md)。追踪文件为 92 个参数实例和 8 个引用列出路径、定义、ECUC 编号、类型和值，并记录头文件及 ARXML 的 SHA-256。

| 导出模块 | 参数实例 | 与板级实现的关系 |
| --- | --- | --- |
| Dio | 3 个端口 ID、4 个通道 ID | 端口 B/C/D，通道按端口编号 × 16 + 位号编码 |
| Gpt | 两路各 5 项 | ID、连续或单次、1 MHz、最大值 4294967295、不支持 ECU 唤醒。对应演示实例 |
| Pwm | 6 项 | LD2 变量周期、ID 0、默认占空比、空闲低、周期秒数、高有效 |
| Spi | 42 个值与 8 个引用 | General、Bus、Published。CSIB0 对应 SPI1。引用指向设备、通道和有序作业。仅描述外接板级配置，不代表用例实际驱动 PD14 |
| Mem | 6 项 | 实例号、起始物理地址、扇区数量与大小、最小读取单位和写入页。未填入无实测依据的耐久度 |
| Fls | 21 项 | 片内保留区基址、容量、页大小、两档预算和功能开关。沿用已标过时的传统模块定义 |

文件只包含项目可映射的配置值。没有随包分发 AUTOSAR 定义库和 XSD，不包含全部必选容器、时钟引用、变体、分区或回调。未在第三方工具验证。严格导入仅接受导出的结构、顺序和命名空间，可编辑 PwmPeriodDefault 和 PwmDutycycleDefault。前者按秒保留六位小数，范围 0.000002 至 0.065535，后者是 0 至 32768 的整数。

SPI 可编辑 SpiBaudrate、SpiShiftClockIdleLevel、SpiDataShiftEdge 和两处 SpiDefaultData。波特率用十进制整数，须等于 64000000 除以 2、4、8、16、32、64、128 或 256。空闲 LOW/HIGH 表示 CPOL=0/1。按输出数据改变的边沿约定，TRAILING/LEADING 对应 CPHA=0/1。两处填充值须相同且为 0–255。其余变化均拒绝。示例在配置 Release 后执行，目标文件须不存在。

```powershell
.\tools\import-ecuc.ps1 -InputFile build/Release/generated/BoardValues.arxml -OutputFile build/new-board.json
node tools/configure-drivers.cjs build/new-board.json build/preview/Driver_Cfg.h
git diff --no-index Board/DriverConfig.json build/new-board.json
```

导入器禁用 DTD，限制文档字符数，按原 JSON 生成候选值，再完整比较两份 XML。审核差异后将相应字段合入 Board/DriverConfig.json 并重新生成。主机测试覆盖 251 µs 和 25% 以及 SPI 模式 3、500 kHz、填充值 90 的往返，拒绝非法分频、边沿、引用、两路不同填充值、改动存储模式、非法小数、重复字段、错误命名空间、DTD、改动固定属性和覆盖已有文件。

## Mcu

- `Mcu_InitRamSection(0U)` 按 32 位写入和回读 256 B 的 Mcu_Ram[0]，配置默认字节 00。第 1 段为 A5。只在调用者独占目标段时执行。不要把运行中的 DMA 缓冲或共享对象交给本服务。无法用参数指定任意物理地址。
- `Mcu_SetMode(MCU_MODE_SLEEP)` 在特权线程、PRIMASK=1、BASEPRI=FAULTMASK=0 时执行一次浅睡眠。先为定时器等使能唤醒中断。用 SchM_Enter 屏蔽 IRQ，检查是否仍需休眠，调用后用 SchM_Exit 恢复原值。无唤醒源可能无限等待。中断服务在解屏蔽后执行，返回本身不能判断唤醒原因。RUN 清除深睡和退出即睡标志。

## 定时器操作

| 资源 | 如何使用 | 返回与限制 |
| --- | --- | --- |
| Ocu 通道 0、1 | TIM15 的 CCR1、CCR2 共用 16 位 1 MHz 计数器。相对目标为调用时读数加偏移，绝对目标传入先前读数和目标 | 周期 65536 µs。以模 65536 的距离判断目标是否仍在前方，参考必须在一圈内。等值边界按 OUT 处理，即使返回 OUT 仍写入目标。下次回绕仍可能匹配。单次通知需主动停止 |
| Pwm 通道 0 | 在配置中绑定 notification，启用 PWM_RISING_EDGE、PWM_FALLING_EDGE 或 PWM_BOTH_EDGES | 通知要求周期至少 100 µs。中断按实际 PD13 电平变化筛选。脉冲宽度小于最坏服务延迟会合并或漏报。0% 和 100% 稳定后不重复通知。强制空闲不合成边沿通知 |
| Icu 通道 2 | 先选边沿，按需启用通知，向 StartTimestamp 提供 uint16 数组和容量，单位为元素 | 4 MHz，时间差按 16 位模减。线性满时自动释放并返回容量作索引。环形覆盖，索引指向下个写入位置。回调在每 N 次捕获后触发，配置回调时 N 不能为零 |
| Icu 通道 3 | ResetEdgeCount、EnableEdgeCount、GetEdgeNumbers、DisableEdgeCount | 硬件数上升、下降或双边沿。16 位自然回绕，停用保留读数，重新启用续计 |
| Icu 通道 4 | StartSignalMeasurement 后调用 GetDutyCycleValues，最后 StopSignalMeasurement | CH1 上升沿复位，CH2 下降沿记录高时间。ActiveTime 和 PeriodTime 同为 4 MHz tick。无新配对返回两个零，读取后消费 |

TIM12 通道 1–4 独占硬件，冲突上报 0x16。只在时间戳或计数停止时改对应通道的边沿。时间戳数组须保持有效，环形模式读多项前先停止或由应用建立一致性协议。双边沿和占空比模式相邻事件仅约 8 µs。捕获覆盖或无法配对时停止并上报运行错误 0x82，检查 Det 后重新启动。高频采集与长临界区、Flash 擦写不可并用。

## 通信和数据所有权

| 场景 | 已允许的操作 | 拒绝或失效条件 |
| --- | --- | --- |
| Adc 完成通知 | 从 Adc_ReadGroup 和 Adc_GetStreamLastPointer 二选一。后者返回每通道有效样本数 1，指向原数组首元素 | 消费后 IDLE。忙时指针置空，空闲读另报 0x0C。重新转换可能覆盖原数组。硬件触发固定为线性一轮，显式停止会关闭通知 |
| Can 模式、接收、发送回调 | 已 STARTED 时可立即 Can_Write，提交时复制数据，接收数组仅在回调内有效。发送成功先释放请求再通知 | 回调内禁止模式切换、反初始化和递归分发。存在未决发送时拒绝停机，无任意撤销服务，超时不重发 |
| Eth 申请发送缓冲 | 申请成功至提交前独占。可用项目扩展 Eth_CancelTxBuffer 放弃。索引错误或空目的地址保留原借用 | 合法索引提交后不再使用指针，包括因长度错误被退回的情况。DMA 已接管后不可单独取消。索引会复用 |
| Eth 收发通知 | 发送回调前释放发送资源。接收通知返回前消费源地址和载荷。两类回调均可申请下一帧 | 回调内不递归分发，不切模式。回调外切 DOWN 使全部借用和在途请求失效，不补成功确认。超时恢复后按请求报告失败 |

Can_ConfigType.frameMode 选 CAN_CLASSIC、CAN_FD 或 CAN_FD_BRS。扩展标识置 bit31，FD 请求置 bit30。标准标识 11 位，扩展标识 29 位。FD 控制器兼容经典帧。经典控制器忽略 FD 位，超过 8 B 拒绝。FD 长度 0–8、12、16、20、24、32、48、64 可直接编码，其他长度向上对齐并填 CC。接收长度含填充，原长度由上层约定。状态和计数读取 FDCAN_PSR、ECR，读取有清除部分诊断字段的副作用。按 [ST FDCAN 驱动的消息 RAM 布局](https://github.com/STMicroelectronics/stm32h7rsxx-hal-driver/blob/main/Src/stm32h7rsxx_hal_fdcan.c) 核对。当前只启用内部回环。

## SPI1 调度

| 序列 | 作业 / 通道 | 缓冲区和顺序 |
| --- | --- | --- |
| 0 | 0 / 0，优先级 3 | `Spi_SetupEB` 保存指针和 1–65535 B 长度，后续提交沿用这些指针。可原地收发，其他重叠布局不支持 |
| 1 | 1 / 1，优先级 0 | `Spi_WriteIB` 同步复制 16 B。成功后 `Spi_ReadIB` 复制 16 B 到调用者的数组。首次传输前及该作业失败后读取被拒绝 |
| 2 | 0 后 1 | 不可抢占的两个作业。先设置两组缓冲。片选按作业分别有效，不适用于跨两段保持片选的协议 |

调度尚未开始时优先选择作业 0。重叠作业不能排队。序列 0 和 1 可以同时等待，只有一个硬件单元 0。`Spi_GetStatus` 在队列非空时为 BUSY，`Spi_GetHWUnitStatus(0U)` 只在操作硬件时为 BUSY。同步入口占用总线至返回，不分发结束通知。异步入口需要运行中的 DWT。选择中断模式时，首个请求由软件挂起 IRQ58，后续由 RX、传输结束或错误中断推进。SPI1 主机根据 MISO 读数继续填充 TX FIFO，最多 4 帧未消费。每次服务最多读 8 次状态，无进展就让出处理器。轮询慢或中断延迟时帧间可能停钟。

1. 提交后序列为 PENDING。作业由 QUEUED 变成 PENDING。此时禁止改写关联应用缓冲。重复或共享请求报告运行错误 0x2A，忙时同步请求报告 0x3A。
2. 作业结束先撤片选，再发布作业结果、调用 jobEnd。此时序列仍是 PENDING。在作业回调中可通过 `Spi_Cancel` 阻止下一作业。取消等待中的请求在下一个服务点结算。已经开始的作业继续完成。未执行的作业恢复之前结果。
3. 序列进入 OK、FAILED 或 CANCELED 后调用 sequenceEnd。出错优先于取消。同步最多容许 100000 次连续空转，异步以 10 ms 未推进为超时，另有空转计数保护。出错时复位并重配 SPI1，Det 记录 0x80。设备侧是否需要重新同步由上层判断。
4. 回调无参数。仅使用结果和单元查询、取消及空闲通道的缓冲服务。禁止在通知中再次提交、递归调度、改模式或反初始化。中断模式的回调在 IRQ58 执行，可能早于提交函数返回。select 钩子只应操作片选。回调不要等待另一条中断。

## 引脚归属

`Port_TryInit` 和 `Port_Init` 使用相同校验。前者回报是否成功。应用先设置可用的 Dio 集合，随后才启动 Icu 和 Pwm。选择带外部片选的板级 SPI 时，以 `Board_InitSpi1` 装入含 CS、LED、B2 的整张表。Icu 要求 PC13 在表中且为输入。SPI 保留 PA5、PA6、PB5、PD14，测试配置只实际复用前两根线。有驱动持有表中任一 Dio 时不能替换整表。PWM、Icu、SPI 和 I²C 反初始化释放所有权，未恢复物理引脚的原模式。需要重装表时先退出持有相关引脚的驱动。

PA13/PA14 保留给 SWD。VCP、ETH 参考时钟、MDC/MDIO 配好后保留到复位，允许本驱动重配。GPIO 复用操作先核对整批引脚。同一前台任务负责所有初始化。不能阻止直接写寄存器、从其他任务绕过 Port 或应用用 Dio 主动改变已分配的片选。配置中保留的引脚不等于已验证的外部电气连接。
