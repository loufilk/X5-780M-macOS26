# R51–R100 社区代码与技术取舍

| 来源 | 本轮采用或排除的部分 |
|---|---|
| [Mesa RADV](https://docs.mesa3d.org/drivers/radv.html) 与 [Meson](https://docs.mesa3d.org/meson.html) | 固定 [Mesa 镜像提交](https://github.com/chaotic-cx/mesa-mirror/tree/f5cb8ee032adabef599ae892ec4e42d796b84da9)，沿用 NIR、ACO 和 AMD Vulkan 后端，配置单一 Darwin 目标。 |
| [Cobalt64](https://github.com/Almosst-DEV/Cobalt64/tree/d1f7bad8408a0a2c016b067c477422975a59de44/mesa-patches) 与 [nullarc Phoenix](https://github.com/luuumi-dev/nullarc/tree/e1bbe9d0bd872786c25cec5cfe0c41432ed5e4c7/mesa-patches-phoenix) | 保留九层 Darwin 和七层 Phoenix 补丁。通过 [清单](../darwin/layers.json) 锁定输入。在 X5 上，旧 Navi48 的 SCANX 22 与 Phoenix 的画面完成标记 22 用途不同。旧导出保留符号并返回 ENOSYS，Metal 插件使用 PhxBringup 专属通路。 |
| [句柄复用 #52](https://github.com/luuumi-dev/nullarc/pull/52) | 沿用先移除对象再释放的思路，增加重复标识、拒绝无效标识、查表与引用期检查。详见 [R58](R58.md) 和 [R62](R62.md)。 |
| [Wave32 #50](https://github.com/luuumi-dev/nullarc/pull/50) 与 [等待上限 #39](https://github.com/luuumi-dev/nullarc/pull/39) | 分开核对 Vulkan 子组和 Metal 逻辑 SIMD 宽度。命令完成等待设置超时，超时无法取消已提交任务。 |
| [Tahoe 故障记录 #57](https://github.com/luuumi-dev/nullarc/issues/57) | 不同机器报告在命令缓冲与日志函数附近崩溃。缩减日志栈空间，处理重入和并发初始化。仍缺 X5 原生崩溃复现。 |
| [刷新变更 #59](https://github.com/luuumi-dev/nullarc/pull/59) 与 [休眠 #49](https://github.com/luuumi-dev/nullarc/pull/49) | 作为真机回归线索。外屏模式切换和其他板型的唤醒流程不能证明本机持续 120 Hz 或恢复状态。 |
| [Vulkan Loader 接口](https://github.com/KhronosGroup/Vulkan-Loader/blob/main/docs/LoaderDriverInterface.md) | 检查 ICD 导出、动态依赖和相对清单。X5 插件直接绑定同包的 ICD，拒绝未匹配的标记与设备。 |
| [metal2vulkan](https://github.com/steelbrain/metal2vulkan/tree/44bce65f9cdfee14d434065ddfd622a77eeaf33d) | 单独建立 Windows 参考转换实验，保留三个审核过的 SPIR-V 哈希。Darwin 侧仍使用 [nullarc 发行包](https://github.com/luuumi-dev/nullarc/releases) 中的转换器，两者需要分别验证。 |

上游提案只用于定位代码与讨论。请依照各自许可获取输入，保留署名。R100 没有重新发布第三方运行库或 Apple 工具。
