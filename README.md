# WUJIE X5HP4NAG · Radeon 780M · macOS 26

Experimental driver port, portable tests and reviewable source patches for the Ryzen H 255 laptop. **No macOS boot, graphics acceleration, video output or sleep on this board has been confirmed.** Do not install on a daily machine. No EFI, firmware, SDK, system image, signing credentials or disk changes are included.

本项目针对无界 X5HP4NAG（1002:1900 BA、1D05:5008）。当前公开的是原生驱动研究代码，Windows 宿主测试和交叉链接都无法证明 macOS 能启动。请勿把其他机型的成功案例当作这台机器的验证结果。不要运行上游硬件初始化脚本。

## Run the portable tests

Python 3.10+ and clang++ with C++17 are required. Run from this directory. Tests use temporary files under build/ and do not open devices.

```sh
python -B test_host.py
```

## Sources and scope

* [nullarc](https://github.com/luuumi-dev/nullarc/tree/e1bbe9d0bd872786c25cec5cfe0c41432ed5e4c7) provides the AMD GPU and Metal baseline. Video patches use [53f79f2](https://github.com/luuumi-dev/nullarc/tree/53f79f20f0bc0d42f0dc695a0c7378ca2994d26e).
* [WUJIE15XA](https://github.com/QiRanChenk/MECHREVO-WUJIE15XA-8745HS-Hackintosh) provides related ACPI and device sources. The board differs. Each patch carries the exact normalized base file SHA-256. See [patch targets](patches.json). Some device patches need local X5 baseline sources.
* Local build depends on licensed SDKs, a separate runtime and board fixtures. Portable tests are the reproducible subset. Please report the exact tag, toolchain, first failing check and anonymized device IDs. Keep serial numbers, EDID dumps, network addresses and credentials out of issues.

## Licensing

See [upstream terms](LICENSE), [notices](THIRD_PARTY_NOTICES.md), [WUJIE terms](WUJIE-LICENSE) and [license texts](LICENSES). The phxaccel and nmplugin patches including display, present and Metal derivatives are subject to PolyForm Noncommercial 1.0.0. The upstream LICENSE describes upstream components only. No blanket relicensing of contributions or bundled SDKs is implied.

Required Notice: Copyright (c) 2026 NullMoth Systems (https://nullmothsystems.com)

## Stages · 分阶段记录

* [R3](docs/R3.md) Baseline · 离线开发基线
* [R4](docs/R4.md) 固件加载计划与休眠隔离
* [R5](docs/R5.md) Metal 设备接口与缓存
* [R6](docs/R6.md) 同池视频回放与系统编码接口
* [R7](docs/R7.md) 外接显示时序、高刷新率与链路规划
* [R8](docs/R8.md) 电池异常值、休眠决策和热状态诊断
* [R9](docs/R9.md) 无线、音频、触控板与 USB 设备检查
