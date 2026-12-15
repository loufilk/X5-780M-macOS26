# Radeon 780M 社区资料与取舍

本次以无界 X5HP4NAG 的 Ryzen H 255、1002:1900 BA、子系统 1D05:5008 和 12 CU 配置为筛选条件。以下是源码评审记录。上游的成功案例不能直接证明这台机器能启动。

## 已经纳入的改动

| 资源 | 对应阶段 | X5 采用范围 |
|---|---|---|
| [nullarc #37](https://github.com/luuumi-dev/nullarc/pull/37) · 7cfbb30d | R17 | 把单独绑定的 framebuffer fetch 从普通绑定掩码移出，沿用现有结构，保留旧行为开关 |
| [#38](https://github.com/luuumi-dev/nullarc/pull/38) · 0eebc59e | R18 | IOSurface 写入者和监视器共用同一平面键，大平面号单独编码 |
| [#39](https://github.com/luuumi-dev/nullarc/pull/39) · 41bf4ea2 | R18 | 封存时记录是否写入，诊断等待默认关闭，排除执行队列和 WindowServer |
| [#32](https://github.com/luuumi-dev/nullarc/pull/32) · c4c15436 | R19 | 仅计算队列增加 ACQUIRE_MEM，同步扩展容量与回绕检查 |
| [#34](https://github.com/luuumi-dev/nullarc/pull/34) · 329b6682 | R19 | 保留本机内存范围与布局核验，把等待元数据和像素验证分开计数 |

这些改动经过本项目适配，未原样合并整个 PR。源码基线和许可见 [README](../README.md)。

## 尚不能直接迁移的方案

- [同款 H 255 的 ThinkBook 报告](https://github.com/luuumi-dev/nullarc/issues/55)记录了 eDP 具备 120 Hz 能力却实际低帧，以及测试其他面板补丁时白屏。其子系统 17AA:3821 与本机不同。[刷新率调试 PR](https://github.com/luuumi-dev/nullarc/pull/59)能调整软件 VBL 时钟，无法独自证明面板刷新与桌面出帧一致。保留本机动态定时与回退策略，不增加强制刷新写入入口。
- [TMR 地址案例](https://github.com/luuumi-dev/nullarc/issues/40)和 [PSP 初始化失败](https://github.com/luuumi-dev/nullarc/issues/47)要求单独确认主板内存布局。其他设备的固件地址不应作为本机默认值。
- [外接显示器记录](https://github.com/luuumi-dev/nullarc/issues/27)与 [VCN 解码记录](https://github.com/luuumi-dev/nullarc/issues/46)可用于设计后续外屏热插拔、色彩、同步和视频解码测试。当前仍为静态与模拟验证。
- [相近的 760M 移植](https://github.com/nerux-real/nullarc-760M)采用不同的 CU 数和屏幕。[OscarrWu 的 780M 项目](https://github.com/OscarrWu/780m-hackintosh)可交叉参考初始化与 DCN 分层。没有混合两套内核驱动或直接替换本机电源控制。
- [内存对象回收](https://github.com/luuumi-dev/nullarc/pull/18)、[进程预算](https://github.com/luuumi-dev/nullarc/pull/17)、[RADV 对象管理](https://github.com/luuumi-dev/nullarc/pull/52)和 [Wave32 路线](https://github.com/luuumi-dev/nullarc/pull/50)涉及多个组件的对象寿命和运行时版本。需先拿到匹配的运行库构建与真实 GPU 完成时序。当前未宣称解决相关卡死或泄漏。
- [同系列 GPU 的命令缓冲区异常报告](https://github.com/luuumi-dev/nullarc/issues/57)是独立的 macOS 现场问题，不能从 Windows ASan 回放通过推断已解决。

## 仍要验证的指标

记录面板实际刷新、VBL 间隔、WindowServer 提交间隔与帧完成延迟四项。对照冷启动、连续开关应用、视频与窗口合成并发、睡眠恢复和外接屏重连。单独报告硬件型号、系统构建号、驱动版本、丢帧与错误数量，不上传序列号、原始 EDID、完整系统日志或个人凭据。
