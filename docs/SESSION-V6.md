# 24 步 Darwin 观测记录

沿用 [R300 指南](DARWIN-R300.md) 的环境、故障留存、前 19 步、目录和离线审核方式。以下约定只供已有恢复方案的独立真机实验。自动检查程序只读输入，不会运行设备命令。

步骤 | 记录键 | 观测程序 | 预期
--- | --- | --- | ---
20 | edges-graphics | X5Render --edges-graphics | 6 个网格，图形队列，24 次调度
21 | edges-compute | X5Render --edges-compute | 6 个网格，专用计算队列，24 次调度
22 | metal-edges | X5Devices --metal-edges | 6 个 Metal 命令缓冲区，无拒绝
23 | idle | X5Boot | 16 个只读采样
24 | final | X5Preflight | 同一启动代次与队列状态

把以上顺序接在 metal-volume 后面，取代原记录的最后两步。新增两条 X5Render 输出各 1 行 JSON，X5Devices 输出 2 行。不要把标准错误、模拟日志或 Windows 结果混入。采集与离线核对入口见 [collect.py](../native/collect.py) 和 [session.py](../native/session.py)。版本由顺序确定，旧版 3 到 5 仍单独解析。

每个网格先逐位置和保护区核对，再计算包含两端保护区的 92,672 字节摘要。六个摘要按固定形状顺序进入 grid_sha256。Metal 一轮共 556,032 字节。Vulkan 的额外填充也逐字节检查，一轮共 3,326,976 字节。三个路径各核对 9,641 个有效位置。参考可由 python -B native/edge_oracle.py 独立生成。

24 步至少覆盖 692 次提交。每个程序使用新客户端，起始计数允许为零。全局票号可被其他进程推进，不要求相邻两个程序的票号相差一。必须保留完整配套目录，校验通过仅表明记录一致。它无法代替独立的现场观测、屏幕合成测试、重启和休眠实测。
