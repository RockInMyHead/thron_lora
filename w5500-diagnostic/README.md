# LAST W5500 diagnostic

Standalone hardware diagnostic, not the working LoRa/Telnet application.
Radio stays deselected and does not transmit. No WMS connection is attempted.

User-reported wiring: SCK4 MISO5 MOSI6 CS7 RST1 INT2 (not used).
Actual VCC wiring has not yet been established. Do not change supply voltage based on this diagnostic.

Boot performs a reset on GPIO1 and checks W5500 over SPI.
With Ethernet link present it requests DHCP, retrying if unavailable.
A missing DHCP lease does not by itself indicate faulty hardware.
Serial output: 115200 baud; OLED mirrors detection/link/IP.

Build: pio run -d outputs/w5500-diagnostic
App image: .pio/build/diagnostic/firmware.bin at 0x10000.
Original full flash backup is stored separately before flashing.

This test does not exercise LoRa, Telnet, WMS, or multi-terminal IP handling.

## Direct-cable diagnostic v2 deployed 2026-11-30
Current main.cpp uses a temporary static link-local address 169.254.5.118/16.
Mac en6 self-assigned 169.254.5.117/16. No host network settings were changed.
TCP port2323 is a byte echo server, NOT Telnet or WMS. DHCP variant retained in src/main.cpp.dhcp-backup.
Physical TCP test passed: 27-byte CP1251 TEST ETHERNET ПРИВЕТ 12345 plus CRLF returned byte-for-byte; single sample RTT 8.8ms.
This measures the direct Ethernet echo only, not LoRa latency or throughput.
Result: direct-ethernet-test.json.
