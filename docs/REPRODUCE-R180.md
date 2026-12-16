# 复现 R180 图形构建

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
python -B darwin/qualify.py "$env:BASE" "$env:ALPHA" "$env:INCLUDE" "$env:DARWIN" "$env:HOST" "$env:PAIR"
```

最后一步执行 14 组检查。它读取本地设备能力，未要求向 Windows GPU 提交测试任务。完成时 physical_reference 为 null。软件回放要求读回区维持原始填充值。任何模拟的像素变化都会导致失败。

若在相符的 Windows 780M 上选择物理对照，以下命令会提交离屏任务。早期已弃用的地址传递试验曾导致设备丢失，现行着色器使用固定逻辑寻址和接口摘要检查。请勿在有未保存工作或已发生 GPU 故障的环境运行压力测试。

```powershell
python -B darwin/qualify.py "$env:BASE" "$env:ALPHA" "$env:INCLUDE" "$env:DARWIN" "$env:HOST" "$env:PAIR" --run-vulkan
python -B gpu26.py --run-vulkan
```

带实卡对照的第一条共 16 组检查。第二条使用独立的 GLSL 对照程序。每次都要检查退出码、最终 JSON 和诊断信息。Windows 参考测试使用已安装的硬件驱动。Darwin 产物不会在 Windows 中加载。

## 如何解释机器码记录

Windows 专用的 [isa.diff](../darwin/isa.diff) 在明确打开审核和着色器调试时读出 ACO 的可执行区以及 RADV 管线在 CPU 端的代码副本，排除尾标记和常量区。普通应用和 Darwin 驱动不包含这个审计流程。七条应用管线记录必须逐字节匹配十条 ACO 记录中的对应项，同时通过 [独立摘要清单](../darwin/isa.json) 和 LLVM 解码。着色器临时文件由测试进程管理，公开结果只保留摘要和统计。

LLVM 23.1.7 的显示编码对两个片元记录各有两条混合精度指令把 0x3b808081 显示为 0x00008081。检查器保留原字节并报告差异。对不同的操作码、源常量或额外差异会报错。此观察不能证明原始常量执行正确，也没有把重新编码结果送到 GPU。机器码没有在 macOS 上执行。

## 未来实机记录的离线审核

[native/results.py](../native/results.py) 仅读取已有记录，不启动任何探针。要求同一启动周期、相同驱动组合、串行运行、标准错误和标准输出分离，保留原始退出状态。每行标准输出是一个完整 JSON 对象。每个程序以独立进程运行。

| 顺序 | 程序 | 按顺序记录的模式名称 | 每个模式的标准输出 |
|---|---|---|---|
| 1–3 | X5Queue | native-submit、dual-queue、dual-soak | 一行，包含队列增量、完成序号和回读字数 |
| 4–5 | X5Render | native-render、native-compute | 一行，包含引擎、像素、计算结果和缓存读取 |
| 6–7 | X5Devices | native、precompiled | 四行，依次为计算、清屏、绘制及绑定和进度汇总 |

记录目录包含各模式名称加 .stdout 的文件，以及描述实测来源的 capture.json。顶层字段为 schema（整数 1）、target（X5HP4NAG）、system（macOS 26 x86_64）、hashes 和 exit。hashes 包含 driver、plugin、queue、render、probe、metallib 六个 SHA-256，由实际使用的文件独立计算。exit 按上述七个模式名称记录各自的进程退出码。不要用模拟数据代填。以下是纯离线验证命令。

```powershell
python -B native/results.py "$env:PAIR/pair.json" "$env:LOGS"
```

验收要求所有模式正常退出、同一启动代次、全局序号向前推进、每个进程的引擎计数正确、每个 Metal 缓冲恰好一次被接受且没有中途放弃。出现并发干扰时可能拒绝该轮记录。格式与内容一致也不能认证日志来源或证明 WindowServer 可用。
