# R24-11 需求与可执行检查

[设计范围](design.md) · [实测](validation.md) · [分项用例](../../tests/mcal/requirements.c) · [集成用例](../../tests/mcal/board.c)

SDK 的 `config/Requirements.trace.json` 按完整 SWS 编号列出本表的检查范围、源文件、行号、用例入口和镜像。镜像与实测基线匹配时附带日志索引及摘要。该映射只定位检查用例，完整条款的符合性仍需单独评审。

基线是 AUTOSAR Classic R24-11 的 [Det](https://www.autosar.org/fileadmin/standards/R24-11/CP/AUTOSAR_CP_SWS_DefaultErrorTracer.pdf)、[Mcu](https://www.autosar.org/fileadmin/standards/R24-11/CP/AUTOSAR_CP_SWS_MCUDriver.pdf)、[Port](https://www.autosar.org/fileadmin/standards/R24-11/CP/AUTOSAR_CP_SWS_PortDriver.pdf)、[Dio](https://www.autosar.org/fileadmin/standards/R24-11/CP/AUTOSAR_CP_SWS_DIODriver.pdf)、[Gpt](https://www.autosar.org/fileadmin/standards/R24-11/CP/AUTOSAR_CP_SWS_GPTDriver.pdf) 和 [Icu](https://www.autosar.org/fileadmin/standards/R24-11/CP/AUTOSAR_CP_SWS_ICUDriver.pdf)。存储用例 RunJobs、RunModes、RunMem、RunRecords 见[独立 Flash 套件](../../tests/efls/board.c)。其余模块原文链接见[模块范围](design.md)。下表用模块名和五位数字还原条目，例如 `SWS_Mcu_00138`。行内描述为本项目测量范围。相同服务的其他参数、并发组合、配置变体及规范的其他条目仍需评审。

| 模块 | 条目 | 用例 | 核对内容 |
| --- | --- | --- | --- |
| Det | 00020 00024 | Case_Det | 未初始化的运行错误不入环，重新初始化后读不到历史数据 |
| Det | 00014 00035 00052 | Case_Det | 回调收到服务及实例参数，版本空指针通知，嵌套报告保留在环内 |
| Det | 00011 | Case_Versions | 版本结构与本地错误事件 |
| Mcu | 00125 00132 00133 00135 | Case_Clock | 未初始化的 PLL、复位原因与非零无效原始值，以及服务号 |
| Mcu | 00019 00006 | Case_Clock | 拒绝掩码外时钟，初始快照与 RCC_RSR 一致 |
| Mcu | 00138 00008 00140 | Case_Clock | 启动后仍由 HSI 供时，轮询锁定后分配 PLL。是否等待锁定另查 Mcu_DrvInitClock 源码 |
| Mcu | 00122 00142 | Case_Clock | PLL 未锁返回失败并记录错误，CR 和 CFGR 不变 |
| Mcu | 00011 00021 | Case_Clock | 两段分别填充、跨段保持、无效段拒绝。写入宽度由源码与指令核对 |
| Mcu | 00020 | Case_Clock | 未配置的模式保留 SCR，拒绝在未屏蔽 IRQ 时进入睡眠 |
| Mcu | 00147 | Test_Sleep | RUN 与浅睡眠，WFI 返回时 TIM2 挂起，恢复 PRIMASK 后才执行通知 |
| Mcu | 00162 | Case_Versions | 版本服务 |
| Port | 00087 00055 | Case_Port | 重复条目整批拒绝，输出初值读回。锁存与 MODER 的写入次序查 Gpio_RegConfigure |
| Port | 00060 | Case_Port | 人为改动固定引脚后刷新方向且保留锁存 |
| Port | 00061 00063 00138 | Case_Dio | 可变方向不被刷新覆盖，方向切换保留预装值 |
| Port | 00225 | Case_Versions | 版本空指针 |
| Dio | 00074 00075 00114 | Case_Dio | 未配置通道、未配置端口、伪造组描述被拒绝 |
| Dio | 00029 00079 00109 | Case_Dio | PD10 内下拉输入时写高，采样低、锁存高，切成输出后采样高 |
| Dio | 00004 00040 00201 00203 | Case_Dio | 整端口、组与掩码写跳过输入 |
| Dio | 00191 00192 00193 | Case_Dio | 输入翻转只返回采样，输出翻转后检查 ODR |
| Dio | 00189 | Case_Versions | 版本空指针 |
| Gpt | 00338 | Case_Versions | 版本空指针 |
| Gpt | 00220 00222 00223 00307 | Case_Gpt | 未初始化时拒绝服务，拒绝重复初始化 |
| Gpt | 00377 00379 00218 | Case_Gpt | 无回调的通知请求和零目标 |
| Gpt | 00084 00234 | Case_Gpt | 运行中重启及反初始化上报运行错误 |
| Gpt | 00295 00301 00297 00303 00343 | Case_Gpt | 初始值、停止快照、经过量与剩余量 |
| Gpt | 00185 00299 00305 00099 00344 | Case_Gpt | 单次到期后剩余为零，重复停止不报错，通知内重启 |
| Gpt | 00107 00105 00008 | Case_Gpt | 通知默认为关，重新开门后检查 PSC 和 DIER 复位值 |
| Gpt | 00186 | Test_Timers | 连续模式实际通知间隔与停止快照 |
| Icu | 00140 00083 00136 | Test_Timers | TIM12 捕获内部 HSI 分频周期及停止后读零 |
| Icu | 00317 00063 00064 00065 | Test_Capture | TIM12 从缓冲首项起写，单边沿和双边沿间隔、线性自动停止及环形覆盖 |
| Icu | 00318 00319 00320 00354 | Test_Capture | 通知开关、间隔计数、回调内停止及配置回调时的零间隔错误 |
| Icu | 00163 00108 00067 00166 00071 00135 | Test_Capture | 错误通道、空缓冲长度、未启动停止及下一个写入位置 |
| Icu | 00072 00078 00073 00079 00080 | Test_Capture | 计数清零、选择边沿、暂停保持与恢复累加 |
| Icu | 00084 00137 00344 00180 00181 | Test_Capture | 两个捕获单元配对、未采样或已消费读零、错误通道和空指针 |
| Icu | 00212 00356 | Case_Versions | 版本结构和空指针 |
| Adc | 00302 | Case_Errors | 未初始化的最后样本查询清空指针并报告开发错误 |
| Adc | 00375 00214 00387 00216 00215 00218 00327 | Test_Adc | 每通道一个样本，指向第一个通道。错误组、空闲、忙、完成、回调内消费后再次读取 |
| Adc | 00155 00241 00157 00304 00361 | Test_Adc | 显式停止软件或硬件转换关闭通知，下一次仍能读到结果。重复停止报告空闲 |
| Adc | 00376 00458 | Case_Versions | 版本结构和空指针 |
| Adc | 00307 00420 00353 | Test_Adc | 初始化状态、结果缓冲和忙时重复使能硬件触发 |
| Can | 00224 00177 | Case_Versions | 版本结构和空指针 |
| Can | 00199 | Test_Can | 无效控制器号不改变状态 |
| Can | 00213 00031 | Test_CanCallbacks | 轮询释放发送请求后回调再次提交，第二次写返回忙 |
| Can | 00395 | Test_CanFifo | 读 FIFO0 时检测硬件溢出标志，报告一次运行错误 0x01，清除后继续接收 |
| Can | 00486 00502 | Test_CanFd | 标准和扩展 ID，FDF、BRS、0 到 64 B 的 DLC 编码、逐字节填充检查 |
| Can | 91005 91006 91007 91008 | Test_CanFd | 未初始化、错误控制器、空指针和内部回环正常错误状态 |
| Can | 00512 00513 00514 00515 00517 00518 00519 00520 | Test_CanFd | 发送与接收错误计数的参数检查和零读数 |
| Crc | 00021 00011 | Case_Versions | 版本结构和本地软件版本 |
| Eth | 00106 | Case_Versions | 版本结构 |
| Eth | 00393 | Case_Errors | 初始化前请求 ACTIVE |
| Eth | 00394 00396 | Test_Eth | 查询状态时检查控制器编号与空指针 |
| Eth | 00276 00281 00092 | Test_EthCallbacks | 错误索引释放被拒，DOWN 撤销未提交或 DMA 在途的缓冲，重新激活 |
| Eth | 00129 00132 00134 | Test_EthCallbacks | 非 ACTIVE 时拒绝发送、接收及确认 |
| Eth | 00101 00102 | Test_EthCallbacks | 确认内重新申请缓冲并发送，关闭确认后仍能回收描述符。使用本地回调 |
| Mem | 00001 00002 00087 00090 | RunMem | 预编译空配置、非空拒绝、初态 OK、版本空指针和错误实例 |
| Mem | 00004 00005 00006 00072 00007 | RunMem | 读取的实例、指针、地址、长度与冲突，请求被拒绝时不写目标 |
| Mem | 00009 00010 00011 00012 00013 00035 | RunMem | 写入的实例、源、地址、长度和冲突，页不对齐不自动修正 |
| Mem | 00015 00016 00017 00018 | RunMem | 扇区擦除的实例、地址、长度和挂起冲突 |
| Mem | 00022 00023 00024 00025 | RunMem | 判空的实例、地址、长度和冲突 |
| Mem | 00029 00030 00031 00066 00067 00076 | RunMem | 主函数前保持挂起，读取和写入成功，重复写入失败，非空页返回 INCONSISTENT |
| Mem | 00079 00020 00061 | RunMem | 主函数前反初始化撤销请求，通过软件上报错误取消写，未触发硬件 ECC |
| Mem | 00082 00091 00092 00026 00027 00070 | RunMem | 暂停、继续及硬件扩展服务的参数检查与不可用返回 |
| Mem | 10014 | RunRecords | 物理扇区擦除，检查主函数前后的状态及全区内容 |
| Fls | 00259 00363 | Case_Versions | 版本结构和空指针 |
| Fls | 00323 00324 00358 | RunJobs | 未初始化读结果返回 FAILED 并报错，初始化后 IDLE 和 OK |
| Fls | 00229 00230 00336 00033 00147 | RunModes | 写入中止、重复取消、只通知一次，立即接续新作业 |
| Fls | 00268 00155 00156 00312 | RunModes | 重复初始化拒绝、空闲切换模式、忙时保持原预算 |
| Fls | 00039 00040 00385 | RunModes | 空闲无动作，慢速及快速多轮读写、非对齐读取与比较 |
| Fls | 00373 00374 00375 00376 00377 00378 00379 00380 00381 | RunModes | 异步判空的边界、状态、分轮和结果 |
| Fls | 00055 00313 | RunModes | 最后一页非空则前面也不编程，失败后报告 07 |
| Fls | 00037 00200 00345 | RunJobs | 擦、写、读、比较和比较不一致 |
| Fls | 00346 | RunModes | 完成回调读到 IDLE 和 OK，提交下一次读取 |
| Ocu | 00123 00126 | Case_Versions | 版本结构和空指针 |
| Ocu | 00011 00039 00040 00043 00137 | Test_Ocu | 初始化计数但尚未比较通知，拒绝重复初始化及运行中反初始化 |
| Ocu | 00052 00055 00056 00057 00059 00060 00063 | Test_Ocu | 通道启停、重复启动、重复停止，停止后计数仍增加 |
| Ocu | 00072 00081 00086 00090 | Test_Ocu | 无引脚时拒绝输出动作，计数值和初始化前返回值 |
| Ocu | 00092 00098 00101 00106 00107 | Test_Ocu | 绝对、相对阈值，越过参考区间、替换旧目标以及跨回绕重装 |
| Ocu | 00109 00114 00116 00121 00047 00136 | Test_Ocu | 禁止及恢复通知，未配置通知的通道，反初始化后门控关闭 |
| Pwm | 00023 00024 00021 10086 | Test_PwmNotifications | 实际电平筛选通知，切换上升、下降、双边沿，回调自禁用，空闲后更新周期重启 |
| Pwm | 00103 | Case_Versions | 版本结构 |
| Pwm | 20002 | Case_Errors | 未初始化时获取输出状态 |
| Spi | 00184 | Case_Versions | 版本结构 |
| Spi | 00350 00352 | Test_Serial | 同步传输完成后的作业与序列结果 |
| Spi | 00015 00151 00283 00233 00246 | Test_SpiAsync | 初值、默认轮询、重复初始化保留配置并报 4A |
| Spi | 00021 00022 00253 00301 00302 | Test_SpiAsync | 忙时拒绝退出，空闲反初始化并归还 SPI1SEL 和引脚 |
| Spi | 00016 00018 00023 00305 00306 00313 00314 | Test_SpiAsync | IB 通道正常及空源写、忙拒绝、回调读和 16 字节边界。未观测 MOSI |
| Spi | 00036 00058 00067 | Test_SpiAsync | EB 持续使用、改配 1 字节、丢弃接收 |
| Spi | 00002 00059 00093 00055 | Test_SpiAsync | 作业 1 先排队，作业 0 优先。序列 2 依次执行 0 和 1 |
| Spi | 00020 00194 00157 00292 00293 00309 00310 | Test_SpiAsync | 提交、排队、进行、成功、硬件错误后失败和再次使用 |
| Spi | 00081 00266 00086 00243 00135 00245 | Test_SpiAsync | 重复序列、共享作业和同步冲突分别报 2A 或 3A |
| Spi | 00057 00071 00073 00119 00120 00048 | Test_SpiAsync | 异步成功、失败及取消通知，片选结束在作业通知前，序列通知最后 |
| Spi | 00144 00145 | Test_SpiAsync | 等待中取消不拉片选，执行中取消完成当前作业，作业回调也能取消下一项 |
| Spi | 00128 00328 00329 00195 | Test_SpiAsync | 同步与异步使用同一总线，阻塞停滞和真实 OVR，释放片选后重试 |
| Spi | 00348 00349 00141 00143 00288 | Test_SpiAsync | 单元 0 工作、空闲，非法单元返回 UNINIT，报 0E |
| Spi | 00336 00337 00171 00361 00362 00189 | Test_SpiAsync | 忙时禁止切模式，IRQ58 独立完成、超时监督，切回轮询 |
| Spi | 00004 00237 00238 00240 00241 00031 00032 00060 00258 00242 | Test_SpiAsync | 错误的通道类型、作业、序列、长度、单元与初始化顺序 |
| Spi | 00324 00026 | Test_SpiAsync | 读取取消后序列状态、未执行作业及失败作业结果 |
| Spi | 00054 | Test_IrqLoad | 不配片选或结束回调，四路定时器中断下执行四次最长 EB |
| Wdg | 00109 00174 | Case_Versions | 版本结构和空指针 |
| Wdg | 00090 | Case_Errors | 无效配置被拒绝，未启动 IWDG |

`node --test tests/config/trace.test.cjs` 检查编号格式、重复项、用例存在且被调用。它不判断规范语义。实板报告的 `failure` 大于 10000 时减去 10000 定位 requirements.c 行号，其余非零值对应 board.c。

## 服务号核查

下表数字均为十六进制。对应 API 顺序与服务号一一对应。开发错误通过 Det_ReportError 上报，Gpt 的两种忙状态通过 Det_ReportRuntimeError 上报。模块编号按十进制显示。

| 模块及编号 | 已实现服务 | 服务号 |
| --- | --- | --- |
| Det 15 | Init、ReportError、Start、GetVersionInfo、ReportRuntimeError、ReportTransientFault | 00、01、02、03、04、05 |
| Mcu 101 | Init、InitRamSection、InitClock、DistributePllClock、GetPllStatus、GetResetReason、GetResetRawValue、PerformReset、SetMode、GetVersionInfo | 00、01、02、03、04、05、06、07、08、09 |
| Port 124 | Init、SetPinDirection、RefreshPortDirection、GetVersionInfo | 00、01、02、03 |
| Dio 120 | ReadChannel、WriteChannel、ReadPort、WritePort、ReadChannelGroup、WriteChannelGroup、FlipChannel、GetVersionInfo、MaskedWritePort | 00、01、02、03、04、05、11、12、13 |
| Gpt 100 | GetVersionInfo、Init、DeInit、GetTimeElapsed、GetTimeRemaining、StartTimer、StopTimer、EnableNotification、DisableNotification | 00、01、02、03、04、05、06、07、08 |
| Ocu 125 | Init、DeInit、StartChannel、StopChannel、SetPinState、SetPinAction、GetCounter、SetAbsoluteThreshold、SetRelativeThreshold、GetVersionInfo、DisableNotification、EnableNotification | 00、01、02、03、04、05、06、07、08、09、0A、0B |
| Icu 122 | StartTimestamp、StopTimestamp、GetTimestampIndex、ResetEdgeCount、EnableEdgeCount、DisableEdgeCount、GetEdgeNumbers、GetDutyCycleValues | 09、0A、0B、0C、0D、0E、0F、11 |
| Pwm 121 | DisableNotification、EnableNotification | 06、07 |
| Can 80 | GetControllerErrorState、GetControllerRxErrorCounter、GetControllerTxErrorCounter | 11、30、31 |
| Spi 83 | Init、DeInit、WriteIB、AsyncTransmit、ReadIB、SetupEB、GetStatus、GetJobResult、GetSequenceResult、GetVersionInfo、SyncTransmit、GetHWUnitStatus、Cancel、SetAsyncMode、MainFunction_Handling | 00–0D、10 |
| Mem 91 | Init、GetVersionInfo、MainFunction、GetJobResult、Read、Write、Erase、PropagateError、BlankCheck、HwSpecificService、DeInit、Suspend、Resume | 01–0D |
| Fls 92 | Init、Erase、Write、Cancel、GetStatus、GetJobResult、MainFunction、Read、Compare、SetMode、BlankCheck、GetVersionInfo | 00–0A、10 |
| Adc 123 | GetStreamLastPointer | 0B |

其余版本服务核对 GetVersionInfo，服务号按十六进制计。Adc 为 0A，Can 为 07，Crc 为 04，Eth 为 0D，Fls 为 10，Icu 为 12，Pwm 为 08，Spi 为 09，Wdg 为 04。Crc 不接入 Det，空指针时直接返回。除版本外只覆盖表中列出的个别状态和开发错误。

## 已知偏差和验证界限

- Det 的 00208、00026 要求开发错误停止执行。默认回归构建保留记录并返回。`-DDET_STOP_ON_ERROR=ON` 使调用上下文停在循环里，不提供整车安全状态或看门狗策略。只配置一个开发钩子和一个运行钩子，回调执行时其他报告仅入环。瞬态接口保留兼容，R24-11 已标过时。
- 采用显式传入配置指针的模型，不实现预编译变体的空指针默认表。仅初始化板级选定引脚，未对未用引脚做全车静态配置。动态引脚权限、组对象地址校验、时钟掩码和 `Mcu_ApplyClock` 为本项目约定。
- Mcu 的失锁检查使用已停止的 PLL 和零次轮询预算。未注入物理晶振故障。复位快照只在首次初始化时读取。未在该用例中主动执行系统复位。
- GPT 仅两个通道，硬件复位抽查 PSC 与 DIER。回调内重启验证单核 IRQ 路径。未验证多核、异步重配置、时钟切换期间的中断或所有唤醒相关条目。Icu 第二通道固定上升沿，保留最近周期。
