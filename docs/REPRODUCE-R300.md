# 复现 R300 的图形与内核构建

## 输入与边界

只使用可信源码、本地工具和独立的新输出目录。此流程不需要安装 kext、修改系统启动项、启动虚拟机或写入固件。Windows 测试 DLL 只适用于本项目进程，请勿将其注册到系统。完整 Apple SDK、AMD 固件、上游预编译资源和开发机镜像均不随仓库分发。

| 变量 | 内容 |
|---|---|
| ARCHIVE | [Mesa 固定版本归档](https://codeload.github.com/chaotic-cx/mesa-mirror/tar.gz/f5cb8ee032adabef599ae892ec4e42d796b84da9)，SHA-256 由 [source.py](../darwin/source.py) 检查 |
| COBALT | [Cobalt64 的 mesa-patches](https://github.com/Almosst-DEV/Cobalt64/tree/d1f7bad8408a0a2c016b067c477422975a59de44/mesa-patches) |
| BASE | [nullarc 仓库](https://github.com/luuumi-dev/nullarc/tree/e1bbe9d0bd872786c25cec5cfe0c41432ed5e4c7) 的干净源码根目录 |
| PHOENIX | BASE 下的 mesa-patches-phoenix |
| ALPHA | [nullarc 的上游发行归档](https://github.com/luuumi-dev/nullarc/releases)，对应 nullarc-0.4.0-alpha.zip，成员与摘要由 [固定清单](../darwin/resources.json) 验证 |
| SDK | 本地 macOS 26.1 SDK |
| INCLUDE | 含 vulkan/vulkan.h 的头文件根目录 |
| TOOLS_BIN | Windows 版 Apple Metal Developer Tools 的 bin 目录，置于 PATH 首位 |
| DARWIN、HOST、PAIR | 分别为交叉构建、主机测试构建和完整组装的输出目录，运行前均不存在 |

Windows 环境使用 MSYS2 CLANG64、Python 3.11 或更高版本、LLVM 23（含 AMDGPU、llvm-mc、llvm-objdump、llvm-readobj、llvm-nm、ld64.lld）、Meson、Ninja、Git、tar、pkg-config、Mako、PyYAML、packaging、glslangValidator、Vulkan 开发库、SPIRV-Tools 和 vulkaninfo。重建时使用短路径，并将 TEMP、TMP、TMPDIR 和工具缓存定向到开发盘。图形验证会在仓库的 build 子目录和给定的输出目录中创建临时文件。

预编译取自 Apple Metal Developer Tools 6.2，编译器为 32023.850。独立转换使用 [metal2vulkan 固定提交](https://github.com/steelbrain/metal2vulkan/tree/44bce65f9cdfee14d434065ddfd622a77eeaf33d)。可以在该项目根目录运行 `cargo build -p metal2vulkan --features cli` 并把生成的 CLI 加入 PATH。翻译依赖本机 Vulkan 能力信息。本次设备 0 为 1002:1900。版本或能力不同引起的摘要差异需要检查原因，请先不要更新锁文件。

## 顺序

以下 PowerShell 片段假设已定义表内环境变量。命令均在发布源码根目录运行。逐项检查退出状态，遇到失败就停止依赖该结果的后续步骤。

```powershell
$env:PATH = "$env:TOOLS_BIN;$env:PATH"
$env:X5_VULKAN_INCLUDE = $env:INCLUDE
$env:PYTHONDONTWRITEBYTECODE = '1'
$env:ASAN_OPTIONS = 'detect_leaks=0'
$env:UBSAN_OPTIONS = 'halt_on_error=1'
$env:X5_SANITIZE = '1'
python -B test_host.py
python -B darwin/metal_tools.py --bin "$env:TOOLS_BIN"
python -B darwin/build.py "$env:ARCHIVE" "$env:COBALT" "$env:PHOENIX" "$env:SDK" "$env:DARWIN" -j 8
python -B darwin/windows.py "$env:ARCHIVE" "$env:COBALT" "$env:PHOENIX" "$env:HOST" -j 8
python -B darwin/assemble.py "$env:DARWIN" "$env:BASE" "$env:SDK" "$env:INCLUDE" "$env:PAIR" --archive "$env:ALPHA" --metal --translated
python -B check26.py --pair "$env:PAIR"
python -B darwin/qualify.py "$env:BASE" "$env:ALPHA" "$env:INCLUDE" "$env:DARWIN" "$env:HOST" "$env:PAIR"
```

[R300.1 目录检查](R300.1.md)需要使用 R300.1 或之后的检查脚本。在原始 R300 标签上请跳过含 --pair 的一行。

最后一步有 26 组检查。它需要本机 Vulkan 的能力信息。普通回放检查目标区保留原始填充值，不能把软件计算的结果当作 GPU 写回。显式的 CPU 传输模型在独立进程中验证复制与填充的地址、长度和同步记录，结果中 hardware 为 false。单独运行该模型可用以下命令。

```powershell
python -B darwin/bridge.py "$env:HOST" "$env:INCLUDE" "$env:BASE" "$env:ALPHA" --model
```

## Windows 硬件对照

仅在匹配的 780M、可用的 AMD Vulkan 驱动和可以承受设备故障的独立测试环境中选择此项。早期弃用的地址传递试验曾引起设备丢失。先保存工作，出现异常时停止。以下命令共 28 组检查，增加两组离屏 GPU 任务。

```powershell
python -B darwin/qualify.py "$env:BASE" "$env:ALPHA" "$env:INCLUDE" "$env:DARWIN" "$env:HOST" "$env:PAIR" --run-vulkan
```

检查输出中的 physical_reference、mock 和 macos_executed。硬件对照比对 Windows 驱动上的直接 Vulkan 路径和提取自插件的 C 编码路径。两者都没有在 Windows 中加载 Darwin 产物或调用 Apple Metal 框架。记录中有两种队列、三维 mip、BC7、深度和模板复制。另一次独立的双队列负载检验了 2,113,536 个字。

## 驱动源码及内核目标文件

辅助构建使用下面的附加输入。输入树需保持干净，输出目录必须尚不存在，父目录需已存在，并放在仓库、输入源和 SDK 之外。单独运行这部分时无需接入 GPU。涉及翻译或完整图形构建时仍需前述工具与资源。

| 变量 | 含义 |
|---|---|
| VIDEO | [nullarc 视频基线](https://github.com/luuumi-dev/nullarc/tree/53f79f20f0bc0d42f0dc695a0c7378ca2994d26e) |
| OVERLAY | 审查补丁结果的独立目录 |
| KERNEL_SDK | [MacKernelSDK 固定提交](https://github.com/acidanthera/MacKernelSDK/tree/3f750085caa17ec3a7880f11c11bf4f48cd6a164)，包含 Headers 和 Library/x86_64/libkmod.a |
| OBJECTS、LINKED | 两个独立的内核构建输出目录 |
| KEXT_LD | 可选。可信 cctools ld64 可执行文件，支持 -kext、传统外部与本地重定位。常规用户态 ld64.lld 不能代替它 |
| KC | 可选。合法取得的本机恢复系统 25G83 文件目录，包含 BootKernelExtensions.kc、BaseSystemKernelExtensions.kc 和 SystemVersion.plist |

```powershell
python -B apply26.py "$env:BASE" "$env:VIDEO" --output "$env:OVERLAY"
python -B native/kernel.py "$env:BASE" "$env:KERNEL_SDK" "$env:OBJECTS"
python -B native/test_kernel.py "$env:BASE" "$env:OBJECTS"
```

R300 生成 79 份覆盖文件，22 个补丁均按固定基线和行号应用。内核脚本使用独立暂存树，只处理 PhxBringup 和 PhxAccel 所需的输入，核对板型与摘要，生成 5 个 Mach-O 目标文件。仅目标文件模式应拒绝 13 个损坏样本。

```powershell
python -B native/kernel.py "$env:BASE" "$env:KERNEL_SDK" "$env:LINKED" --linker "$env:KEXT_LD" --collections "$env:KC"
python -B native/test_kernel.py "$env:BASE" "$env:LINKED"
```

没有本地恢复文件时可以省略 --collections 及其参数，此时不做恢复符号比对。完整模式输出两个未签名的 MH_KEXT_BUNDLE 文件、独立 plist、目标文件和 kernel-report.json，R300 的测试拒绝了 131 个非法输入，包含虚拟段重叠、文件与节错位、构造器丢失重定位等情况。检查导入名、依赖、文件集配对和重定位只验证静态结构。1,388 个 GPU 模块导入匹配不保证内核会接受或加载它们。公开构建不含本地额外两个辅助模块的打包流程。若有工具链差异，请保留首处失败，核对输入和版本后再复现。

## 分项核对与差异

```powershell
python -B native/test.py
python -B reproduce_metal.py "$env:BASE" "$env:SDK" "$env:INCLUDE"
python -B reproduce_probes.py "$env:SDK"
python -B darwin/test_pair.py "$env:PAIR" "$env:DARWIN" "$env:BASE"
python -B native/test_collect.py "$env:PAIR"
```

- 本轮使用 Apple Metal Developer Tools 6.2。独立重编时 AIR 中间文件的摘要可能变化。比较最终 metallib、转换后的顶点、片元和计算 SPIR-V 以及受控输入，保留每次 AIR 摘要。gfx1103 查询为 unknown。
- 构建要求编译器警告视为错误。Meson 交叉配置阶段报告无法自动识别 -mtls-dialect。本轮对 Mach-O 的线程局部存储段与 libSystem 的 __tlv_bootstrap 做了额外静态检查。Windows Vulkan 枚举也曾报告层清单的注册表查询提示。仅凭这些静态结果不能判断 Darwin 运行时表现。
- 主机 Sanitizer 运行关闭了泄漏检测。通过结果不能排除长时间使用后的泄漏。Windows 专用 ACO 记录的限制和反汇编注意事项见 [R180 的机器码说明](REPRODUCE-R180.md)。
- 对已取得的真实设备日志，按 [R300 记录约定](DARWIN-R300.md) 离线审查。仓库里的测试样本只用于检验解析器。
