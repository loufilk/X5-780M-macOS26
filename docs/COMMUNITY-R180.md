# R101–R180 · 780M 图形栈的参考实现和未决问题

本机目标为 X5HP4NAG，PCI 1002:1900、修订 BA、子系统 1D05:5008。相同显卡名称不能替代板级证据。以下报告用于选测试用例，报告中的启动结果只属于原报告机器。

## 启动与内存

| 参考 | 采用的办法与保留的问题 |
|---|---|
| [nullarc #40](https://github.com/luuumi-dev/nullarc/issues/40) 和 [#47](https://github.com/luuumi-dev/nullarc/issues/47) | 两份报告分别涉及直通环境的错误 TMR 地址和另一块 15bf 笔记本的 PSP 拒绝。用板号、实时地址寄存器、窗口长度、固件摘要和分步响应检查代替参考机的固定物理地址。没有从报告推导本机 TMR 已获 PSP 接受。 |
| [AMD GFXHUB v3](https://github.com/torvalds/linux/blob/master/drivers/gpu/drm/amd/amdgpu/gfxhub_v3_0.c) 和 [MES v11](https://github.com/torvalds/linux/blob/master/drivers/gpu/drm/amd/amdgpu/mes_v11_0.c) | 区分 MC 范围和物理页号，核对调度命令与状态查询的完整 64 位响应。当前设计为两个默认页保留了相对偏移 0x2440000、0x2441000。实机仍需证明映射属性、页归属、缓存一致性和故障处理正确。 |
| [nullarc PR #58](https://github.com/luuumi-dev/nullarc/pull/58) | 直通环境出现用户页表遍历错误。保留按设备读取布局的思路，未把针对 hypervisor 的页表放置方式套用到本机。主机回放检查 VMID 绑定、四级页表与失效顺序，无法证明设备侧地址翻译。 |
| [AMD GFX v11](https://github.com/torvalds/linux/blob/master/drivers/gpu/drm/amd/amdgpu/gfx_v11_0.c) 和 [PR #32](https://github.com/luuumi-dev/nullarc/pull/32) | 已有的计算队列获取缓存包符合下游实测序列。保留每批的空间预算并逐字检查计算、图形、回绕、地址扩展和完成包。每次提交回读仍是实机必要条件。 |

## RADV、着色器与 Metal

| 参考 | 项目决策 |
|---|---|
| [固定 Mesa 源码](https://github.com/chaotic-cx/mesa-mirror/tree/f5cb8ee032adabef599ae892ec4e42d796b84da9)、[Cobalt64](https://github.com/Almosst-DEV/Cobalt64/tree/d1f7bad8408a0a2c016b067c477422975a59de44/mesa-patches)、[nullarc](https://github.com/luuumi-dev/nullarc/tree/e1bbe9d0bd872786c25cec5cfe0c41432ed5e4c7) | 沿用 NIR、ACO、RADV 和 IOKit 接口补丁。新增的指令审计只进入 Windows 测试版，Darwin 构建不包含抓取代码。[PR #52](https://github.com/luuumi-dev/nullarc/pull/52) 提醒检查 BO 释放与句柄复用的顺序。 |
| [Vulkan 同步章节](https://docs.vulkan.org/spec/latest/chapters/synchronization.html) 和 [命令缓冲生命周期](https://docs.vulkan.org/spec/latest/chapters/cmdbuffers.html) | 区分排队成功、信号发布、围栏完成和资源可回收。测双向同步、队列串行化、超时、设备丢失和分配失败。失去完成凭据后停止使用该后端，部分未确认资源可能保留到进程退出。 |
| [无界 14X 的 SIGSEGV 报告](https://github.com/luuumi-dev/nullarc/issues/57) | 审查命令缓冲入口、资源集重复创建和拒绝日志。限制重复日志，删除多余分配，实测插件 C 代码的命令池生命周期。没有复现原报告的 macOS 崩溃，不能据此宣称已修复该机型。 |
| [AMD GPU 规格](https://rocm.docs.amd.com/en/latest/reference/gpu-specs.html)、[LLVM AMDGPU](https://llvm.org/docs/AMDGPUUsage.html)、[Apple Metal 工具](https://developer.apple.com/metal/tools/) | Radeon 780M 目标为 gfx1103。Windows 版 Metal Developer Tools 6.2 可生成本项目的 Metal 库。所装版本的 AMD 原生翻译器对该目标返回 unknown。仍需 RADV 编译路线，不把 gfx1030 或 gfx1032 二进制当作兼容替代。 |
| [metal2vulkan 固定版本](https://github.com/steelbrain/metal2vulkan/tree/44bce65f9cdfee14d434065ddfd622a77eeaf33d) 和 [PR #50](https://github.com/luuumi-dev/nullarc/pull/50) | Windows 提取相同源码并走独立转换，比较 Wave32、Wave64 和默认模式。着色器报告的逻辑 SIMD 宽度与物理波前选择分开记录。对照实验没有运行 macOS 插件内置的翻译库。 |

## 影响日用的独立问题

[内屏白屏报告](https://github.com/luuumi-dev/nullarc/issues/55) 与 [PR #59](https://github.com/luuumi-dev/nullarc/pull/59) 涉及面板时序和刷新切换。[PR #14](https://github.com/luuumi-dev/nullarc/pull/14) 涉及空闲功耗，[PR #49](https://github.com/luuumi-dev/nullarc/pull/49) 涉及另一台设备的唤醒流程。显示、休眠、功耗与 [视频解码](https://github.com/luuumi-dev/nullarc/pull/51) 仍需分别验证。未更改固件、EFI 或分区，未启用任何自启动服务。

[验证记录](R180.md) · [构建和复现](REPRODUCE-R180.md)
