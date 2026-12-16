# X5 验收工具

工具与驱动包分开构建。只在宿主运行了离线测试、Windows PnP 检查和三个公开网站的 HEAD 请求。五个 macOS 程序只做了交叉链接。以下命令在仓库根目录执行。

## Windows 离线复查

使用 Python 3.11+ 和带 ASan、UBSan 的 clang++。保持 Python 断言开启。Windows ASan 的本次设置不做泄漏检测。

~~~powershell
python -B field/regress.py
python -B field/board.py
python -B field/architecture.py D:/path/to/unpacked.app
~~~

有 SDK 时可使用下列额外参数。输出目录必须尚不存在。指定的运行包只检查目标架构，完整性仍应单独用 check26.py --pair 检查。

~~~powershell
$env:LD64='ld64.lld.exe'
python -B field/regress.py --sdk D:/path/to/MacOSX26.1.sdk --out D:/new/Field --runtime D:/path/to/Runtime
~~~

## 本机 Darwin 可用后再做

| 项目 | 采集与判据 |
|---|---|
| 蓝牙与隔空投送 | 保存 X5Devices --links 和 X5Peer 输出，用 [peer.py](../docs/R480.md) 比较。蓝牙配对、重启后回连、耳机通话与双向传输分别记录。 |
| 音频与摄像头 | X5Sound 看路由和当前权限，X5Devices --audio 看默认路由，X5Devices --camera 看摄像头枚举。[校准文件](../docs/R500.md) 不会自动播放或录音。 |
| 电池与睡眠 | X5Power --watch 生成 JSON 行，区分 sample 和 clock_sample。estimated_suspend_ms 为 -1 时不能推断休眠。自主保存睡眠前后状态，复查图形、触控板、网络、USB 和音频。 |
| 视频 | X5VideoCaps 只查声明。明确运行 X5Roundtrip --run-video 时会申请硬件编码与解码会话，使用合成图案，无外部输入。逐项查看 verified，失败阶段见 [R570](../docs/R570.md)。 |
| 应用 | architecture.py 仅作静态筛查。即便全部为 Intel 候选，也要另测启动、编辑、保存、导出和重开。 |
| Apple 服务 | services.py --public-head 仅访问三个公开网站，不发送凭据，不验证账户。与离线测试分离。 |

提交问题时只附必要的脱敏状态、系统版本、版本标签和复现步骤。不要附账户标识、应用私有文件或未经筛查的系统日志。
