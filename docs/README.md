# 开发笔记

[项目首页](../README.md) · [项目进展与验收计划](ROADMAP.md) · [代码导航](firmware/project-layout.md) · [驱动手册](drivers/manual.md)

最新实板记录为 [2026-12-27 七项回归](drivers/validation.md)。硬件验证范围以报告为准。日常上板直接烧录，保留新固件。需要复现历史恢复验收时显式指定 `-RestoreFlash`。

## 方案与单板知识分开查阅

- [正式方案与待评审项](firmware/hboot1-app.md)说明项目采用的启动、升级和存储接口方向，单列当前实现。
- [单板启动、存储和恢复机制](board/boot-storage.md)整理 ST 系统固件、硬件约束、引脚依据与验证边界。
- [后续专题](ROADMAP.md#待讲解专题)跟踪尚未展开的讨论。

## 当前开发资料

| 任务 | 从这里开始 |
| --- | --- |
| 接线和首次上电 | [板卡供电与跳线](board/hardware.md) · [外设引脚与资源冲突](board/peripherals-io.md) · [启动排查](firmware/bringup-debug.md) |
| 配置和调试 | [STM32CubeIDE for VS Code](toolchain/stm32cubeide-vscode-zh.md) · [命令行烧录与调试](toolchain/stlink-gdb-cli.md) · [固件测试](../tests/README.md) |
| 设计和集成 | [模块与 AUTOSAR 差距](drivers/design.md) · [缓冲区、回调和调度](drivers/integration.md) · [R24-11 需求追踪](drivers/trace.md) |
| 启动和存储 | [Hboot1 与 App A](firmware/hboot1-app.md) · [内存与存储布局](firmware/memory-storage.md) · [片内 Efls](firmware/efls.md) |
| 外设实现 | [MCU 时钟](firmware/mcu-clock.md) · [Port 与 Dio](firmware/autosar-gpio.md) · [阻塞延时](firmware/project-layout.md#阻塞延时) · [USART3](firmware/uart.md) |
| 查证与记录 | [寄存器索引](reference/registers/README.md) · [ST 资料与实验记录模板](reference/references.md) · [实测基线](drivers/baseline.json) |

## 历史资料

[启动初版方案](history/hboot1-implementation.md) · [构建分区](history/hboot1-step1.md) · [NOR 间接访问](history/hboot1-step2.md) · [单槽 XIP](history/hboot1-step3.md) · [600 MHz 实验](history/clock-600mhz-report.md)

历史报告中的外存 Fls 现名为 Cdd_Nor。当前 Fls 和 Mem 只管理片内第 7 扇区。旧版地址、尺寸、备份步骤及 API 仅用于复盘。实际烧录以当前构建的 ELF、MAP 与[上板流程](drivers/manual.md#上板和恢复)为准。
