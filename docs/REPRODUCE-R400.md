# R400 复现与审核

[基础依赖和固定源码](REPRODUCE-R300.md)仍适用。使用 R400 标签中的构建和检查脚本，并给每次构建分配新输出目录。旧运行目录由相应旧标签审核。完整的 27 步记录需要 R400 工具。当前公开版为源码，需自行准备合法可用的 SDK、上游归档和工具链。

## 三层测试

**第一层只做主机检查。** 在源码根目录打开 PowerShell。让临时目录、模块缓存和工作目录位于开发盘。以下命令不启动虚拟机或安装驱动。

```powershell
$env:PYTHONDONTWRITEBYTECODE = '1'
$env:X5_SANITIZE = '1'
$env:ASAN_OPTIONS = 'detect_leaks=0:halt_on_error=1'
$env:UBSAN_OPTIONS = 'halt_on_error=1'
python -B test_host.py
python -B native/test.py
python -B asan_replay.py --runs 10
python -B apply26.py "$env:BASE" "$env:VIDEO" --output "$env:OVERLAY"
python -B native/pci_replay.py "$env:BASE"
python -B native/metal_queue.py "$env:BASE" "$env:INCLUDE"
```

**第二层构建、编译或回放。** 使用前述基础说明中的变量。KEXT_LD 及 KC 为可选的本地链接器与恢复系统文件集。Apple Metal Developer Tools 6.2 的 bin 和固定版本的 metal2vulkan 必须位于 PATH。转换器读取本机的 Vulkan 能力信息。下列命令不把 RADV 模拟数据发给物理 GPU。

```powershell
python -B darwin/metal_tools.py --bin "$env:TOOLS_BIN"
python -B darwin/shaderpack.py
python -B reproduce_metal.py "$env:BASE" "$env:SDK" "$env:INCLUDE"
python -B reproduce_probes.py "$env:SDK"
python -B native/kernel.py "$env:BASE" "$env:KERNEL_SDK" "$env:LINKED" --linker "$env:KEXT_LD" --collections "$env:KC"
python -B native/test_kernel.py "$env:BASE" "$env:LINKED"
python -B darwin/build.py "$env:ARCHIVE" "$env:COBALT" "$env:PHOENIX" "$env:SDK" "$env:DARWIN" -j 8
python -B darwin/windows.py "$env:ARCHIVE" "$env:COBALT" "$env:PHOENIX" "$env:HOST" -j 8
python -B darwin/assemble.py "$env:DARWIN" "$env:BASE" "$env:SDK" "$env:INCLUDE" "$env:PAIR" --archive "$env:ALPHA" --metal --translated
python -B check26.py --pair "$env:PAIR"
python -B darwin/qualify.py "$env:BASE" "$env:ALPHA" "$env:INCLUDE" "$env:DARWIN" "$env:HOST" "$env:PAIR"
```

INCLUDE 指向 Vulkan 头文件目录。若只构建内核对象，按[基础说明](REPRODUCE-R300.md)省略最后两个选项。普通主机检查无需恢复文件集。R399 后固定源码由标准输入编译，避免把随机路径写入 AIR。三项 AIR、五个 SPIR-V 和生成表均有独立摘要。请先查明工具链和输入变化，再评估新摘要。

**第三层是显式的 Windows 780M 物理对照。** 要求目标为 1002:1900 并装有受支持的 AMD Vulkan 驱动。使用离屏缓冲区。输出报告中的 physical_reference 与 mock 分开，macos_executed 仍为 false。以下脚本把标准输出按 UTF-8 保存到新文件，避免旧 PowerShell 重定向产生 UTF-16。

```powershell
$report = Join-Path (Get-Location) 'R400-qualification.json'
if (Test-Path -LiteralPath $report) { throw 'Choose a fresh report name' }
$out = python -B darwin/qualify.py "$env:BASE" "$env:ALPHA" "$env:INCLUDE" "$env:DARWIN" "$env:HOST" "$env:PAIR" --run-vulkan
if ($LASTEXITCODE -ne 0) { throw 'Qualification failed' }
[System.IO.File]::WriteAllLines($report, [string[]]$out, [System.Text.UTF8Encoding]::new($false))
python -B darwin/queue_totals.py $report
```

只想单独复查路径时可分别运行以下命令。前两项只做主机回放，后两项向 Windows 的物理 GPU 提交离屏工作。

```powershell
python -B darwin/bridge.py "$env:HOST" "$env:INCLUDE" "$env:BASE" "$env:ALPHA" --edges
python -B darwin/bridge.py "$env:HOST" "$env:INCLUDE" "$env:BASE" "$env:ALPHA" --relay
python -B darwin/edge_run.py --run-vulkan "$env:INCLUDE" --plugin-base "$env:BASE"
python -B darwin/relay_run.py --run-vulkan "$env:INCLUDE" --plugin-base "$env:BASE"
```

## 解释结果

- 综合回放只加总三套独立用例。基础 330 次、边缘网格 12 次、双向接力 24 次。CPU 数据模型、重复构建、Windows GPU 和生成的 Darwin 会话不计入。审核器额外拒绝 245 种缺项、重复和错误数值。
- 执行本地真实设备日志的离线审核时，请按 [27 步记录格式](SESSION-V7.md)准备数据。通过审核只说明记录内部一致。
- 本地额外的四模块交叉链接、ACPICA 解释器和视频联合回归依赖独立工程及固定测试数据。公开源码的两模块链接、Metal 与 RADV 路径可独立复查。实际驱动加载、屏幕合成、续航和稳定性没有由本流程测量。
