# Phoenix firmware transaction

X5Boot is source for a development client. The supported build target here is x86_64 macOS 26, the pinned Phoenix user ABI and the paired X5 development overlay for 1002:1900 revision BA with subsystem 1D05:5008. Matching a device ID alone does not establish a safe memory map. No installation, boot changes, prebuilt drivers or firmware are supplied.

## Reproduce without opening a device

Run from the source root with Python 3.11+, Clang/LLVM and the pinned nullarc source. Use an existing local archive and SDK. On Windows use the CLANG64 environment and on Linux install the OpenSSL development headers. X5_SANITIZE=1 enables address and undefined-behavior checks for the host suites.

```
python native/firmware.py ARCHIVE
python native/startup.py ARCHIVE BASE
python native/startup_replay.py BASE ARCHIVE
python native/replay.py BASE ARCHIVE
python native/mes_replay.py BASE ARCHIVE
python native/build_startup.py BASE SDK OUTPUT
```

BASE is the clean pinned upstream source, not the build directory. ARCHIVE is the original locally held archive pinned by firmware26.json. SDK is a macOS 26.1 SDK. The last command builds and inspects OUTPUT/X5Boot. None of these commands opens a GPU or runs a Mach-O. Verification-only mode on the target accepts a directory of the nine already present regular files. The service probe needs a compatible debug service and can open one connection. Neither mode initiates firmware loading.

## Boundaries

The client validates the entire file set before any device call, then reads Hello and the live layout. A wake epoch and an exclusive owner bind ring creation, TOC and TMR setup, staged IP images, RLC autoload and the ordered SMU messages. MC addresses and the CPU physical base come from separate fields. Neither a previous run's map nor another machine's addresses are accepted.

A disconnected owner leaves the transaction interrupted until a clean driver lifecycle. Do not retry after an ambiguous response. A sealed transaction allows subsequent scheduler tests. A successful firmware receipt alone establishes no queue, readback or acceleration. The old multi-process script exits without touching hardware.

The offline transport checks call shapes and failure propagation. The selector replay uses extracted production method bodies with memory-backed registers and synthetic completion. It does not check actual PSP timing, VRAM coherency, PCI mapping, IOKit scheduling or native execution. The explicit hardware path can hang the only display, including before diagnostic output becomes available. It has not been run on this board.

## Direct queue isolation

The same build now also produces X5Ring. This diagnostic is separate from firmware loading and requires queues already adopted by the paired development driver. No arguments returns a usage error without opening a service. The two explicit hardware modes use only fixed-size private data and fixed packet patterns. A short path attempts eight submissions. The repeat path attempts 260. Neither is part of any build or host test command.

For each paired operation one engine writes a pattern to a private buffer. The other copies part of it in reverse order. The CPU checks every dword after both fences and compares per-connection engine counters. Both canonical VA halves and submission orders are required. If the submission outcome is uncertain, the client stops immediately and leaves GPU resource lifetimes to the driver's deferred close logic.

Run `python native/ring_replay.py BASE ARCHIVE` to exercise the host interpreter. Its output never qualifies as Darwin execution. It does not establish hardware packet semantics, cache visibility, use of Metal, or WindowServer support.

## Scheduler handoff

The build also links X5Mes with the fixed paired dispatcher. Its last success line records the epoch, adoption mask, scheduler completion count and cursor, read transfers, upload count and uploaded dwords. Only an exact two-queue final state emits that line. No firmware addresses or memory contents are included. The replay checks that a failed transaction never emits a successful receipt.
