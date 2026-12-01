# LAST LoRa v6 with direct W5500 Ethernet

Bench build 2026-11-30. Compiled successfully, native wire/Telnet tests passed.
Flashed on LAST; W5500 and LoRa initialization confirmed. End-to-end Thor acceptance pending.

Based on lora-telnet-v6, same radio protocol and parameters, one logical Thor only.
Uses W5500 SPI SCK4 MISO5 MOSI6 CS7, reset GPIO1; INT2 unused.
Added hardware reset sequence before Ethernet initialization.
Telnet remains on LAST. USB is diagnostic/programming only, no USB bridge needed.

Current config is for direct-cable bench only:
- LAST 169.254.5.118/16
- test server on Mac 169.254.5.117:2323
- no gateway/DNS
Verify Mac address before starting; it can disappear temporarily on link reset.
Customer deployment requires allocated LAN addresses and actual WMS address/port (typically23).
Do not use these link-local bench settings for a remote virtual WMS.

Build: pio run -d outputs/lora-telnet-ethernet -e concentrator
App firmware/last-ethernet-direct-test.bin goes at 0x10000 with existing compatible partition/bootloader.
Full rollback backup: ../backups/ethernet-2026-11-30/last-before-diagnostic.bin at0.

Test server (not WMS): python3 tools/ethernet_test_server.py
It binds ONLY to the direct Ethernet address, negotiates Telnet, sends VT100 clear/home and CP1251 text,
and logs received terminal lines. Stop with Ctrl-C.
Restart all three radio nodes between sessions; connection loss intentionally halts the session.
Unique source IPs for multiple forklifts and multi-terminal multiplexing are NOT implemented.

Physical result already verified in ../w5500-diagnostic/: W5500 detection, link100Mb/s, CP1251 byte echo over Ethernet.
That diagnostic did not exercise LoRa or Telnet.

USB diagnostic command before the first TCP connection: WMS <IPv4> followed by LF.
Changes server address in RAM only, port remains configured in config.h.
Active or ended sessions reject address changes; reboot required. Not persistent customer configuration.
