#include "config.h"

// Define the global variables declared in config.h
const char* WIFI_SSID     = "";
const char* WIFI_PASSWORD = "";

const char* BOT_TOKEN = "";
const char* ALLOWED_CHAT_ID = "";

uint8_t PC_MAC[] = {
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};

// Dados de acesso ao PC via SSH
const char* WINDOWS_HOST = ""; // IP do PC descoberto via ipconfig
const char* WINDOWS_USER = "";     // Substitua pelo seu usuário do Windows
const char* WINDOWS_PASSWORD = "";   // Substitua pela sua senha do Windows
