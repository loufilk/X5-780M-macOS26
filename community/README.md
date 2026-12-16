# R300.2 · X5HP4NAG 网络驱动候选与只读探针

本版基于 [R300.1](../docs/R300.1.md) 的 b12a2cb。仓库提供上游包获取、离线核验和采集工具。没有引导配置、第三方驱动二进制、系统安装镜像或本机 Darwin 运行结论。[存档清单](../docs/validation-R300.json)保留 R300 基线结果。

## 三种独立的输入组合

| 目录 | 来源与本机匹配条件 | 还需验证 |
|---|---|---|
| wifi-only | [AirportMtkWlan 2.4.6](https://github.com/Arxusion/AirportMtkWlan/releases/tag/v2.4.6) 的 Tahoe WiFi 变体，PCI 14c3:7922 | 优先单独验证驱动绑定、DHCP、断线重连、睡眠后恢复 |
| continuity | 同版本 Tahoe 完整 WLAN、AirportMtkBtPatcher 和 AirportMtkBtFw，USB 13d3:3585 | Lilu 依赖、Tahoe 蓝牙启动条件、配对、音频及双向 AirDrop 均未实测 |
| ethernet | [YT6801 1.0.13](https://github.com/MiniYv/yt6801-for-macOS/releases/tag/v1.0.13) 的 DriverKit 扩展，PCI 1f0a:6801 | 系统启动后的扩展授权、驱动绑定、协商与收发。不能据此推断安装环境可以联网 |

**只选一种 WLAN 变体。** 两种版本的 kext 文件名相同，内容不同。完整套件与旧 SimpleMtkBt 组件及 BlueToolFixup 有冲突，不能向旧配置直接追加。[上游依赖与兼容说明](https://github.com/Arxusion/AirportMtkWlan/blob/v2.4.6/README.md) 中的系统配置条件需单独审查。检查器不读写当前 EFI、NVRAM 或系统扩展配置，也不会检查在用的驱动是否与这些候选冲突。

## 获取单个方案

在仓库根目录使用 Python 3.11 或更高版本。只有 `fetch.py` 会联网，使用 [固定版本和 SHA-256](sources.json)。下面的命令需要 D 盘上的新目录。可将 wifi-only 改为 continuity 或 ethernet，同时选择另一新目录。取得 ZIP 后无需解压或运行安装器即可检查。

```powershell
python -B community/fetch.py wifi-only D:/X5-wifi-review
python -B devices26.py D:/X5-wifi-review/wifi-only --profile wifi-only
```

`devices26.py --profile` 会从原包重新计算设备匹配结果，与生成的 profile.json 逐字节核对。多余文件、混入旧驱动、缺少原包或更改清单会导致核对失败。未指定 --profile 时保留 [R9 旧资源检查](../docs/R9.md)，并拒绝已知与旧蓝牙组合冲突的 2.4.6 版本。此处检查的是传入目录，无法判断运行中的系统加载了哪些扩展。

## 离线复核

使用 Python 3.11 或更高版本。在单独的本地目录中备好 [sources.json](sources.json) 列出的四份原始 ZIP，保留文件名。示例中的 ARCHIVES 和 SCRATCH 指向两个已存在的独立工作目录，NEW_DIRECTORY 指向一个尚不存在的目录。请将工作目录放在普通数据盘。

```powershell
python -B community/test_network.py "$env:ARCHIVES" "$env:SCRATCH"
python -B community/network.py "$env:ARCHIVES" "$env:NEW_DIRECTORY"
$env:X5_NETWORK_ARCHIVES = $env:ARCHIVES
python -B test_host.py
```

`network.py` 也接受 `--profile wifi-only`、`--profile continuity` 或 `--profile ethernet`，此时仅需要相应原包。设置 X5_NETWORK_ARCHIVES 后，宿主测试会额外运行四包回归，其中的下载测试使用模拟响应。默认宿主测试不需要原包或网络。

工具核对大小、SHA-256、ZIP 完整性、Info.plist 设备声明、版本、模块次序和 x86_64 Mach-O 类型，将原包与 profile.json 分组保留。哈希只能确认文件符合清单，不能代替签名、授权与硬件验证。测试覆盖版本错配、损坏、同名替换、混装和目标目录冲突。不会执行安装器。

## 只读检查

按 [R300 构建步骤](../docs/REPRODUCE-R300.md) 重新编译 X5Devices。下列参数仅供以后在目标机的 Darwin 环境采集。

- `--links` 分别报告 MT7922 和 YT6801 的 PCI 匹配、驱动、接口及地址状态，同时区分新旧蓝牙固件服务和 USB 传输。firmware_loaded 为 null 表示没有获得布尔值。不会打印 IP、发起连接或测试互联网。退出 0 仅表示采集成功，仍需检查各字段。
- `--panel-clock` 参考 [nullarc #59](https://github.com/luuumi-dev/nullarc/pull/59) 的读回接口。在本机 2560×1600 面板参数下，核对驱动公布的 60 或 120 Hz 和约两秒的垂直消隐回调次数，允许一次计数误差。可选读回值缺失时 driver_readback 为 false。退出 12 至 14 表示采样无效，15 表示回调速率不符。不会写控制参数或切换刷新率。即使返回 0，也未测量面板实际扫描率或桌面帧率。

## 本版回归结果

- 用实际的 GitHub 下载验证了三种方案，四份原始 ZIP 均与预先保存的摘要一致。76 个错误输入均被拒绝，包含截断下载、错误跳转、混装与清单篡改。
- Windows 的默认宿主测试和附加原包的 ASan / UBSan 测试均通过。此次未检查内存泄漏。初期候选曾遇到一次 Windows ASan 地址预留失败，后续复跑未复现。
- 用 macOS 26 SDK 交叉链接 X5Devices，检查 12 个导入符号和 7 个新增或保留的识别字符串。沿用 R300.1 的 RADV 构建，重新组装运行目录后，21 个文件只有 X5Devices 发生变化。两个内核模块的构建报告与基线相同，26 项离线回归结果一致。没有运行真实 Darwin 或涉及系统安装。

## 与上游代码的关系

- R300 已使用固定的 [nullarc 源码](../docs/COMMUNITY-R300.md)。本版没有替换其 GPU 内核模块、RADV 或 Metal 插件。
- [无界 15XA 项目](https://github.com/QiRanChenk/MECHREVO-WUJIE15XA-8745HS-Hackintosh) 的旧发送队列修复针对其他基线。[2.4.6 的 MtkMwx.cpp](https://github.com/Arxusion/AirportMtkWlan/blob/v2.4.6/SimpleMtkWlan/hal_mwx/MtkMwx.cpp#L5660) 已有清理状态和锁处理。本次未叠加旧补丁，仍需实测并发与唤醒压力。
