#include "led_manager.h"
#include "config.h"

// O LED era acionado com delay() (2 s no sucesso), travando o loop e
// atrasando a resposta no Telegram. Agora o padrao e uma maquina de
// estados por millis(), atualizada no loop.
enum class LedModo : uint8_t { Idle, Sucesso, Erro };

static LedModo modo = LedModo::Idle;
static uint8_t passo = 0;
static uint32_t proximoEvento = 0;

void initLed() {
  pinMode(LED_ONBOARD, OUTPUT);
  digitalWrite(LED_ONBOARD, HIGH); // LED apagado por padrão
}

void ledSucesso() {
  modo = LedModo::Sucesso;
  passo = 0;
  digitalWrite(LED_ONBOARD, LOW); // Acende
  proximoEvento = millis() + 2000;
}

void ledErro() {
  modo = LedModo::Erro;
  passo = 1; // O passo 0 (aceso) comeca aqui
  digitalWrite(LED_ONBOARD, LOW);
  proximoEvento = millis() + 200;
}

void atualizarLed() {
  if (modo == LedModo::Idle) {
    return;
  }
  if ((int32_t)(millis() - proximoEvento) < 0) {
    return;
  }

  if (modo == LedModo::Sucesso) {
    digitalWrite(LED_ONBOARD, HIGH);
    modo = LedModo::Idle;
    return;
  }

  // Erro: 3 piscadas de 200 ms (aceso/apagado).
  if (passo >= 6) {
    digitalWrite(LED_ONBOARD, HIGH);
    modo = LedModo::Idle;
    return;
  }

  digitalWrite(LED_ONBOARD, (passo % 2 == 1) ? HIGH : LOW);
  passo++;
  proximoEvento = millis() + 200;
}
