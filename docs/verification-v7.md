# V7 verification scope

The regression test uses a hidden Windows desktop, synthetic monitor availability and in-memory preferences. The pre-fix behavior fails the automatic-recovery assertion; V7 passes it. Additional assertions check disable/shutdown cancellation, no preference rewrite on recovery, and animation failure isolation.

Native shader/runtime checks exercise the changed IPC and rendering pipeline. The Dock UI tests validate automatic-retry and animation-degraded messages. Installer extraction is compared against every staged application payload and both prerequisites before delivery.

The existing Dock context-menu test fails at "menu command keeps the original item after list replacement" with both V7 and a separately compiled unmodified official Dock session. This broader menu failure is retained as a known limitation and is not counted among the seven passing focused native tests. The original and V7 use the same test, hidden desktop environment and runtime dependencies for this comparison.

Local boot evidence and installed binary hashes stay in dev-logs/verification-v7 and are not part of the public package or repository commit. The official baseline is 243917a0777ad82d3143ac3e0564cb18d6f923de. The inherited rollback/retry defect is confirmed in that source; exact attribution of the initial cold-start trigger remains limited by V6's generic runtime logging.

No real messages or clipboard contents are used. The cold-boot outcome must be checked after one Windows restart; a warm restart alone does not establish it.
