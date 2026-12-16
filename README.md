# WUJIE X5HP4NAG · Radeon 780M · macOS 26

Experimental driver port, portable tests and reviewable source patches for the Ryzen H 255 laptop. **No macOS boot, graphics acceleration, video output or sleep on this board has been confirmed.** Do not install on a daily machine. No EFI, firmware, SDK, system image, signing credentials or disk changes are included.

本项目针对无界 X5HP4NAG（1002:1900 BA、1D05:5008）。当前公开的是原生驱动研究代码，Windows 宿主测试和交叉链接都无法证明 macOS 能启动。请勿把其他机型的成功案例当作这台机器的验证结果。不要运行上游硬件初始化脚本。

## [R600 · 780M 初始化、队列与整机验收](docs/R600.md)

在 X5 的 Windows AMD Vulkan 驱动上，每轮 128 批、1,536 次提交、3,072 次间接派发、768 份快照通过比对。Darwin RADV、两个未加载的内核模块和 Metal 兼容层已重新构建。本机 macOS 启动、实际 GPU 队列、WindowServer 和硬件编解码均未验证。

[分批记录](docs/ROADMAP-R600.md) · [平台检查工具](field/README.md) · [验收报告](docs/validation-R600.json) · [完整联合检查](docs/qualification-R600.json)

阶段号按验收项排列，按功能批次打标签。较早的版本记录及其摘要只适用于对应标签。

## [R400.1 · 复用两条硬件队列](docs/R400.1.md)

Windows AMD Vulkan 在同一块 780M 上复用两条队列、一个信号量和一个栅栏，每轮运行完成 1,536 次跨队列交接、6,144 次间接调度。两轮的摘要相同。新增的[只读复查](darwin/resident.py)无需连接显卡。此补充不改变 R400 的 Darwin 运行组件，也没有验证 macOS 实机。

## [R400 · 780M 双队列与 Metal 验证](docs/R400.md)

**当前不建议将这台 X5 作为 macOS 主力机。** 两条 Windows AMD Vulkan 队列已在物理 780M 上轮流生成和读取间接参数，两轮测试结果一致。Darwin RADV、GPU 内核模块与 Metal 插件完成了交叉编译。macOS 实机初始化、实际提交、Metal 加速和内屏合成仍需验证。

