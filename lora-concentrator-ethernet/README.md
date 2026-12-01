# Ethernet-capable host concentrator — single-channel v6 carrier

LAST remains USB-connected. A Windows/Linux host provides the Ethernet connection to WMS. No W5500 is required for this variant. No wireless hop between Thor and INPUT is used.

The v6 radio firmware still carries ONE logical terminal across INPUT(0), RETRANS(1), LAST(3). This package does NOT multiplex several forklifts through that one radio channel. Multiple sessions with distinct source IPs require terminal IDs, independent session queues, and USB/radio multiplexing in a future protocol revision. Do not present this package as full multi-terminal compliance.

## Launch
Compatible with deployed LAST v6 and the old USB framing. Telnet runs on LAST; the host forwards unmodified TCP bytes.

On WMS test host (existing test server, 2323):

    py usb_tcp_bridge.py --serial COM12 --host 127.0.0.1 --port 2323

On concentrator host with customer-provisioned Ethernet source address:

    py usb_tcp_bridge.py --serial COM12 --host WMS_ADDRESS --port 23 --source-ip ALLOCATED_SOURCE_IP

Replace placeholders with real authorized network settings. The source address must already be assigned to the concentrator host. This script does not change adapter/IP configuration or firewall rules. It binds the TCP socket before connecting and prints local/remote endpoints. The actual WMS logs must show that same source IP; NAT can alter it. If the concentrator and test WMS are on the same host using 127.0.0.1, Ethernet is NOT physically exercised.

For real Ethernet validation, connect the concentrator and WMS over their wired LAN, disable unintended WiFi route usage for this test or verify the chosen route with the network administrator. Obtain allocated unique IPs and subnet/gateway details before configuring them. Do not invent IPs or reuse occupied addresses.

Stop old bridge before launching the new one. Restart all three boards between sessions; old pending operator bytes must never replay into a new WMS login. This keeps the existing fail-closed behavior; it is not an automatic session recovery implementation.

## Verified here
`python -B -m unittest discover -s tests -v`: nine tests passed on macOS, including real TCP and pseudo-serial bridge integration. Explicit source binding tested with assigned loopback 127.0.0.1; distinct customer LAN IPs and Windows COM12 remain physical acceptance checks, not claimed results.
