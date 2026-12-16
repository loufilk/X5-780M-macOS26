# R300 社区与上游核对

检索范围包括项目仓库、上游议题与补丁、Linux AMDGPU、Apple 开源 IOKit 和部分国内实测讨论。截至本轮检索，未找到独立公开记录同时给出 X5HP4NAG、1002:1900 BA、1D05:5008 和可复查的 Darwin 提交回读。检索可能遗漏未公开或未被收录的项目。

## 从相近硬件提取可复查的结论

| 资料 | 用在本项目的部分 | 保留的限制 |
|---|---|---|
| [nullarc 固定源码](https://github.com/luuumi-dev/nullarc/tree/e1bbe9d0bd872786c25cec5cfe0c41432ed5e4c7) 与 [安装说明](https://github.com/luuumi-dev/nullarc/blob/main/docs/INSTALL.md) | 使用现有 Phoenix、RADV 和 NVMTL 代码，固定补丁输入。 | 上游测试配置与本机不同。发行包仍为实验版本。 |
| [固件地址故障 #40](https://github.com/luuumi-dev/nullarc/issues/40) 与 [上游修订](https://github.com/luuumi-dev/nullarc/commit/2d6597fe58bab7e6f39926acc4af1890bbc040d3) | 校验当前显存的物理起点、MC 地址和窗口，拒绝硬编码的他机地址。 | [虚拟化页表补丁 #58](https://github.com/luuumi-dev/nullarc/pull/58) 针对直通场景。裸机地址选择仍需独立验证。 |
| [SETUP_TMR 拒绝 #47](https://github.com/luuumi-dev/nullarc/issues/47) | 将 0xffff0006 用作有完成信号的负例。另测信号丢失。 | 报告是 1002:15bf，未给该状态码猜测含义或自动重试。 |
| [CP 忙碌问题 #14](https://github.com/luuumi-dev/nullarc/pull/14) 与[其他机型反馈](https://github.com/luuumi-dev/nullarc/pull/14#issuecomment-6843544624) | 对照 GFX11 的门铃范围、上下文和 MES 设置，分别读回。新增空闲与待处理状态采样。 | 不复制 EC、风扇、功率策略。16 次样本不能换算功耗。 |
| [缓冲区释放次序 #52](https://github.com/luuumi-dev/nullarc/pull/52) 与 [WUJIE 14X 崩溃 #57](https://github.com/luuumi-dev/nullarc/issues/57) | 验证句柄生命周期、命令开始失败、拒绝计数和完成回调。减少失败路径对日志器的依赖。 | 同品牌不等于同一硬件。尚未复现该系统崩溃。 |
| [ThinkBook 120 Hz #55](https://github.com/luuumi-dev/nullarc/issues/55) 与 [VBL 变更 #59](https://github.com/luuumi-dev/nullarc/pull/59) | 将面板时序、硬件扫描、回调周期和实际出帧分开验收。 | 同型号处理器与 GPU 的 Lenovo 主板、显示链路、面板不同。不能沿用它的时序。 |
| [OscarrWu 780M 研究](https://github.com/OscarrWu/780m-hackintosh/tree/965d83f7ee66f4d5f76688b1624e067d37e0a15a) 与 [PSP 消息测试](https://github.com/OscarrWu/780m-hackintosh/blob/965d83f7ee66f4d5f76688b1624e067d37e0a15a/src/navi48-bringup/src/rdna3/tests/test_psp_msg.cpp) | 独立比对 TOC、内存区和调度器消息结构。 | 以本机固定版本及实际响应作为最终依据。 |

[联想小新 Pro 14](https://github.com/YYY887/Lenovo-Xiaoxin-Pro14-AHP9-Hackintosh) 和[机械革命无界 S 迷你主机](https://github.com/sfyyy/mechrevo-f7bsc-hackintosh) 有作者自己的加速记录。[GEM12](https://github.com/pcdgck/gem12-tahoe-hackintosh) 提到了开启合成后部分应用退出的问题。[国内讨论](https://linux.do/t/topic/3178136) 还有其他用户反馈。这些记录提示需要单独测 Safari、应用冷启动、持续合成和唤醒。它们没有替代本机的测试，也未用于变更系统保护。

## 对照的接口定义

- [Linux PSP 回复布局](https://github.com/torvalds/linux/blob/master/drivers/gpu/drm/amd/amdgpu/psp_gfx_if.h) 和 [TOC 命令处理](https://github.com/torvalds/linux/blob/master/drivers/gpu/drm/amd/amdgpu/amdgpu_psp.c) 用于核对回复中偏移 16 字节的 TMR 长度。本实验只接受固定的 64 MiB 计划。
- [GFX11](https://github.com/torvalds/linux/blob/master/drivers/gpu/drm/amd/amdgpu/gfx_v11_0.c)、[MES v11](https://github.com/torvalds/linux/blob/master/drivers/gpu/drm/amd/amdgpu/mes_v11_0.c) 和 [GC 寄存器掩码](https://github.com/torvalds/linux/blob/master/drivers/gpu/drm/amd/include/asic_reg/gc/gc_11_0_0_sh_mask.h) 用于核对队列布局、调度计时与忙碌位。未引入 Linux 固件或内核代码副本。
- [IOKitUser 的调用路径](https://github.com/apple-oss-distributions/IOKitUser/blob/main/IOKitLib.c#L1841) 和 [XNU 的设备类型](https://github.com/apple-oss-distributions/xnu/blob/main/osfmk/device/device_types.h) 说明了 4096 字节内联边界。回放验证了 4097 字节走描述符后被本驱动拒绝。主机没有执行 Mach 消息传输。
- [MacKernelSDK 的 Tahoe 布局修订](https://github.com/acidanthera/MacKernelSDK/commit/3f750085caa17ec3a7880f11c11bf4f48cd6a164) 和 [IOPCIDevice](https://github.com/apple-oss-distributions/IOPCIFamily/blob/main/IOPCIDevice.cpp) 用于核对类型和 PCI 操作后的读回。内核导入匹配不验证对象内存布局。
- [Metal 拷贝参数](https://developer.apple.com/documentation/metal/mtlblitcommandencoder)、[Vulkan 传输规则](https://docs.vulkan.org/spec/latest/chapters/copies.html) 和 [metal2vulkan 的参数布局](https://github.com/steelbrain/metal2vulkan/blob/44bce65f9cdfee14d434065ddfd622a77eeaf33d/crates/metal2vulkan/src/lower/dispatch.rs) 分别约束三维与数组复制、压缩块行距、深度/模板选项和计算参数转换。
