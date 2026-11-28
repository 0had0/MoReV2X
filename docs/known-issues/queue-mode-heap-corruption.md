# Known issue: heap corruption on queue-mode (keep_newest=0) traces at load

**Status:** characterized, root instruction not yet isolated. **Pre-existing:** the
stock binary from before `feature/mcm-sl-lcg-scheduling` aborts identically on the
same trace (2/2 runs), so the defect is not introduced by the branch — the branch's
per-LC queue scheduling is what first lets `keep_newest=0` traffic run far enough
to reach it.

## Reproduction

`build/scratch/MCM --trace=<d0.6 keep_newest=0 trace> --simTime=60 --Urban=1
--seed=1 --ChannelBW=10 --SubChannel=12` aborts between 13 and 25 s of simulated
time (SIGTRAP in `_xzm_xzone_malloc_freelist_outlined`, or SIGBUS/SIGSEGV inside
`std::__list` operations). Detection depends on allocator state; with
`-fstack-protector-all` builds it is near-deterministic (3/3 at 13.0-13.2 s).
The same trace with all flows `keep_newest=1` and the `d<=0.4` densities are
clean; 41- and 150-node subsets are clean; every ns-3 scenario test passes.

## Damage signature (from crash reports)

Live `std::list` nodes of several containers (`m_pastTxUnimore`, the RLC UM
header's byte list, `PacketBurst::m_packets`) are found with their 16-byte link
headers overwritten by **valid `SidelinkCommResourcePool::SubframeInfo` values**
(e.g. fault address 0x1_00000008 = frameNo 1, subframeNo 8; 0x7_00000008 =
frameNo 7, subframeNo 8). I.e. the allocator hands a chunk that a list still
references to a new owner that stores frame/subframe pairs into it. The
MallocStackLogging-lite abort ("double free or buffer overrun", refcount
over-release in the uniquing table) and the `PacketBurst::DoDispose` crash
arriving through a `SimpleRefCount::Unref` frame point at a **premature or
duplicated Unref of a `PacketBurst`** (its memory reused, then a stale dispose
walks the reused chunk).

A contributing deviation in this fork: `NistLteSpectrumSignalParametersV2XSlFrame`'s
copy constructor deep-copies the whole packet burst **per receiver**
(`packetBurst = p.packetBurst->Copy ()`), where the parent `SlFrame` class shares
the reference. Under load this multiplies burst/packet allocations by the receiver
count per transmission and dominates the allocation churn in the crash window.

## Tooling results (all on the crashing trace, 60 s)

| Instrument                              | Result |
|-----------------------------------------|--------|
| GuardMalloc (libgmalloc)                | clean (full trace, twice; ~10x wall time) |
| MallocGuardEdges + Scribble + PreScribble | clean |
| MallocCheckHeapStart/Each=5000           | aborts at the freelist take (no independent report) |
| MallocStackLogging lite                  | abort at uniquing-table release ("double free or buffer overrun") |
| AddressSanitizer (Apple clang 17 runtime)| deadlocks at ASan init on this macOS (AsanInitFromRtl recursion during libSystem malloc_init); MallocNanoZone=0 does not help; the llvm-19 toolchain build fails on missing SDK headers |
| Debug profile (asserts enabled)          | clean 60 s, zero asserts |
| `MallocNanoZone=1` (nano allocator)     | aborts 3/3 — not specific to the xzone allocator |

Because every allocator-perturbing instrument leaves the run clean, the corrupting
write interleaves only with the stock allocators' fast paths and no available
runtime on this machine pinpoints the instruction. The exact misbalanced Unref is
scoped to the `Ptr<PacketBurst>` lifecycle: the SL HARQ burst slot
(`m_miSlHarqProcessPacket`), `NistLtePhy::GetPacketBurst` (copy-per-pop +
front-erase), and the per-receiver spectrum-parameter copies listed above.

## Guidance until fixed

- `keep_newest=1` campaigns (all existing scenarios and fingerprints) are
  unaffected: the defect only fires on queue-mode traffic at saturation density.
- Queue-mode studies should treat 60 s probes that *complete* (exit 0) as
  potentially corrupt as well: completion is not proof of absence on stock
  builds. Cross-check metrics between the debug profile (asserts on) and the
  optimized profile; the debug profile has not shown silent corruption.
- Follow-up: fix the refcount misbalance (audit the three `Ptr<PacketBurst>`
  paths above), or reproduce under ASan on Linux, where the runtime initializes.
