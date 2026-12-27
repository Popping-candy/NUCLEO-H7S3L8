# 开发笔记

**当前版本**　[驱动包用户手册](drivers/manual.md) · [设计和模块边界](drivers/design.md) · [2026-12-27 回归](drivers/validation.md) · [总线、缓冲和配置](drivers/integration.md) · [R24-11 需求追踪](drivers/trace.md)

早期记录中的外存 Fls 已迁移到 Cdd_Nor。当前 Mem 和 Fls 只管理片内第 7 扇区。当前工作采用 Classic R24-11 接口子集，旧报告中的构建尺寸及 API 名称以当时版本为准。

[返回项目首页](../README.md)

[Hboot1 与 App 启动方案](firmware/hboot1-app.md) · [实施与阶段报告](firmware/hboot1-implementation.md) · [后续模块路线图](firmware/roadmap.md) · [固件测试](../tests/README.md)

## 当前进度

| 项目 | 当前情况 |
| --- | --- |
| 启动与时钟 | 片内启动，配置 VTOR、FPU 和 PLL1。实板读回 PLL 已锁定，寄存器推算 CPU 600 MHz、AXI/AHB 300 MHz、APB 150 MHz。 [MCU 时钟](firmware/mcu-clock.md) · [600 MHz 验证报告](firmware/clock-600mhz-report.md) |
| GPIO 与延时 | Port / Dio 提供封装引脚编号和数字 I/O，默认初始化三灯和 B2。流水灯的 GPIO 状态与约 1 秒的相邻步进间隔已在板上核对。 [GPIO](firmware/autosar-gpio.md) · [延时](firmware/project-layout.md#阻塞延时) |
| 调试串口 | USART3 使用 PD8/PD9 AF7 和板载 ST-LINK VCP。PLL1 600 MHz、192 MHz 和 HSI 回退均已验证启动日志与字节回显。 [Uart 实测](firmware/uart.md) |
| 片内存储 | Efls 数据区在第 7 扇区。临时固件已通过擦除、首尾编程、读回和非法操作拒绝验证。测试后恢复原流水灯及扇区数据。 [Efls 实测](firmware/efls.md) |
| 烧录与调试 | SWD AP 1 命令行烧录、校验、复位、硬件断点、单步和回读均有实测。 [操作流程](toolchain/stlink-gdb-cli.md) |
| 外置 NOR | XSPI2 间接访问已上板。JEDEC/SFDP、跨 16 MiB 和容量末端读取、跨页编程及擦除已验证。 [第 2 步报告](firmware/hboot1-step2.md) |
| App A XIP | Hboot1 已启动外置 App A，实板验证时钟、运行时、流水灯、串口及坏镜像拒绝。真断电与实体 B2 结果见阶段报告。 [第 3 步报告](firmware/hboot1-step3.md) |

第一次接触这个工程时，依次看[工程文件](firmware/project-layout.md)、[板卡供电与引脚](board/hardware.md)和[上板验证顺序](firmware/bringup-debug.md)。

## 按问题查找

| 分类 | 笔记 |
| --- | --- |
| 板卡 | [原理图与接线](board/hardware.md) · [指示灯数量与含义](board/hardware.md#共有多少指示灯) · [GPIO 入门与 LD1 点灯](board/peripherals-io.md#gpio-入门与-ld1-点灯) · [外设接线与验证](board/peripherals-io.md) |
| 固件 | [源码、构建和产物](firmware/project-layout.md) · [启动与调试排查](firmware/bringup-debug.md) · [内存与存储](firmware/memory-storage.md) · [Efls 片内 Flash](firmware/efls.md) · [MCU 启动与时钟](firmware/mcu-clock.md) · [AUTOSAR GPIO](firmware/autosar-gpio.md) · [USART3 调试串口](firmware/uart.md) |
| 工具链 | [STM32CubeIDE for VS Code 中文指南](toolchain/stm32cubeide-vscode-zh.md) · [ST-LINK/GDB 命令行实测](toolchain/stlink-gdb-cli.md) |
| 参考 | [全片外设寄存器表](reference/registers/README.md) · [ST 原文与中文对照](reference/references.md) · [实验记录模板](reference/references.md#实验记录模板) |
