# Lume Clipboard and WeChat Preview V2

Personal Windows x64 build, 2026-12-01. Based on upstream commit 243917a0777ad82d3143ac3e0564cb18d6f923de and the supplied Clipboard Preview V1 patch. Preserve AGPL-3.0 and all upstream notices.

## Usage

- Expand the island and open clipboard history. Hover a row for about 275 ms to see its details. Images are decoded from the stored original, scaled proportionally to a larger popup; text and paths support scrolling.
- In Lume's island notification settings, turn on WeChat alerts and Show message preview. Keep WeChat notifications and notification details enabled.
- Windows notification text is used when existing notification-listener access permits it. For the current WeChat 4 desktop interface, the compatibility path reads session-list summaries on a background thread and requires a recent WeChat attention event. It does not read chat databases, message history or process memory. Summaries may already be shortened by WeChat.
- If WeChat does not expose a readable summary, the content-free application alert remains available. Older WeChat versions and hidden/minimized accessibility trees need real-message acceptance on the user's setup.

## Verification and delivery

Native regression evidence and final build hashes are recorded in dev-logs and the delivery folder. The initial V1 source ZIP did not contain a built installer. This build is unsigned and keeps the upstream installation identity/path and data behavior. No official signing credentials or trusted notification-identity MSIX were supplied.

The upstream large-history deletion regression also fails with the unmodified upstream island window on this host. This pre-existing issue is outside the two requested preview features.

The broad Quick packaging acceptance workflow stopped at its interface-scale-window test (visible control counts at different scales). That failure is not yet classified as pre-existing; subsequent broad probes are incomplete. The user chose to receive the installer first and test real messages independently. The eight focused native cases and fourteen UI cases passed.

Music runtime reused from the local installation was verified against all 5,664 payload files, 404 package records, the descriptor and 130 corresponding source records. Wallpaper runtime matches the pinned upstream hashes. This is a personal local-use build under the upstream validation packaging policy.
