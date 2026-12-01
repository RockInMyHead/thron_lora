# v2 source update — rebuild required

The prior EXE displayed IOException on Thor. That screenshot does not identify whether open, configuration, read or write failed.

Changes:
- Replace managed System.IO.Ports with WinCeSerial.cs using coredll CreateFileW (COM2:), GetCommState, SetCommState, SetCommTimeouts, ReadFile, WriteFile.
- 115200 8N1, binary, no CTS/DSR/XON/XOFF flow control. DTR/RTS enabled, not handshaking.
- Nonblocking read timeout pattern, no BytesToRead dependency.
- Errors identify the API and Win32 error code; append full exception to ThorVT100-errors.log beside EXE if writable.
- DrawLine integer arguments match Compact Framework API.
- build.ps1 includes WinCeSerial.cs and uses CLR2 compiler (2.0 or 3.5), CF-only references.

This is not a proved fix until built and exercised on Thor. No EXE is included. Screen.cs/CoreTests.cs are unchanged; prior reported PASS264 does not validate the new native serial backend.

Windows build:

    powershell -ExecutionPolicy Bypass -File .\build.ps1 -CfRef .\cf2-refs

Use actual folder containing the four reference DLLs. Check CLR v2.0.50727 and CF token 969db8053d3322ac before copying EXE to flash. Close old clients completely before Connect.

Acceptance: Connect remains active; known CP1251 bytes render as ПРИВЕТ; 101 reaches WMS; arrow/function-key bytes match VT100; cursor positioning and scrolling render correctly. If failure, collect exact on-screen API/error and errors.log. Never reflash radio to work around this client error.
