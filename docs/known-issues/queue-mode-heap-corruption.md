# Resolved: queue-mode "heap corruption" was a pre-clamp defect shadowed by a stale library

**Status: RESOLVED by commit 5b9015a0** (the PDB window clamp). This note corrects
an earlier mischaracterization that is preserved below only as a cautionary record.

## The real story (verified by isolated review, UUID forensics)

1. **The bug:** the negotiation TERMINATION/CANCELLATION legs carry a 500 ms PDB.
   Before 5b9015a0, `NrV2XUeMac::V2XSelectResources` asserted `pdb < m_maxPDB`
   (110 ms). In the optimized profile the assert is compiled out, so the 500 ms
   PDB flowed through window/sensing math bounded at 110 ms and produced
   out-of-bounds writes. The damage signature in the crash reports is exactly
   this: valid `SidelinkCommResourcePool::SubframeInfo` pairs (fault addresses
   0x1_00000008 = frameNo 1 / subframeNo 8, 0x7_00000008 = frameNo 7 /
   subframeNo 8) stamped over the 16-byte link headers of adjacent heap list
   nodes (`m_pastTxUnimore`, the RLC UM header byte list, `PacketBurst::m_packets`).
   Downstream that surfaced as malloc freelist aborts (both the xzone and nano
   allocators), SIGBUS in list unlinks, and MallocStackLogging-lite refcount
   over-release alerts ("double free or buffer overrun").
2. **The fix:** 5b9015a0 clamps the selection/preemption/re-evaluation window PDB
   to `m_maxPDB - 1` at all three sites. With the clamp actually loaded, the
   flagship 60 s d0.6/10 MHz queue-mode probe passes 3/3 (reviewer 2/2 + the
   canonical `build/optimized` binary): exit 0, MacDropLog = 56 `pdb-expired`
   only, 5.6 % session success, air latency mean 184.00 ms — byte-identical to
   the debug-profile reference.
3. **Why the fix kept "not working":** `.env` exports
   `DYLD_LIBRARY_PATH=$MOREV2X_BUILD` (`build/optimized`). dyld resolves that
   directory **before** the binaries' absolute install names, so every
   optimized-profile probe built into `build/` after 01:37 silently loaded the
   stale pre-clamp `libns3.22-MoReV2X-optimized.dylib` (UUID 83632583-…) from
   `build/optimized`. Roughly ten crash reports across two debugging sessions —
   including the isolated reviewer's own reproductions — executed that stale
   library; the committed code had never actually run in those probes. The
   debug profile was unaffected (its `*-debug.dylib` names do not exist in
   `build/optimized`), which is why all debug runs were clean. The stale dylib
   has been purged (both `build/` and `build/optimized` rebuilt from the branch)
   and the campaign driver now refuses to run with a mismatched binary/library
   pair (see `tools/mcm/run_campaign.py`).

## Lessons recorded

- **Trust the UUID, not the build log.** A fresh binary with shadowed dylibs
  runs old code. Any future "impossible" crash reproduction matrix on this
  project should start with `DYLD_PRINT_LIBRARIES` or the campaign guard.
- **Asserts are load-bearing.** A `NS_ASSERT` that a configuration can violate
  is not a guard in the optimized profile: clamp (or handle) instead, as
  5b9015a0 does.
- The instrument matrix from the debugging sessions (GuardMalloc clean,
  MallocGuardEdges clean, MallocStackLogging abort at the freelist, ASAN
  runtime deadlocks at init on this macOS/clang combination) characterized the
  *pre-clamp* bug and the stale-library ghost, not the committed code. It is
  archived in the git history of this file for reference.
- Data note: optimized-profile MCM results produced between the 01:37 stale
  build and the purge should be re-checked against which library actually
  loaded. All campaign results produced before 01:37 (and every debug-profile
  result) used consistent binaries and libraries and stand.

## Remaining follow-ups (non-blocking, from the isolated review)

- `NistLteRlcUm::DoReportBufferNistStatus` has a dead `r.isNewV2X = true;` line
  immediately overwritten by the head-change assignment.
- `servedBytes` in the MAC post-service accounting double-counts the +35 B
  header allowance (over-subtracts ~5 B until the next BSR; harmless at current
  payload sizes).
- The RLC SN still increments per blind-retx slot, so the K slots of a grant
  carry equal payloads under different SNs (VaN3Twin convention, not full
  same-TB bit-identity).
- The RCS path still sizes its grant from the aggregate queue.
- Queue-mode full-buffer drops are not logged to MacDropLog.
