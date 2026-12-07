#include "wifi_manager.h"
#include "config.h"
#include <WiFi.h>

void conectarWiFi() {
  Serial.println();
  Serial.println("====================================");
  Serial.println("CONECTANDO AO WI-FI");
  Serial.println("====================================");

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  int tentativas = 0;
  while (WiFi.status() != WL_CONNECTED && tentativas < 30) {
    delay(500);
    Serial.print(".");
    tentativas++;
  }

  Serial.println();

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("Wi-Fi conectado!");
    Serial.print("SSID: ");
    Serial.println(WIFI_SSID);
    Serial.print("IP do ESP32-C3: ");
    Serial.println(WiFi.localIP());
    Serial.print("MAC do ESP32-C3: ");
    Serial.println(WiFi.macAddress());
  } else {
    Serial.println("ERRO: Não foi possível conectar ao Wi-Fi.");
  }
}

void checkWiFi() {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("Wi-Fi desconectado!");
    conectarWiFi();
  }
}
