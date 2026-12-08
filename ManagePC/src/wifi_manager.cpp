#include "wifi_manager.h"
#include "config.h"
#include "telegram_manager.h"
#include <WiFi.h>

// 1 tentativa a cada 6s = no maximo 10 tentativas por minuto.
static const uint32_t INTERVALO_TENTATIVA_MS = 6000;

static bool conectadoAnterior = false;
static bool primeiraConexao = true;
static uint32_t totalTentativas = 0;
static uint32_t ultimaTentativa = 0;
static uint32_t inicioOffline = 0;
static uint32_t ultimoLogOffline = 0;
static bool offlineRegistrado = false;

void conectarWiFi() {
  Serial.println();
  Serial.println("====================================");
  Serial.println("CONECTANDO AO WI-FI (nao bloqueante)");
  Serial.println("====================================");

  WiFi.mode(WIFI_STA);
  WiFi.persistent(false);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  ultimaTentativa = millis();
  inicioOffline = millis();
  ultimoLogOffline = millis();
  offlineRegistrado = false;
}

bool wifiEstaConectado() {
  return WiFi.status() == WL_CONNECTED;
}

uint32_t wifiTentativas() {
  return totalTentativas;
}

uint32_t wifiSegundosOffline() {
  if (wifiEstaConectado()) {
    return 0;
  }
  return (millis() - inicioOffline) / 1000;
}

static void registrarConexao() {
  Serial.println();
  Serial.println("Wi-Fi conectado!");
  Serial.print("SSID: ");
  Serial.println(WIFI_SSID);
  Serial.print("IP do ESP32-C3: ");
  Serial.println(WiFi.localIP());
  Serial.print("MAC do ESP32-C3: ");
  Serial.println(WiFi.macAddress());

  if (primeiraConexao) {
    primeiraConexao = false;
    // Aviso de boot: substitui a mensagem antiga enviada no setup.
    enviarTelegram("⚡ ESP32-C3 ONLINE!\n\nTelegram + Wake-on-LAN ativo.\n\nIP: " + WiFi.localIP().toString() + "\n\nUse /ajuda");
  } else {
    enviarTelegram("📶 Wi-Fi reconectado!\n\nIP: " + WiFi.localIP().toString());
  }
}

void checkWiFi() {
  if (wifiEstaConectado()) {
    if (!conectadoAnterior) {
      conectadoAnterior = true;
      offlineRegistrado = false;
      registrarConexao();
    }
    return;
  }

  // Acabou de cair: marca o inicio do periodo offline.
  if (conectadoAnterior || !offlineRegistrado) {
    conectadoAnterior = false;
    offlineRegistrado = true;
    inicioOffline = millis();
    ultimoLogOffline = millis();
    Serial.println();
    Serial.println("Wi-Fi desconectado! Tentando reconectar...");
  }

  uint32_t agora = millis();

  // Log periodico do tempo offline, sem tentar conectar.
  if (agora - ultimoLogOffline >= 30000) {
    ultimoLogOffline = agora;
    Serial.print("Wi-Fi offline ha ");
    Serial.print(wifiSegundosOffline());
    Serial.println(" s");
  }

  if (agora - ultimaTentativa >= INTERVALO_TENTATIVA_MS) {
    ultimaTentativa = agora;
    totalTentativas++;

    Serial.print("Tentativa de reconexao Wi-Fi #");
    Serial.print(totalTentativas);
    Serial.print(" (offline ha ");
    Serial.print(wifiSegundosOffline());
    Serial.println(" s)");

    WiFi.disconnect();
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  }
}
