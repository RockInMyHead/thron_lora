#pragma once
#include <stdint.h>

// Direct-cable BENCH configuration only. Replace with customer-assigned LAN settings before deployment.
constexpr bool WMS_CONFIGURED = true;
constexpr uint8_t WMS_IP[4] = {169, 254, 5, 117};
constexpr uint16_t WMS_PORT = 2323;
constexpr uint8_t LOCAL_IP[4] = {169, 254, 5, 118};
constexpr uint8_t GATEWAY_IP[4] = {0, 0, 0, 0};
constexpr uint8_t NETMASK[4] = {255, 255, 0, 0};
constexpr uint8_t DNS_IP[4] = {0, 0, 0, 0};
constexpr uint8_t LOCAL_MAC[6] = {0x02, 0x54, 0x48, 0x4f, 0x52, 0x01};

// Heltec WiFi LoRa 32 V3 / V3.2. Separate SPI controller for W5500.
constexpr int ETH_SCK = 4;
constexpr int ETH_MISO = 5;
constexpr int ETH_MOSI = 6;
constexpr int ETH_CS = 7;
constexpr int ETH_RST = 1;
constexpr int UART_RX = 33;
constexpr int UART_TX = 34;
#ifndef UART_BAUD_OVERRIDE
#define UART_BAUD_OVERRIDE 9600
#endif
constexpr uint32_t UART_BAUD = UART_BAUD_OVERRIDE;
constexpr float RADIO_MHZ = 868.1f;
constexpr float RADIO_BW_KHZ = 500.0f;
constexpr uint8_t RADIO_SF = 5;
constexpr uint16_t RADIO_PREAMBLE = 12;
constexpr int8_t RADIO_DBM = -9;
constexpr uint16_t TERM_COLUMNS = 80;
constexpr uint16_t TERM_ROWS = 24;