- 主机回放覆盖 216 次图形提交和 150 次计算提交，合计 732 个指令缓冲区。完成信号由测试组件产生。
- 两次独立组装的 21 个运行文件和清单逐字节一致。40 项集成检查含 Windows 硬件对照。没有启动虚拟机、修改 EFI 或更改分区。
- [构建步骤](docs/REPRODUCE-R400.md) · [实机记录约定](docs/SESSION-V7.md) · [社区取舍](docs/COMMUNITY-R400.md) · [验证摘要](validation.json) · [测试数据](docs/qualification-R400.json) · [源码标签](https://github.com/loufilk/X5-780M-macOS26/tree/R400)

## 历史阶段

### [R300.2 · MT7922、YT6801 与面板只读检测](community/README.md)

可按需获取并核验上游固定版本的纯 Wi-Fi、Wi-Fi 加蓝牙或有线网卡包。三个方案各用独立目录。检测工具增加 `--links` 和 `--panel-clock`。本次没有更改 GPU 驱动或提供 EFI，联网和面板实际帧率需要真机验证。

### [R300 · 780M 启动、队列回读和 Metal 验证](docs/R300.md)

[R300.1 检查工具修订](docs/R300.1.md) 修正旧整包脚本对 23 个 RADV 导出的误报，增加独立目录检查。R300.2 保留这项修订。

**R300 为开发者源码预览。X5HP4NAG 尚未在真实 macOS 上完成 GPU 初始化、队列回读或 Metal 加速，暂不适合作为主力系统。**

| 路径 | 本轮可以复查的结果 | 实机尚缺的证据 |
|---|---|---|
| 驱动启动 | 两个 GPU 内核模块可独立交叉链接。用真实入口和模拟寄存器跑通 439 次固件调用、4 个 MES 包及两条队列 | 真实 PCI 电源状态、PSP/SMU 响应、页表可见性和硬件接管 |
| Darwin RADV | 777 步构建、23 个导出。主机回放涵盖 330 个提交和 660 个间接命令缓冲 | macOS 驱动实际提交、完成信号、缓存一致性和回读 |
| Metal | 108 个 Vulkan 入口、1,332 个 Objective-C 方法，重复项和编译警告均为零。新增三维、压缩和深度模板回读探针 | Metal 框架实际使用该插件、WindowServer 合成及内屏稳定性 |
| Windows 780M | AMD Vulkan 离屏对照。3 轮渲染结果相同，另有 4 种纹理逐字节对照 | 测量仅适用于 Windows 的 AMD 驱动 |

[复现步骤](docs/REPRODUCE-R300.md) · [21 步日志约定](docs/DARWIN-R300.md) · [结果清单](docs/validation-R300.json) · [社区核对](docs/COMMUNITY-R300.md) · [R180 基线](docs/R180.md) · [版本](https://github.com/loufilk/X5-780M-macOS26/tags) · [反馈](https://github.com/loufilk/X5-780M-macOS26/issues)

**Developer preview.** The GPU kernel sources, RADV and the Metal plugin cross-link for x86_64 Darwin. Windows tests use host memory or a separate AMD Vulkan control. Native firmware acceptance, hardware queues on macOS, Metal execution and display operation on this board remain unverified. The source archive contains no installer.

## Run the portable tests

Python 3.10+ and clang++ with C++17 are required. Run from this directory. Tests use temporary files under build/ and do not open devices.

```sh
python -B test_host.py
```

## Sources and scope

* [nullarc](https://github.com/luuumi-dev/nullarc/tree/e1bbe9d0bd872786c25cec5cfe0c41432ed5e4c7) provides the AMD GPU and Metal baseline. Video patches use [53f79f2](https://github.com/luuumi-dev/nullarc/tree/53f79f20f0bc0d42f0dc695a0c7378ca2994d26e).
* [WUJIE15XA](https://github.com/QiRanChenk/MECHREVO-WUJIE15XA-8745HS-Hackintosh) provides related ACPI and device sources. The board differs. Each patch carries the exact normalized base file SHA-256. See [patch targets](patches.json). The supplemental X5 text inputs are in baseline/.
* Local build depends on licensed SDKs, a separate runtime and board fixtures. The portable tests and graphics build have separate prerequisites. Please report the exact tag, toolchain, first failing check and anonymized device IDs. Keep serial numbers, EDID dumps, network addresses and credentials out of issues.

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
* [R10](docs/R10.md) 集成验证与复现说明
* [R11](docs/R11.md) Windows ASan 最小复现与基线
* [R12](docs/R12.md) Windows ASan 的进程边界保护
* [R13](docs/R13.md) Metal function table validation and typed nullable slots
* [R14](docs/R14.md) Bind device and pipeline queries to existing implementations
* [R15](docs/R15.md) Give the primary Metal class ownership of public entry points
* [R16](docs/R16.md) Strict Metal compilation and explicit API boundaries
* [R17](docs/R17.md) Filter framebuffer-fetch bindings when constructing pipeline masks
* [R18](docs/R18.md) Share IOSurface identity and snapshot writes before submission
* [R19](docs/R19.md) Phoenix compute ordering and delayed framebuffer metadata
* [R20](docs/R20.md) R20 离线集成验证与社区复现
* [R21](docs/R21.md) Account for wired buffers across GPU clients
* [R22](docs/R22.md) Use a deadline for buffer retirement and stop on lost VM health
* [R23](docs/R23.md) Index live client buffers for sparse flush and handle reuse
* [R24](docs/R24.md) Reject mixed-engine batches and discontinuous GPU address spans
* [R25](docs/R25.md) Backport RADV table retirement before kernel handle reuse
* [R26](docs/R26.md) Gate optional compute wave variants on Vulkan subgroup limits
* [R27](docs/R27.md) Validate shared image extents and separate video plane usage
* [R28](docs/R28.md) Publish Metal library indexes atomically under concurrent compilation
* [R29](docs/R29.md) Treat malformed shader cache records as misses
* [R30](docs/R30.md) Distinguish VBL timer lateness from callback overruns
* [R31](docs/R31.md) Carry color metadata and verify decoded NV12 and P010 planes
* [R32](docs/R32.md) Verify encoder input planes and constant-rate packet timelines
* [R33](docs/R33.md) Add a self-contained VideoToolbox encode and decode probe
* [R34](docs/R34.md) Inspect default CoreAudio input and output without recording
* [R35](docs/R35.md) Separate MT7922 attachment from interface and address readiness
* [R36](docs/R36.md) Revalidate all three GPU apertures before post-wake register access
* [R37](docs/R37.md) Measure sleep drain time and identify outstanding GPU queues
* [R38](docs/R38.md) Serialize client buffer mapping with GPU power transitions
* [R39](docs/R39.md) Stop firmware replay immediately on a changed power generation
* [R40](docs/R40.md) Track thermal, AC and low-battery transitions without power writes
* [R41](docs/R41.md) Revalidate HDMI scanout placement on hotplug polls
* [R42](docs/R42.md) Roll back partial USB controller routing after power changes
* [R43](docs/R43.md) Differentiate Bluetooth, USB and built-in audio routes
* [R44](docs/R44.md) Measure advertised conferencing formats without capturing a frame
* [R45](docs/R45.md) Tie Metal clear and readback to the exact X5 PCI parent
* [R46](docs/R46.md) Measure framebuffer scheduling deltas without resetting counters
* [R47](docs/R47.md) Check compute results and requested wave sizes on Windows Vulkan
* [R48](docs/R48.md) Compare Vulkan dynamic rendering with the Metal readback pattern
* [R49](docs/R49.md) Draw coordinate patterns across a Vulkan pipeline cache reload
* [R50](docs/R50.md) Share the draw oracle across Vulkan and Metal and verify the R50 build
* [R51](docs/R51.md) Pin the exact Mesa source used for Phoenix
* [R52](docs/R52.md) Lock all 17 backend patches and 37 source transitions
* [R53](docs/R53.md) Reconstruct the complete RADV Darwin tree
* [R54](docs/R54.md) Generate the x86_64 Darwin LLVM cross profile
* [R55](docs/R55.md) Build all RADV targets with NIR and ACO
* [R56](docs/R56.md) Resolve the missing Darwin CPU model provider
* [R57](docs/R57.md) Bound ACO diagnostic formatting and label parsing
* [R58](docs/R58.md) Keep a live BO intact on duplicate kernel handles
* [R59](docs/R59.md) Reject unresolved strong symbols in the finished ICD
* [R60](docs/R60.md) Automate a clean Mesa to Darwin RADV rebuild
* [R61](docs/R61.md) Require a live matching Phoenix topology and ABI
* [R62](docs/R62.md) Hold the BO table lock until metadata reads complete
* [R63](docs/R63.md) Reserve sync records once per Vulkan submission chunk
* [R64](docs/R64.md) Validate a complete batch before issuing split submits
* [R65](docs/R65.md) Expose a versioned native ICD compatibility marker
* [R66](docs/R66.md) Run upstream budget and kernel transport fixtures on Windows
* [R67](docs/R67.md) Exercise the compiled native session eligibility predicates
* [R68](docs/R68.md) Verify large timeline batches and bad submission lengths
* [R69](docs/R69.md) Test every submit boundary through 257 command buffers
* [R70](docs/R70.md) Rebuild with warnings as errors and ad hoc code pages
* [R71](docs/R71.md) Verify every linked SHA256 code page
* [R72](docs/R72.md) Replace build-host paths with a relocatable Vulkan manifest
* [R73](docs/R73.md) Stage the new driver atomically outside the system
* [R74](docs/R74.md) Reject 15 malformed ICD packages and symbol bindings
* [R75](docs/R75.md) Register and recheck source-built runtime components
* [R76](docs/R76.md) Locate the ICD relative to the active Metal bundle
* [R77](docs/R77.md) Require the X5 native RADV contract before Metal initialization
* [R78](docs/R78.md) Match RADV driver properties and compute limits to Phoenix
* [R79](docs/R79.md) Gate Metal readiness on queue and rendering entry points
* [R80](docs/R80.md) Bind the runtime acceptance check to the rebuilt provider
* [R81](docs/R81.md) Remove large automatic buffers from Metal logging
* [R82](docs/R82.md) Publish a stable default logging destination once
* [R83](docs/R83.md) Count concurrent Metal allocations and command lifetimes atomically
* [R84](docs/R84.md) Initialize pool reuse and timestamp limits outside hot logging
* [R85](docs/R85.md) Reject incomplete command state before recording
* [R86](docs/R86.md) Use the vertex index for frame transport and add a Metal compute kernel
* [R87](docs/R87.md) Compile the probe MSL to a three-entry Apple library on Windows
* [R88](docs/R88.md) Check the AIR translation layout and pin three logical-address modules
* [R89](docs/R89.md) Exercise translated compute and render pipelines with robust storage
* [R90](docs/R90.md) Run the same Metal source offscreen through Windows Vulkan
* [R91](docs/R91.md) Validate both words from every Metal compute thread
* [R92](docs/R92.md) Link a native Metal compute readback mode
* [R93](docs/R93.md) Check the loaded RADV image around a native Metal trial
* [R94](docs/R94.md) Compare precompiled and runtime Metal library paths
* [R95](docs/R95.md) Verify the cross-linked Metal plugin and RADV as a pair
* [R96](docs/R96.md) Build the complete graphics pair in one isolated directory
* [R97](docs/R97.md) Resolve mandatory Metal lookup names to actual Mesa implementations
* [R98](docs/R98.md) Add optional pinned AIR resources and an Apple compiled shader library
* [R99](docs/R99.md) Reject missing dispatch implementations and changed shader interfaces
* [R100](docs/R100.md) Isolate Phoenix display selectors and verify the complete Darwin graphics build
* [R101](docs/R101.md) Check Phoenix command width and ring position before staging
* [R102](docs/R102.md) Unwind failed RADV device creation before touching uninitialized pools
* [R103](docs/R103.md) Derive per-payload checks for the Phoenix firmware staging path
* [R104](docs/R104.md) Require contiguous payloads and successful PSP and SMU responses
* [R105](docs/R105.md) Replay pinned firmware under transport errors and data mutations
* [R106](docs/R106.md) Gate live queue adoption on acknowledged Phoenix firmware and GFX power-up
* [R107](docs/R107.md) Preflight all nine firmware hashes and require a fresh PSP session
* [R108](docs/R108.md) Invalidate stale mappings and remove synthetic completion from the native client
* [R109](docs/R109.md) Recheck MES compute and graphics proof writes at handoff
* [R110](docs/R110.md) Expose connection-local engine counts with the retired sequence watermark
* [R111](docs/R111.md) Build the complete RADV user-mode path as an isolated Windows fixture
* [R112](docs/R112.md) Exercise the production board and ABI handshake in the host ICD
* [R113](docs/R113.md) Reproduce direct ICD submission and device-failure cleanup without a system loader
* [R114](docs/R114.md) Read retired progress from the VkDevice transport in Darwin RADV
* [R115](docs/R115.md) Submit buffer copy and fill through RADV and detect false-positive fences
* [R116](docs/R116.md) Compare the same copy and fill on the physical Windows 780M
* [R117](docs/R117.md) Cross-link an opt-in native queue probe with paired progress and readback
* [R118](docs/R118.md) Integrate X5Queue into local Metal assembly and verify its code pages
* [R119](docs/R119.md) Chain legacy and synchronization2 submissions through a timeline semaphore
* [R120](docs/R120.md) Propagate GPU loss through Vulkan waits without misreporting an ordinary timeout
* [R121](docs/R121.md) Pin a private three-stage Metal translation table for direct RADV tests
* [R122](docs/R122.md) Compile translated Metal compute and graphics pipelines in RADV and submit 35 command buffers
* [R123](docs/R123.md) Count top-level GFX11 commands at the actual RADV mock submit boundary
* [R124](docs/R124.md) Build X5Render for verified direct-ICD compute and offscreen draw readback
* [R125](docs/R125.md) Verify the paired Darwin queue and rendering bundle with mutation tests
* [R126](docs/R126.md) Bind the Metal backend to live RADV progress at device initialization
* [R127](docs/R127.md) Require retired graphics progress for every native Metal command buffer
* [R128](docs/R128.md) Require exact plugin and RADV image hashes for native Metal qualification
* [R129](docs/R129.md) Resolve all mandatory Metal API lookups inside a live Vulkan device dispatch
* [R130](docs/R130.md) Verify ACO machine code statistics for all translated pipeline stages
* [R131](docs/R131.md) Advertise only the graphics and compute rings actually adopted on X5
* [R132](docs/R132.md) Track both engine types and pending transitions in the isolated submit transport
* [R133](docs/R133.md) Submit a dependent copy on a dedicated compute queue after a graphics fill
* [R134](docs/R134.md) Preserve the producer engine in binary and timeline synchronization
* [R135](docs/R135.md) Reject unimplemented context dependency arrays before touching the submit path
* [R136](docs/R136.md) Prevent command replay after a partial split or failed signal attachment
* [R137](docs/R137.md) Validate and publish all semaphore signals as one provider transaction
* [R138](docs/R138.md) Run translated compute shaders on ring zero of the dedicated compute family
* [R139](docs/R139.md) Validate the full completion tuple before folding GPU sequence progress
* [R140](docs/R140.md) Exercise 258 dependent submissions across both queues with changing patterns
* [R141](docs/R141.md) Run the patched kernel PSP and SMU methods in a memory-only replay
* [R142](docs/R142.md) Exercise real PSP rejection paths, stale fences and ring wrap
* [R143](docs/R143.md) Exercise both MES queue adoption orders through the kernel implementation
* [R144](docs/R144.md) Inspect every compute and graphics ring word issued by the real kernel methods
* [R145](docs/R145.md) Validate every normalized IB before reserving a kernel ring slot
* [R146](docs/R146.md) Require an engine-local completion value inside the active fence window
* [R147](docs/R147.md) Drive the original user client submit, mapping coverage, fence and wait code
* [R148](docs/R148.md) Connect RADV directly to the replayed client and both kernel rings
* [R149](docs/R149.md) Return the original wait selector results through the host RADV transport
* [R150](docs/R150.md) Compare translated shader submissions byte for byte through the final kernel IB packets
* [R151](docs/R151.md) Derive GFXHUB aperture and both fallback pages from the live layout
* [R152](docs/R152.md) Protect the MES scheduler cursor and check both 64-bit completions
* [R153](docs/R153.md) Reserve a single MES initialization session after verified firmware startup
* [R154](docs/R154.md) Add a verified single-connection path for the MES handoff
* [R155](docs/R155.md) Run the complete patched C scheduler tool against the kernel replay
* [R156](docs/R156.md) Fail at the first missing MES proof under sixteen isolated faults
* [R157](docs/R157.md) Serialize setup writes and queue adoption against the reserved client
* [R158](docs/R158.md) Add a bounded upload channel for contiguous MES initialization data
* [R159](docs/R159.md) Coalesce consecutive setup writes without crossing any observation point
* [R160](docs/R160.md) Use the full PSP to MES bootstrap for every bridged RADV executable
* [R161](docs/R161.md) Replace fixed VMID replay with the actual four-level GPU page-table code
* [R162](docs/R162.md) Reject unrepresentable physical pages and preserve existing leaves on rollback
* [R163](docs/R163.md) Protect VMID lifetime with the current binding and its actual last submission
* [R164](docs/R164.md) Exercise the real GEM VA selector across map, submit, completion and unmap
* [R165](docs/R165.md) Walk every top-level RADV IB page in the bridged kernel before retirement
* [R166](docs/R166.md) Cancel dependent Metal work if upload command finalization fails
* [R167](docs/R167.md) Test the plugin queue implementation with ten Vulkan outcomes
* [R168](docs/R168.md) Submit all translated graphics batches through the original NVMTL queue functions
* [R169](docs/R169.md) Verify the NVMTL submission functions on the physical Windows Radeon 780M
* [R170](docs/R170.md) Bound plugin fence wait arithmetic and publish the process budget atomically
* [R171](docs/R171.md) Keep asynchronous Metal staging alive when completion is uncertain
* [R172](docs/R172.md) Serialize all driver queue calls and require fallback image completion
* [R173](docs/R173.md) Test exact plugin clear and sparse queue failure paths
* [R174](docs/R174.md) Enable warnings as errors for the complete Windows RADV test build
* [R175](docs/R175.md) Qualify paired Darwin and Windows builds with an explicit physical control
* [R176](docs/R176.md) Carry retired and per-engine progress across every native probe sample
* [R177](docs/R177.md) Verify ordered Vulkan and Metal probe transcripts offline
* [R178](docs/R178.md) Exercise the Metal command pool from allocation through confirmed retirement
* [R179](docs/R179.md) Correlate Metal command counts with kernel completion and reject failed submits
* [R180](docs/R180.md) Audit gfx1103 code from ACO to RADV and qualify the paired macOS 26 build
* [R181](docs/R181.md) Derive exact startup file pins from the verified local archive
* [R182](docs/R182.md) Snapshot nine verified inputs and derive immutable firmware spans
* [R183](docs/R183.md) Run the PSP and SMU sequence through one typed transport
* [R184](docs/R184.md) Link a Darwin file verifier and unique IOKit service probe
* [R185](docs/R185.md) Drive the patched Darwin startup selectors from the actual client
* [R186](docs/R186.md) Reserve one connection for the entire firmware transaction
* [R187](docs/R187.md) Bind startup reservation to the live Darwin wake epoch
* [R188](docs/R188.md) Require a sealed firmware session before scheduler admission
* [R189](docs/R189.md) Link the opt-in single-connection firmware client on Darwin
* [R190](docs/R190.md) Retire the unpaired multi-process firmware launcher
* [R191](docs/R191.md) Read the PSP requested TMR size before accepting reservation
* [R192](docs/R192.md) Bound PSP and SMU mailbox polling by measured elapsed time
* [R193](docs/R193.md) Order PSP response reads and measure fence latency
* [R194](docs/R194.md) Pass MES readback through the real VRAM user-client handlers
* [R195](docs/R195.md) Verify the full VMID0 flat table before enabling translation
* [R196](docs/R196.md) Read back VMID0 address pairs and reject ambiguous apertures
* [R197](docs/R197.md) Route both queue proof writes through VMID0 translation
* [R198](docs/R198.md) Validate the executed probe tail and its PTE before queue adoption
* [R199](docs/R199.md) Reject stale queue markers before ringing either doorbell
* [R200](docs/R200.md) Exercise the firmware client and translated MES proofs in the RADV bridge
* [R201](docs/R201.md) Start the queue watchdog on the first pending submission
* [R202](docs/R202.md) Stop publishing completions after watchdog intervention
* [R203](docs/R203.md) Restrict watchdog recovery to an acknowledged live VMID
* [R204](docs/R204.md) Recheck the waiting client before cache flush and fence publication
* [R205](docs/R205.md) Sample the kernel progress selector across every RADV request
* [R206](docs/R206.md) Keep application command data out of the kernel log
* [R207](docs/R207.md) Allocate and release RADV contexts through the production handler
* [R208](docs/R208.md) Add fixed indirect-buffer patterns with full arena verification
* [R209](docs/R209.md) Replay cross-engine readback through real submit and wait handlers
* [R210](docs/R210.md) Link a headless Darwin IOKit queue and readback diagnostic
* [R211](docs/R211.md) Exercise the full direct client resource lifetime on the host
* [R212](docs/R212.md) Inject failures across the complete IOKit queue transaction
* [R213](docs/R213.md) Reject inconsistent BO mapping, ticket, engine and data replies
* [R214](docs/R214.md) Build a fixed scheduler executable alongside the Darwin clients
* [R215](docs/R215.md) Record a bounded scheduler handoff receipt after both probes
* [R216](docs/R216.md) Check the exact Darwin allocation before publishing a BO
* [R217](docs/R217.md) Validate host-memory imports before exposing the RADV view
* [R218](docs/R218.md) Publish a CPU mapping only after its complete span is valid
* [R219](docs/R219.md) Reject partial BO views before caching a CPU pointer
* [R220](docs/R220.md) Validate the full-width Darwin Hello reply
* [R221](docs/R221.md) Connect Mesa command marshalling to the Phoenix ring replay
* [R222](docs/R222.md) Keep the wait-last sentinel out of hardware fence data
* [R223](docs/R223.md) Validate allocated Phoenix context IDs before returning to RADV
* [R224](docs/R224.md) Bind RADV only to an unambiguous live IOKit service
* [R225](docs/R225.md) Require a single Phoenix service before MES startup
* [R226](docs/R226.md) Roll back failed IOKit BO descriptor views before zeroing
* [R227](docs/R227.md) Preserve the full handle when releasing a Phoenix BO
* [R228](docs/R228.md) Validate host descriptor lengths before wiring imported memory
* [R229](docs/R229.md) Gate descriptor retention on the live GPU epoch and memory view
* [R230](docs/R230.md) Run both queue clients through the Phoenix BO and mapping handlers
* [R231](docs/R231.md) Remove formatted logging from Metal command allocation failure
* [R232](docs/R232.md) Require clean command allocation counters for a native Metal pass
* [R233](docs/R233.md) Reject incomplete Metal draw and upload batches before submission
* [R234](docs/R234.md) Stop Metal queue publication on lost or missing fences
* [R235](docs/R235.md) Claim Metal fence completion once across concurrent callers
* [R236](docs/R236.md) Validate every fallback texture setup handle and device-loss result
* [R237](docs/R237.md) Keep invalid sparse bindings and lost fences out of the queue
* [R238](docs/R238.md) Check command and sparse queue serialization under contention
* [R239](docs/R239.md) Share pixel and padding validation for clipped desktop rendering
* [R240](docs/R240.md) Exercise dynamic scissor and padded readback on Phoenix
* [R241](docs/R241.md) Use the same moving Metal scissors and padded blits in X5Devices
* [R242](docs/R242.md) Verify raster coverage and untouched guard bytes in Darwin results
* [R243](docs/R243.md) Preserve scissor bounds across the Metal to Vulkan conversion
* [R244](docs/R244.md) Validate Metal texture transfer coordinates and slice arithmetic
* [R245](docs/R245.md) Honor volume depth and compressed image edges in Vulkan copies
* [R246](docs/R246.md) Route viewport, graphics pipeline and scissors through the NVMTL encoder
* [R247](docs/R247.md) Execute the plugin draw encoder on the Windows Phoenix control
* [R248](docs/R248.md) Execute NVMTL image transitions and readback on the 780M control
* [R249](docs/R249.md) Check actual array and volume Vulkan records from both Metal blit encoders
* [R250](docs/R250.md) Run distinct padded texture uploads and readbacks on the 780M
* [R251](docs/R251.md) Require real Metal buffer to texture to buffer evidence
* [R252](docs/R252.md) Keep Metal dispatch chunks and partial groups in range
* [R253](docs/R253.md) Run the Metal compute encoder through both Phoenix queue families
* [R254](docs/R254.md) Check full width Metal dispatch and indirect argument ranges
* [R255](docs/R255.md) Exercise nonzero dispatch bases on the physical Windows control
* [R256](docs/R256.md) Validate three PCI windows before touching layout registers
* [R257](docs/R257.md) Exercise the patched PCI driver entry and teardown methods in isolation
* [R258](docs/R258.md) Gate IOKit registration on DMA readback and power registration
* [R259](docs/R259.md) Preserve a possible PSP owner across timeout and stop
* [R260](docs/R260.md) Exercise sleep, retry and stale PCI state in the actual PM callback
* [R261](docs/R261.md) Distinguish firmware completion, scheduler ownership and held devices
* [R262](docs/R262.md) Link a read-only Darwin PCI and GPU readiness diagnostic
* [R263](docs/R263.md) Verify typed registry parsing and PCI parent selection
* [R264](docs/R264.md) Bind firmware and direct readback to the same live registry device
* [R265](docs/R265.md) Verify scheduler identity before reservation and after dual adoption
* [R266](docs/R266.md) Keep the accelerator proxy alive through concurrent close and mapping
* [R267](docs/R267.md) Select a live native provider attached to the accelerator PCI device
* [R268](docs/R268.md) Expose the owning GPU and epoch on the live transport connection
* [R269](docs/R269.md) Bind live RADV sessions to the real transport and topology
* [R270](docs/R270.md) Expose a verified device connection from the Darwin ICD
* [R271](docs/R271.md) Check the live binding at every queue and render sample
* [R272](docs/R272.md) Bind native Metal probes and the plugin to the same physical PCI parent
* [R273](docs/R273.md) Reject mixed GPU identities across all seven Darwin receipts
* [R274](docs/R274.md) Revalidate ownership across both direct ring address windows
* [R275](docs/R275.md) Package all four startup clients with verified Mach-O page hashes
* [R276](docs/R276.md) Identify the actual copy and fill programs in the 16 KiB RADV probe
* [R277](docs/R277.md) Bind a bounded buffer view to the synchronous Windows test callback
* [R278](docs/R278.md) Check the actual program addresses and all three dispatched transfer grids
* [R279](docs/R279.md) Model 128-bit loads and stores between pending and retired submissions
* [R280](docs/R280.md) Reject corrupted transfer IBs and mappings before any modeled store
* [R281](docs/R281.md) Withhold scheduler receipts until close and final registry verification
* [R282](docs/R282.md) Revalidate the unique provider after closing boot and direct ring clients
* [R283](docs/R283.md) Bind an offline startup transcript to seven queue and Metal routes
* [R284](docs/R284.md) Reject mixed startup, ring, RADV and Metal session evidence
* [R285](docs/R285.md) Verify the eleven local startup and graphics images against the operator session
* [R286](docs/R286.md) Bound full 3D image spans and derive pitches from compression blocks
* [R287](docs/R287.md) Preflight both Metal buffer and image paths before recording barriers
* [R288](docs/R288.md) Select exactly one depth or stencil plane and restore nested Metal state
* [R289](docs/R289.md) Exercise four guarded image paths through the paired Darwin queue probe
* [R290](docs/R290.md) Compare real NVMTL plane encoders with the direct Windows 780M control
* [R291](docs/R291.md) Partition compute and graphics doorbells before Phoenix queue creation
* [R292](docs/R292.md) Require disjoint hardware doorbells at both kernel queue adoptions
* [R293](docs/R293.md) Check the full MES packets in the kernel before publishing their write shadow
* [R294](docs/R294.md) Observe queue fences and command processor activity in the same locked sample
* [R295](docs/R295.md) Carry volume and idle evidence through a linked twenty-step session
* [R296](docs/R296.md) Bind completed PSP rejection codes to the wake and command
* [R297](docs/R297.md) Distinguish setup rejection, timeout and reply loss without a second command
* [R298](docs/R298.md) Pair a Metal blit probe with the four Vulkan plane controls
* [R299](docs/R299.md) Link the Metal and RADV image readbacks to the same Darwin session
* [R300](docs/R300.md) Rebuild Phoenix kernel modules and verify the full X5 graphics path offline
* [R300.1](docs/R300.1.md) Share the RADV export audit and verify standalone X5 runtime pairs
* [R300.2](community/README.md) Integrate pinned MT7922 and YT6801 profiles and read-only link and refresh probes
* [R301](docs/R301.md) Bind firmware failure details to the observed device and wake
* [R302](docs/R302.md) Diagnose interrupted firmware runs without manufacturing success
* [R303](docs/R303.md) Replay all firmware errors through the production report writer
* [R304](docs/R304.md) Stop reading PSP response memory when the completion fence is missing
* [R305](docs/R305.md) Qualify SMU parameter reads and refuse an unavailable mailbox
* [R306](docs/R306.md) Preserve the firmware stop across a late ring teardown request
* [R307](docs/R307.md) Validate the live aperture on both sides of PSP ring creation
* [R308](docs/R308.md) Reject stale PSP completions after a framebuffer remap
* [R309](docs/R309.md) Keep a wake-scoped record of mismatched TMR requirements
* [R310](docs/R310.md) Report a verified TMR size conflict separately from a PSP rejection
* [R311](docs/R311.md) Require a stable in-budget MES acknowledgment
* [R312](docs/R312.md) Stop on split compute or GFX probe results
* [R313](docs/R313.md) Bound scheduler and probe replies by elapsed time
* [R314](docs/R314.md) Protect the previous MES reply before clearing status
* [R315](docs/R315.md) Bind kernel queue adoption to its MES command and phase
* [R316](docs/R316.md) Bind the six startup doorbells to their write shadows
* [R317](docs/R317.md) Verify probe packets before publishing pollable write pointers
* [R318](docs/R318.md) Check both 960-word GFX clear-state images at publication and handoff
* [R319](docs/R319.md) Stop user submissions after a queue shadow mismatch
* [R320](docs/R320.md) Keep late WAIT_SEQ observations out of user fence retirement
* [R321](docs/R321.md) Preflight complete Darwin sync batches before updating payloads
* [R322](docs/R322.md) Support pending Vulkan waits without forcing GPU completion
* [R323](docs/R323.md) Keep waits bound to the original sync object across unlocks
* [R324](docs/R324.md) Preserve dependency and signal identities across Darwin submission
* [R325](docs/R325.md) Share one submission deadline across all RADV dependencies
* [R326](docs/R326.md) Validate every indirect buffer before splitting a hardware submission
* [R327](docs/R327.md) Detach the exact buffer wrapper before unmap and handle reuse
* [R328](docs/R328.md) Unmap remaining native CPU views before closing the RADV connection
* [R329](docs/R329.md) Exercise cloned RADV providers with two concurrent threads
* [R330](docs/R330.md) Pin both rebuilt RADV transports and verify linked implementations
* [R331](docs/R331.md) Publish Metal translation entries with same-directory atomic replacement
* [R332](docs/R332.md) Use one store path for AIR and Metal shader cache variants
* [R333](docs/R333.md) Match cached SPIR-V entry points to the requested Metal stage
* [R334](docs/R334.md) Validate specialized and linked shaders on both cache tiers
* [R335](docs/R335.md) Scope dynamic threadgroup memory to one translation
* [R336](docs/R336.md) Keep exact thread counts in indirect compute commands
* [R337](docs/R337.md) Carry indirect threadgroup memory into Metal compute specialization
* [R338](docs/R338.md) Reject wrapped and overwide linearized compute groups
* [R339](docs/R339.md) Prepare every nonuniform pipeline before recording compute work
* [R340](docs/R340.md) Reserve ownership before creating a compute pipeline
* [R341](docs/R341.md) Shrink the translator fingerprint frame on the Darwin worker
* [R342](docs/R342.md) Cover every storage texture in both descriptor change maps
* [R343](docs/R343.md) Replay descriptor writes and copies across the full storage band
* [R344](docs/R344.md) Move descriptor staging off worker stacks and reuse it per command buffer
* [R345](docs/R345.md) Reuse unchanged image descriptors without copying uninitialized storage
* [R346](docs/R346.md) Enforce a per-function stack budget in both Darwin plugin builds
* [R347](docs/R347.md) Retry descriptor allocations only on exhausted or fragmented pools
* [R348](docs/R348.md) Translate exact 3D edge dispatch geometry into AIR region constants
* [R349](docs/R349.md) Add a guarded Metal 3D edge shader and independent readback oracle
* [R350](docs/R350.md) Bind guarded 3D dispatch readback to the real Metal provider probe
* [R351](docs/R351.md) Run the reviewed 3D Metal translation on both Windows 780M queues
* [R352](docs/R352.md) Drive both Windows queues through the original NVMTL region encoder
* [R353](docs/R353.md) Embed the reviewed edge module for loader-free RADV probes
* [R354](docs/R354.md) Send ragged dispatches through the RADV client and both kernel queue models
* [R355](docs/R355.md) Link two native 3D readback modes directly to the paired Darwin ICD
* [R356](docs/R356.md) Check both RADV edge command lists after the kernel page walk
* [R357](docs/R357.md) Check every recorded PM4 grid for gaps and overlapping edge regions
* [R358](docs/R358.md) Bind each edge pipeline to its actual mapped ACO program bytes
* [R359](docs/R359.md) Test PM4 geometry and shader identity without relying on the outer digest
* [R360](docs/R360.md) Qualify the same 3D kernel through translation, packet replay and hardware readback
* [R361](docs/R361.md) Serialize watchdog rearming with suspend and driver stop
* [R362](docs/R362.md) Skip fence sampling when no client can retire
* [R363](docs/R363.md) Do not repoll a queue after the suspend drain budget expires
* [R364](docs/R364.md) Revalidate the PCI window on every resumed drain sample
* [R365](docs/R365.md) Require consistent aperture and flush samples across wake
* [R366](docs/R366.md) Keep pre-ring SMU transactions closed across a power loss
* [R367](docs/R367.md) Replay power loss on the actual PSP failure paths
* [R368](docs/R368.md) Run four scheduler lifetimes against one retained aperture
* [R369](docs/R369.md) Verify clients cannot refresh an expired queue generation
* [R370](docs/R370.md) Gate power transitions on both engines at the last nanosecond
* [R371](docs/R371.md) Pin the compositor mark channel to the active RADV device
* [R372](docs/R372.md) Close the lock-independent mark path on stale wake epochs
* [R373](docs/R373.md) Retain one same-parent accelerator for the lifetime of a mark channel
* [R374](docs/R374.md) Preserve pending composites when the accelerator table fills
* [R375](docs/R375.md) Keep the prior scanout when a compositor writer times out
* [R376](docs/R376.md) Retire compositor holds only on a verified later queue generation
* [R377](docs/R377.md) Carry the wake generation through both asynchronous flip slots
* [R378](docs/R378.md) Serialize flip publication and retain the original display pipe
* [R379](docs/R379.md) Use per-buffer surface acknowledgements and bounded completion retries
* [R380](docs/R380.md) Link the Metal notification path through both kernel endpoints in replay
* [R381](docs/R381.md) Compare live AMD Vulkan readbacks with independent grid digests
* [R382](docs/R382.md) Emit comparable readback hashes from the Darwin render and Metal probes
* [R383](docs/R383.md) Validate a 24-step Darwin session with three independent edge probes
* [R384](docs/R384.md) Bind extended logs to the full pair and readback-capable tools
* [R385](docs/R385.md) Exercise every bit of the three route readback records
* [R386](docs/R386.md) Compile a Metal producer for eight bounded indirect dispatch records
* [R387](docs/R387.md) Read back GPU-written dispatch arguments on both Phoenix engines
* [R388](docs/R388.md) Consume Metal-generated indirect dimensions across both physical Vulkan queues
* [R389](docs/R389.md) Pin dual-engine indirect dispatch in the Darwin render probe
* [R390](docs/R390.md) Replay ordered producer and consumer submissions through RADV and both kernel rings
* [R391](docs/R391.md) Propagate indirect compute failures through both Metal encoders
* [R392](docs/R392.md) Define a native Metal indirect readback with no host grid patching
* [R393](docs/R393.md) Verify shader-reported workgroup counts from GPU-written indirect arguments
* [R394](docs/R394.md) Run both Metal compute encoders and their memory barrier on the Windows 780M
* [R395](docs/R395.md) Cross-link the indirect producer and consumer in the native Metal probe
* [R396](docs/R396.md) Bind both RADV handoffs and the Metal indirect probe to one Darwin session
* [R397](docs/R397.md) Revalidate PCI mappings and HDP remapping across cold GPU ownership
* [R398](docs/R398.md) Verify indirect addresses and ACO code inside both RADV packet streams
* [R399](docs/R399.md) Make Metal AIR and complete runtime manifests independent of build paths
* [R400](docs/R400.md) Publish reproducible 780M boot, dual-queue and Metal verification for R400
