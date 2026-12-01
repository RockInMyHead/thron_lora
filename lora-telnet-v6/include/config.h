#pragma once
#include <stdint.h>

// Set true ONLY after entering the real, authorized test network addresses.
constexpr bool WMS_CONFIGURED = false;
constexpr uint8_t WMS_IP[4] = {192, 0, 2, 10};
constexpr uint16_t WMS_PORT = 23;
constexpr uint8_t LOCAL_IP[4] = {192, 0, 2, 20};
constexpr uint8_t GATEWAY_IP[4] = {192, 0, 2, 1};
constexpr uint8_t NETMASK[4] = {255, 255, 255, 0};
constexpr uint8_t DNS_IP[4] = {192, 0, 2, 1};
constexpr uint8_t LOCAL_MAC[6] = {0x02, 0x54, 0x48, 0x4f, 0x52, 0x01};

// Heltec WiFi LoRa 32 V3 / V3.2. Separate SPI controller for W5500.
constexpr int ETH_SCK = 4;
constexpr int ETH_MISO = 5;
constexpr int ETH_MOSI = 6;
constexpr int ETH_CS = 7;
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
