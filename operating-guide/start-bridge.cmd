@echo off
setlocal
cd /d "%~dp0"
set "THOR_LAST_PORT=COM12"
set "THOR_WMS_HOST=127.0.0.1"
set "THOR_WMS_PORT=2323"
if not exist "usb_tcp_bridge.py" (
 echo Place the tested usb_tcp_bridge.py beside this launcher.
 pause
 exit /b 1
)
py usb_tcp_bridge.py --serial "%THOR_LAST_PORT%" --host "%THOR_WMS_HOST%" --port "%THOR_WMS_PORT%"
set "THOR_BRIDGE_RESULT=%ERRORLEVEL%"
echo Bridge stopped. Before a new session, restart all three LoRa boards.
pause
exit /b %THOR_BRIDGE_RESULT%
