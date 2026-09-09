#ifndef CONFIG_H
#define CONFIG_H

#include <Arduino.h>

// ============================================================
// CONFIGURAÇÕES DO WI-FI
// ============================================================
extern const char* WIFI_SSID;
extern const char* WIFI_PASSWORD;

// ============================================================
// CONFIGURAÇÕES DO TELEGRAM E PIN
// ============================================================
extern const char* BOT_TOKEN;
extern const char* ALLOWED_CHAT_ID;

// ============================================================
// CONFIGURAÇÃO DE HARDWARE
// ============================================================
#define LED_ONBOARD 8

// ============================================================
// CONFIGURAÇÃO DO WAKE-ON-LAN
// ============================================================
extern uint8_t PC_MAC[6];
#define WOL_PORT 9

// ============================================================
// CONFIGURAÇÕES DO SSH (WINDOWS)
// ============================================================
extern const char* WINDOWS_HOST;
extern const char* WINDOWS_USER;
extern const char* WINDOWS_PASSWORD;

#endif // CONFIG_H
