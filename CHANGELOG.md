# Changelog

## 1.0.1 — 2026-12-07

- Fix reopening the game after Exit while the Android process remains alive.
- Release native session mappings, file handles and pending commands on exit without deleting saved progress.
- Make repeated shutdown and activity cleanup safe.
- Always start in ORIG display mode; FULL applies to the current session only.

## 1.0.0 — 2026-12-07

Initial Android release.

- Original PXO4 executable with LG WISE platform integration.
- Original menus, tutorials and game sequences in English.
- Touch input, MIDI/WAV playback and vibration.
- 50 ms WISE timer with monotonic timing and background pause.
- Private local saves and persistent FULL / ORIG display settings.
- Original Music World launcher artwork.
- Build scripts and technical documentation.

Requires Android 6.0+ and 32-bit ARM application support. The APK is debug-signed for direct installation.
