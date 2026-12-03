# Dock startup recovery V7

V7 fixes a first-start failure that previously left an enabled Dock stopped until the user toggled its setting.

- Preserve the saved enabled setting and retry initialization after 1, 2, 4, 8, 15 and then 30 seconds. Only one retry timer is active; explicit disable and shutdown cancel it.
- Keep a successfully rendered Dock visible when its optional animation host fails. Retry animations independently without rewriting the selected effect.
- Record the startup substage, Win32 error, animation host architecture, renderer stage/HRESULT and readiness wait time in the existing local Diagnostics/lume.log. Technical events contain no chat or clipboard content.
- Use versioned v3 animation IPC consistently across the shell, both hosts and both hook DLLs. The installer replaces them as a set.
- The update source remains C666249/Lume-Personal-Preview. Numeric application version: 1.1.5.7.

## Investigation

Compared against official HloongDev/Lumedesktop main at 243917a0777ad82d3143ac3e0564cb18d6f923de. Its Dock restore rollback already disables the runtime and destroys its polling helper after a transient initialization failure. Our V4–V6 changes did not introduce that policy. They do change the animation shader and effect selection, so a contribution to cold-start timing cannot be ruled out without a controlled cold-boot comparison.

The affected computer's shell, glass library, both hosts and both hook DLLs match the V6 installer hashes. Its sole shell process and logon task use the same installation. No evidence of mixed original/personal files was found in these components.

Saved boot diagnostics show the shell starting before Explorer's desktop exists, Dock material initialization succeeding, and Dock subsequently reporting runtime failure. The old log does not identify which animation/initialization substage failed. V7 adds those details for the next occurrence; it cannot reconstruct missing historical error codes.

## Verification limits

An isolated desktop reproduces the old failure and verifies recovery when a display becomes available, cancellation after disable/shutdown, and continued Dock display with a missing animation host. Focused UI and native test results are recorded with the delivered verification receipt. A normal app restart is distinct from cold Windows sign-in; final cold-boot confirmation requires restarting Windows once with V7 installed. Existing upstream full-suite limitations remain; full acceptance is not claimed.
