# 社区实现与本机取舍

本机目标是 X5HP4NAG，H 255、Radeon 780M、1002:1900、修订 BA、子系统 1D05:5008。上游 [nullarc 固定基线](https://github.com/luuumi-dev/nullarc/tree/e1bbe9d0bd872786c25cec5cfe0c41432ed5e4c7) 与 [VCN 参考版本](https://github.com/luuumi-dev/nullarc/tree/53f79f20f0bc0d42f0dc695a0c7378ca2994d26e) 继续分别使用。下面区分代码依赖、参考方案和其他机器上的反馈。PR 链接只指向讨论或补丁，不能据此推断已合并。

## 启动与硬件队列

参考 | 对本机工作的影响
--- | ---
[Linux PSP 协议](https://github.com/torvalds/linux/blob/master/drivers/gpu/drm/amd/amdgpu/psp_gfx_if.h) 和 [AMDGPU PSP](https://github.com/torvalds/linux/blob/master/drivers/gpu/drm/amd/amdgpu/amdgpu_psp.c) | 核对固件的状态、返回长度、实际地址与栅栏。R301–R310 把首次失败绑定到服务和启动代次。未收到完成信号时保留未知状态，不把旧值当成 PSP 返回码。
[Linux MES 概述](https://docs.kernel.org/7.1/gpu/amdgpu/gc/mes.html) 和 [MES 11 源码](https://github.com/torvalds/linux/blob/master/drivers/gpu/drm/amd/amdgpu/mes_v11_0.c) | 对照调度器包、门铃和队列。R311–R320 重放两条队列的启动过程，检查通知、双份图形前导数据与过期等待。不能将其他固件版本的常量直接移植到这块板。
[问题 40](https://github.com/luuumi-dev/nullarc/issues/40)、[PR 58](https://github.com/luuumi-dev/nullarc/pull/58) 与 [问题 47](https://github.com/luuumi-dev/nullarc/issues/47) | 上游讨论涉及地址计算、虚拟化环境页表和另一款 15bf 设备拒绝 TMR。X5 继续使用实测窗口计算和布局核对。R397 增加冷启动前后对比。没有把虚拟化专用路径或 15bf 的错误码当成本机结论。
[Mesa RADV](https://docs.mesa3d.org/drivers/radv.html)、[PR 52](https://github.com/luuumi-dev/nullarc/pull/52) 和 [Vulkan 同步示例](https://docs.vulkan.org/guide/latest/synchronization_examples.html) | 使用已有 RADV 和 ACO。R321–R330 处理批量同步、等待、句柄生命周期和提交前检查。R386–R398 对照构建树中 src/amd/vulkan/radv_cmd_buffer.c，检查两种引擎发出的间接调度、网格参数地址和编译后代码。
[XNU 延迟回调实现](https://github.com/apple-oss-distributions/xnu/blob/main/osfmk/kern/thread_call.c) 和 [PR 49](https://github.com/luuumi-dev/nullarc/pull/49) | R361–R370 处理睡眠和卸载时尚未退出的回调、窗口变化与新代次。没有部署迷你主机的后台重启服务。模拟唤醒只验证状态处理。

## Metal 与桌面

参考 | 对本机工作的影响
--- | ---
[PR 19](https://github.com/luuumi-dev/nullarc/pull/19) 和 [问题 57](https://github.com/luuumi-dev/nullarc/issues/57) | 采用同目录临时文件再发布的缓存策略，减少大型局部数组。报告崩溃的是另一台无界 14X、8845HS。栈帧缩小不代表该崩溃已定位或修复。
[PR 28](https://github.com/luuumi-dev/nullarc/pull/28)、[PR 39](https://github.com/luuumi-dev/nullarc/pull/39) 和 [PR 34](https://github.com/luuumi-dev/nullarc/pull/34) | 参考共享图像发布等待和帧缓冲回收方案。R371–R380 增加同一 PCI 父设备约束、有限等待、帧引用保留与超时处理。尚未实测会议软件或 WindowServer。
[metal2vulkan 调度实现](https://github.com/steelbrain/metal2vulkan/blob/44bce65f9cdfee14d434065ddfd622a77eeaf33d/crates/metal2vulkan/src/lower/dispatch.rs)、[Apple 非均匀网格](https://developer.apple.com/documentation/metal/mtlcomputecommandencoder/dispatchthreads%28_%3Athreadsperthreadgroup%3A%29) 和 [Apple 间接参数](https://developer.apple.com/documentation/metal/specifying-drawing-and-dispatch-arguments-indirectly) | 复用固定版本的独立离线转换器，核对三维边缘网格和间接调度。它的推送常量与运行时插件所用转换器不同，Windows 基准显式适配两者。R391 修复实际 C 编码入口的失败传播。R395 把标准 Metal 调用加入原生探针。
[问题 55](https://github.com/luuumi-dev/nullarc/issues/55) 和 [PR 59](https://github.com/luuumi-dev/nullarc/pull/59) | 同为 H 255 和 1900 的 ThinkBook 报告内屏刷新异常。PR 关注外接显示器切换模式后的垂直同步。X5 尚未测得实际内屏呈现频率，没有移植外屏强制切换策略。

## 其他整机报告

- [无界 14X Pro H255](https://github.com/gg723/Wujie-14X-Pro-Hackintosh/blob/main/README.md) 的作者记录了依赖 nullarc 的加速，也将睡眠和合盖列为未验证。仍需匹配主板子系统、面板和启动时内存布局。
- [联想小新 Pro 14](https://github.com/YYY887/Lenovo-Xiaoxin-Pro14-AHP9-Hackintosh/blob/main/README.md) 与 [Lecoo N155A](https://github.com/iicto/Lecoo-N155A-2025-AMD-Hackintosh/blob/main/post_install/README_POSTINSTALL.md) 都讨论了系统侧驱动。这里没有复制机器身份、引导配置或系统安装策略。
- [另一条 Phoenix 驱动路线](https://github.com/OscarrWu/780m-hackintosh) 可用来交叉阅读初始化步骤。本仓库保持一套固定的内核和用户态接口，避免混用二进制。网络设备沿用[既有离线整合](../community/README.md)。

后续提交真机结果时请包含精确机型、主板子系统、系统构建号、配套文件摘要和脱敏后的首处失败。请勿上传序列号、账户、私有驱动包、固件、原始显存、完整命令流或内存地址。
