# Ethernet to VPS test forwarding

Temporary bench topology:
Thor COM2 -> INPUT N0 -> LoRa -> RETRANS N1 -> LoRa -> LAST N3 + W5500
-> Ethernet cable -> Mac TCP forwarder -> Internet -> VPS WMS simulator.

VPS: 192.0.2.10 TCP23, Ubuntu22.04, user1, lora-wms-test.service.
LAST: 169.254.5.118/16, connects to Mac 169.254.68.86 TCP2323.
Mac listens only on that direct Ethernet address. This address may change when the USB Ethernet adapter is reattached.
Allowed local sources: LAST and the Mac Ethernet address (for diagnostics).
No Internet Sharing, host forwarding/NAT, radio firmware change or USB-TCP bridge is used.
Telnet IAC processing is still on LAST, with raw TCP bytes forwarded by Mac.

Start from project root:
python3 outputs/ethernet-vps-forwarder/forwarder.py --listen 169.254.68.86 --port 2323 --target-host 192.0.2.10 --target-port 23 --allow 169.254.5.118 --allow 169.254.68.86 --log outputs/ethernet-vps-forwarder/live.log

The process must stay running. Ctrl-C stops it; the firmware then fails closed and needs restart.
USB command WMS <Mac Ethernet IPv4> before session start selects the target in RAM.
Restart all three radio nodes before a fresh operator session; no replay/reconnect is implemented.

Validation:
- Two local automated TCP tests passed: all256 byte values with half-close/final response and peer rejection.
- Physical Mac listener -> VPS23 -> CP1251 reply passed with marker VPS_ROUTE_2133.
- This check alone does not establish that the marker came from Thor. Await the user-sent Thor marker and VPS log confirmation.
- Direct Internet routing from LAST without Mac remains untested.

Server is an explicit WMS simulator, not customer WMS. Existing VPS applications were not altered.
SSH private key is in the protected local work/vps-access directory and is not included in this package.
