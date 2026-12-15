# R21–R50 社区代码与适用范围

本轮检索覆盖 GitHub 仓库、派生分支、问题记录与未合并提案。下表列出会改变 X5 实现或验证方法的资料。提案编号只定位讨论和代码。合并状态、其他机器的运行结果均不作为这台机器的验收依据。

| 技术问题 | 社区代码与案例 | X5 的取舍 |
|---|---|---|
| 显存与映射释放 | [内存预算 #17](https://github.com/luuumi-dev/nullarc/pull/17)、[延迟释放 #18](https://github.com/luuumi-dev/nullarc/pull/18) | [R21](R21.md) 至 [R24](R24.md) 共享锁页预算、稀疏槽位遍历、提交边界和带超时的同步回收。超时保留映射。 |
| Darwin RADV 句柄复用 | [Cobalt64 基准](https://github.com/Almosst-DEV/Cobalt64/tree/d1f7bad8408a0a2c016b067c477422975a59de44/mesa-patches)、[Phoenix 补丁](https://github.com/luuumi-dev/nullarc/tree/e1bbe9d0bd872786c25cec5cfe0c41432ed5e4c7/mesa-patches-phoenix)、[AgnoyZ #52](https://github.com/luuumi-dev/nullarc/pull/52) | [R25](R25.md) 沿用已有代码，在释放前解绑旧表项，单独验证目标函数。完整 Mesa 链接与 macOS 运行待做。 |
| 计算与缓存 | [Wave32 #50](https://github.com/luuumi-dev/nullarc/pull/50)、[原子发布 #19](https://github.com/luuumi-dev/nullarc/pull/19) | [R26](R26.md) 限定设备能力与线程组，自动选择保持默认。[R28](R28.md) 和 [R29](R29.md) 处理同名缓存竞争与损坏。Windows 运行结果不决定 Darwin 的最优波宽。 |
| 共享纹理与摄像 | [用途 #15](https://github.com/luuumi-dev/nullarc/pull/15)、[方向 #22](https://github.com/luuumi-dev/nullarc/pull/22)、[同步 #39](https://github.com/luuumi-dev/nullarc/pull/39) | 基线已有 drawable 处理。[R27](R27.md) 保留显式用途和多平面限制。[R44](R44.md) 仅枚举格式，录制、方向与会议应用仍要实测。 |
| 视频 | [VCN #51](https://github.com/luuumi-dev/nullarc/pull/51)、[硬解讨论 #46](https://github.com/luuumi-dev/nullarc/issues/46) | [R31](R31.md) 至 [R33](R33.md) 延续 VCN 源码，增加色彩和逐平面检查、时间线与往返探针。VideoToolbox 可能回退到软件，必须分别看编解码标志。 |
| 时序与白屏 | [面板 #35](https://github.com/luuumi-dev/nullarc/pull/35)、[定时器 #36](https://github.com/luuumi-dev/nullarc/pull/36)、[刷新率 #59](https://github.com/luuumi-dev/nullarc/pull/59)、[同 PCI ID 的 ThinkBook #55](https://github.com/luuumi-dev/nullarc/issues/55) | 同款核显也有面板差异。[R30](R30.md) 和 [R46](R46.md) 分开统计定时器和回调延误。保留已配置显示管线，避免强制改时序。 |
| 电源恢复 | [空闲功耗 #14](https://github.com/luuumi-dev/nullarc/pull/14)、[休眠 #20](https://github.com/luuumi-dev/nullarc/pull/20)、[GFXOFF #25](https://github.com/luuumi-dev/nullarc/pull/25) | [R36](R36.md) 到 [R40](R40.md) 先校验映射、队列和恢复顺序。其他机型的时钟策略、风扇与功耗数字未套用。 |
| 笔记本适配 | [WUJIE15XA](https://github.com/QiRanChenk/MECHREVO-WUJIE15XA-8745HS-Hackintosh)、[无界 14X 命令缓冲崩溃 #57](https://github.com/luuumi-dev/nullarc/issues/57)、[上游已知问题](https://github.com/luuumi-dev/nullarc/blob/main/KNOWN_ISSUES.md) | 沿用可审查的设备来源与上游声明。X5 的设备、板号和屏幕另行核验。保留清屏与绘制两条独立检测路径，便于区分提交和着色器故障。该崩溃在 X5 尚无复现。 |

[上轮资料](COMMUNITY.md) · [本轮复现与缺口](R50.md) · [第三方声明](../THIRD_PARTY_NOTICES.md)
