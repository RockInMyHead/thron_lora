# ThorVT100 — prototype client source, not yet device-validated

Target: Honeywell Thor VM1, Windows CE 6 x86, .NET Compact Framework 2.0.
Existing Terminal CE remains unchanged. No new EXE is included: this Mac lacks a C# compiler and Compact Framework reference assemblies.

## Implemented
- COM2, 115200, 8N1, no hardware/software handshake.
- Explicit CP1251 byte/Unicode table; no dependency on device locale/code-page availability.
- 80x24 grid, CR/LF/BS/TAB, wrap, scrolling region, cursor movement/position, erase display/line, save/restore cursor, bold/inverse, cursor visibility, application arrow keys.
- VT100 DA and DSR replies on serial; arrows and F1–F10 on focused terminal grid.
- Bottom input sends CP1251 + CR; local echo disabled. Tap grid for direct character input.
- No Telnet parser here: LAST performs Telnet. Client sees only application bytes.

## Scope / limitations
This is a VT100 subset, not conformance-certified. DEC special graphics, color, alternate screen, configurable tabs and printer control are not implemented. Scanner COM1 integration and Thor key handling require hardware tests. Font size/layout and Cyrillic rendering require visual checks on the Thor. Rate display is bytes per 20 UI ticks, NOT a calibrated radio throughput measurement. A blocking serial write can pause UI for up to its 500ms timeout. No automatic reconnect/replay.

## Build on Windows (DeepSeek handoff)
1. Use Windows CE .NET Compact Framework 2.0 reference assemblies, not desktop framework assemblies. Find/install the licensed SDK if absent. Folder must contain mscorlib.dll, System.dll, System.Drawing.dll, System.Windows.Forms.dll.
2. Run `powershell -ExecutionPolicy Bypass -File .\build.ps1 -CfRef 'PATH_TO_CF2_REFERENCES'`.
3. Fix compiler/API incompatibilities if any; do not claim success until build passes. Do not substitute desktop references for the device build.
4. Test core on desktop separately: `csc /out:CoreTests.exe Screen.cs CoreTests.cs`; run CoreTests.exe, expected PASS 264 checks.
5. Inspect EXE references to confirm Compact Framework versions. Copy ThorVT100.exe to flash. No installer or change to existing startup is needed.

## First physical test
- Disconnect/exit Terminal CE to free COM2. Keep current radio firmware RX33/TX34, 115200.
- Ensure server emits CP1251 consistently. Keep Telnet enabled on LAST.
- Start ThorVT100.exe on Thor and tap Connect.
- First send a plain `TEST ПРИВЕТ 12345` in CP1251 (hex CF D0 C8 C2 C5 D2 for ПРИВЕТ).
- Then server sends ESC[2J ESC[H followed by text, cursor positioning ESC[3;5H, and erase-line ESC[K. Check cursor/layout with a photo.
- Test 101 login, menu, arrows/F-keys and a barcode. Ensure replies are delivered to the correct field.
- On failure close new client and reopen original Terminal CE. Do not change LoRa or reflash for a client error.

Raw serial client does not add per-terminal session IDs, unique source IPs, Ethernet or 20-terminal support. Those remain concentrator/protocol work.
