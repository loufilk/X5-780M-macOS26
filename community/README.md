# X5HP4NAG 社区网络候选与只读探针

本分支基于 [R300.1](../docs/R300.1.md) 的 b12a2cb。范围是源代码、离线包检查和采集工具。没有引导配置、第三方驱动二进制、系统安装镜像或本机 Darwin 运行结论。根目录 validation.json 保留基线结果。

## 三种独立的输入组合

| 目录 | 来源与本机匹配条件 | 还需验证 |
|---|---|---|
| wifi-only | [AirportMtkWlan 2.4.6](https://github.com/Arxusion/AirportMtkWlan/releases/tag/v2.4.6) 的 Tahoe WiFi 变体，PCI 14c3:7922 | 优先单独验证驱动绑定、DHCP、断线重连、睡眠后恢复 |
| continuity | 同版本 Tahoe 完整 WLAN、AirportMtkBtPatcher 和 AirportMtkBtFw，USB 13d3:3585 | Lilu 依赖、Tahoe 蓝牙启动条件、配对、音频及双向 AirDrop 均未实测 |
| ethernet | [YT6801 1.0.13](https://github.com/MiniYv/yt6801-for-macOS/releases/tag/v1.0.13) 的 DriverKit 扩展，PCI 1f0a:6801 | 系统启动后的扩展授权、驱动绑定、协商与收发。不能据此推断安装环境可以联网 |

**只选一种 WLAN 变体。** 两种版本的 kext 文件名相同，内容不同。完整套件与旧 SimpleMtkBt 组件及 BlueToolFixup 有冲突，不能向旧配置直接追加。[上游依赖与兼容说明](https://github.com/Arxusion/AirportMtkWlan/blob/v2.4.6/README.md) 中的系统配置条件需单独审查。检查器不读写当前 EFI、NVRAM 或系统扩展配置，也不会检查在用的驱动是否与这些候选冲突。

## 离线复核

使用 Python 3.11 或更高版本。在单独的本地目录中备好 [sources.json](sources.json) 列出的四份原始 ZIP，保留文件名。示例中的 ARCHIVES 和 SCRATCH 指向两个已存在的独立工作目录，NEW_DIRECTORY 指向一个尚不存在的目录。请将工作目录放在普通数据盘。

```powershell
python -B community/test_network.py "$env:ARCHIVES" "$env:SCRATCH"
python -B community/network.py "$env:ARCHIVES" "$env:NEW_DIRECTORY"
```

工具核对大小、SHA-256、ZIP 完整性、Info.plist 设备声明、版本、模块次序和 x86_64 Mach-O 类型，将原包与 profile.json 分组保留。哈希只能确认文件符合清单，不能代替签名、授权与硬件验证。测试覆盖版本错配、损坏、同名替换、混装和目标目录冲突。不会执行安装器。

## 只读检查

按 [R300 构建步骤](../docs/REPRODUCE-R300.md) 重新编译 X5Devices。下列参数仅供以后在目标机的 Darwin 环境采集。

- `--links` 分别报告 MT7922 和 YT6801 的 PCI 匹配、驱动、接口及地址状态，同时区分新旧蓝牙固件服务和 USB 传输。firmware_loaded 为 null 表示没有获得布尔值。不会打印 IP、发起连接或测试互联网。退出 0 仅表示采集成功，仍需检查各字段。
- `--panel-clock` 参考 [nullarc #59](https://github.com/luuumi-dev/nullarc/pull/59) 的读回接口。在本机 2560×1600 面板参数下，核对驱动公布的 60 或 120 Hz 和约两秒的垂直消隐回调次数，允许一次计数误差。可选读回值缺失时 driver_readback 为 false。退出 12 至 14 表示采样无效，15 表示回调速率不符。不会写控制参数或切换刷新率。即使返回 0，也未测量面板实际扫描率或桌面帧率。

## 与上游代码的关系

- R300 已使用固定的 [nullarc 源码](../docs/COMMUNITY-R300.md)。本分支没有替换其 GPU 内核模块、RADV 或 Metal 插件。
- [无界 15XA 项目](https://github.com/QiRanChenk/MECHREVO-WUJIE15XA-8745HS-Hackintosh) 的旧发送队列修复针对其他基线。[2.4.6 的 MtkMwx.cpp](https://github.com/Arxusion/AirportMtkWlan/blob/v2.4.6/SimpleMtkWlan/hal_mwx/MtkMwx.cpp#L5660) 已有清理状态和锁处理。本次未叠加旧补丁，仍需实测并发与唤醒压力。
