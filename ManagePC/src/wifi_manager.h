#ifndef WIFI_MANAGER_H
#define WIFI_MANAGER_H

#include <Arduino.h>

// Inicia a conexao Wi-Fi sem bloquear o loop.
void conectarWiFi();

// Maquina de estados nao bloqueante: reconecta no maximo 1x a cada 6s.
void checkWiFi();

// Estado atual da conexao.
bool wifiEstaConectado();

// Total de tentativas de reconexao desde o boot.
uint32_t wifiTentativas();

// Segundos offline no ciclo atual (0 quando conectado).
uint32_t wifiSegundosOffline();

#endif // WIFI_MANAGER_H
