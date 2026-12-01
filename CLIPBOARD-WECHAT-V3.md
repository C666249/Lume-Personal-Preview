# Lume personal build V3

Based on the V2 personal build and official commit 243917a0777ad82d3143ac3e0564cb18d6f923de.

## Changes

- Compact notification headings and bodies fold line breaks and repeated whitespace into one space before measuring and painting. Full stored/detail text remains unchanged. The unread-count-plus-short-summary case now stays on one line instead of clipping the second line.
- Added the fourth native island page, Applications. It expands as a regular rectangular panel with a paged icon grid and collection navigation. Items reuse the Dock launchpad inventory and additionally include running applications. Opening the page does not launch an app; clicking an app focuses its existing window or launches it.
- The page works independently of Dock visibility and uses the existing bounded asynchronous icon cache. No user app preferences or installed application data are modified by opening it.

## Upgrade

The installer keeps the official AppId. Quit the original Lume, optionally back up its Data folder, run the V3 installer and keep the original installation directory. For the current host that directory is D:/应用/lume. The installer shuts down only Lume processes in the selected directory and preserves Data/Wallpapers. Running separate installations simultaneously may conflict over hooks/hotkeys, so use an in-place upgrade.

## Verification and limits

Eleven focused native tests passed, including pixel equality of multiline vs flattened compact notifications at all three island sizes; the fourth-page grid, collections, paging and launch callback; and retained WeChat/clipboard behavior. Synthetic rendered frames are retained in dev-logs/verification-v3/frames.

V2's broad interface-scale test did not pass and has not been classified as pre-existing; this build does not claim that full acceptance suite passed. The separately proven upstream large-history deletion failure remains outside the requested changes. Real incoming-message and application inventory behavior still require user acceptance on each computer. The package is unsigned and for personal local use under the original licenses.
