#include "led_manager.h"
#include "config.h"

void initLed() {
  pinMode(LED_ONBOARD, OUTPUT);
  digitalWrite(LED_ONBOARD, HIGH); // LED apagado por padrão
}

void ledSucesso() {
  digitalWrite(LED_ONBOARD, LOW); // Acende o LED
  delay(2000); 
  digitalWrite(LED_ONBOARD, HIGH); // Apaga o LED
}

void ledErro() {
  digitalWrite(LED_ONBOARD, LOW); // Acende
  delay(200);
  digitalWrite(LED_ONBOARD, HIGH); // Apaga
  delay(200);
  digitalWrite(LED_ONBOARD, LOW); // Acende
  delay(200);
  digitalWrite(LED_ONBOARD, HIGH); // Apaga
}
