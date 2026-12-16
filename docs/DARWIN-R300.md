# 真实 Darwin 记录与离线审核

**R300 没有来自 X5HP4NAG 的真实 Darwin 成功记录。** 这里定义已有日志的审核方法，不含引导、驱动安装或一键执行流程。仅在同一台目标机、同一启动周期和电源代次、同一套受信任的程序和驱动下取得的独立记录才有比较意义。主机模拟、Windows Vulkan 和其他 780M 机型的结果请分开保存。

## 记录顺序

[审核实现](../native/session.py) 中的 CURRENT 定义版本 5。每个程序作为独立进程串行运行。以下为采集约定，名称为日志键。启动固件、调度、队列与图形测试可能实际写设备。缺少独立恢复条件或任一前置观测不成立时，停止并保留原始记录。不要自动重试或补写缺失结果。

| 序号 | 名称 | 提供程序 | 成功记录中需要核对的内容 |
|---|---|---|---|
| 1 | files | X5Boot | 离线文件检查，9 个文件，18 段，未调用设备 |
| 2 | cold | X5Preflight | 只读注册表，唯一匹配的板型、服务与 PCI 父项，阶段 1 |
| 3 | probe | X5Boot | 探测阶段，未写入固件 |
| 4 | firmware | X5Boot | 439 次调用，408 次上传，1,620,896 字节，17 次加载 |
| 5 | firmware-ready | X5Preflight | 同一服务与地址窗口，阶段 2 |
| 6 | scheduler | X5Mes | 4 个包，264 次表读取，367 次上传，共 77,469 个上传字。queues 为位掩码 3 |
| 7 | queues | X5Preflight | 阶段 3，CU 为 12，核对 RB 掩码 |
| 8 | fixed-x5 | X5Ring | 8 次直接提交，验证 32,768 个字并等待完成 |
| 9 | repeat-x5 | X5Ring | 260 次直接提交，核对 1,064,960 个字 |
| 10 | stable | X5Preflight | 相同设备、代次、窗口、就绪状态 |
| 11 | native-submit | X5Queue | 图形队列复制和填充 |
| 12 | dual-queue | X5Queue | 图形与计算队列分别前进 |
| 13 | dual-soak | X5Queue | 双队列各 129 次，逐字核对 |
| 14 | native-render | X5Render | 同队列渲染、计算、保护区和往返 |
| 15 | native-compute | X5Render | 单独计算队列与图形队列，核对提交差值 |
| 16 | native | X5Devices | Metal 源码路径的计算、清屏、绘制和插件回读 |
| 17 | precompiled | X5Devices | 预编译库路径的同组核对 |
| 18 | native-volume | X5Queue | 三维 mip、BC7、深度与模板，4,437 个有效字节和 61,099 个保留字节 |
| 19 | metal-volume | X5Devices | 对应 Metal 复制路径，4 个缓冲区，拒绝数为零 |
| 20 | idle | X5Boot | 16 个只读观测，记录忙碌、未完成、空闲及最长连续空闲次数 |
| 21 | final | X5Preflight | 最后一次注册表核对，代次、设备和地址窗口不变 |

idle 在场的含义是记录可核对，不能据此声称已进入低功耗状态。阶段 3 也不证明屏幕输出、系统合成或唤醒正常。若固件步骤失败，单独保存标准错误中的 firmware-stop。只有 status_known 为真才解释 psp_status。保留首个失败、退出码和上下文，另见 [R297](R297.md)。

## 目录和数据契约

1. PAIR 指向按[复现说明](REPRODUCE-R300.md)组装的完整目录。除 pair.json 外，还要有 11 个直接核对的组件和 10 个配套依赖。[collect.py](../native/collect.py) 检查文件身份、读取前后元数据和摘要。公开源码包和删减过的开发包都不能直接作为 PAIR。
2. LOGS 是独立目录。run.json 只含三个顶层字段，target 为 `X5HP4NAG`，system 为 `macOS 26 x86_64`，events 为按表排序的对象数组。每个事件只含字符串 mode 和整数 exit。记录实际退出码，成功审核要求全部为零。不要用人工构造的成功数组替代进程记录。
3. 每步的标准输出原样保存为 `名称.stdout`，例如 `cold.stdout`。每个输入文件最多 65,536 字节，编码为 UTF-8。每行一个完整 JSON 对象，native 和 precompiled 各四行，metal-volume 两行，其余各一行。标准错误、观察笔记和失败记录单独保存，无关输出不能混进 stdout。请勿上传序列号、凭据或原始寄存器转储。
4. 仅对已经完成采集的可信本地目录进行下列离线审核。第一条命令带 --emit 时在所有检查通过后独占创建 session.json，已有文件不会覆盖。无 --emit 时只检查。第二条命令独立核对已有的摘要记录及标准输出，无法代替第一条对完整运行目录的检查。

```powershell
python -B native/collect.py "$env:PAIR" "$env:LOGS" --emit
python -B native/session.py "$env:PAIR/pair.json" "$env:LOGS"
```

版本 3、4、5 分别为 18、20、21 步，最少提交数分别为 666、670、674。旧版缺失的项目不能视为通过。版本 5 的 674 是约定下限，包含 268 次直接提交，仓库中的合成样本只证明解析逻辑可验证该下限。检查器无法认证机器来源、证明实际使用的内核模块、排除人为生成的数据或验证真正的 DMA 写回。只有独立保留的原始实机证据才适合支持相应硬件结论。
