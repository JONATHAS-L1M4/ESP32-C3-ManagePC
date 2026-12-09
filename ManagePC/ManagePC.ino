#include <libssh_esp32.h>
#include <Arduino.h>
#include <WiFi.h>
#include "src/config.h"
#include "src/led_manager.h"
#include "src/wifi_manager.h"
#include "src/wol_manager.h"
#include "src/telegram_manager.h"
#include "src/schedule_manager.h"

void setup() {
  Serial.begin(115200);
  delay(1500);

  initLed();

  Serial.println();
  Serial.println("======================================");
  Serial.println(" ESP32-C3");
  Serial.println(" TELEGRAM + WAKE-ON-LAN");
  Serial.println("======================================");

  // Nao bloqueia: a conexao e acompanhada em checkWiFi().
  conectarWiFi();

  // Carrega o agendamento da NVS e inicia o NTP em segundo plano.
  iniciarAgendamento();

  initWOL();

  Serial.println("Testando LED onboard...");
  ledSucesso();

  Serial.println();
  Serial.println("Sistema pronto!");
}

void loop() {
  atualizarLed();
  checkWiFi();

  static uint32_t ultimoAgendamento = 0;
  uint32_t agora = millis();
  if (agora - ultimoAgendamento >= 1000) {
    ultimoAgendamento = agora;
    verificarAgendamento();
  }

  verificarTelegram();
  delay(1000);
}
