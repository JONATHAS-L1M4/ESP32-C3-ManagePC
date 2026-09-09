#include <libssh_esp32.h>
#include <Arduino.h>
#include <WiFi.h>
#include "src/config.h"
#include "src/led_manager.h"
#include "src/wifi_manager.h"
#include "src/wol_manager.h"
#include "src/telegram_manager.h"

void setup() {
  Serial.begin(115200);
  delay(1500);

  initLed();

  Serial.println();
  Serial.println("======================================");
  Serial.println(" ESP32-C3");
  Serial.println(" TELEGRAM + WAKE-ON-LAN");
  Serial.println("======================================");

  conectarWiFi();
  initWOL();

  Serial.println("Testando LED onboard...");
  ledSucesso();

  if (WiFi.status() == WL_CONNECTED) {
    enviarTelegram("🟢 ESP32-C3 ONLINE!\n\nTelegram + Wake-on-LAN ativo.\n\nUse /ajuda");
  }

  Serial.println();
  Serial.println("Sistema pronto!");
}

void loop() {
  checkWiFi();
  verificarTelegram();
  delay(1000);
}
