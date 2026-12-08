#ifndef LED_MANAGER_H
#define LED_MANAGER_H

#include <Arduino.h>

void initLed();
void ledSucesso();
void ledErro();

// Atualiza o estado do LED sem bloquear (chamar no loop).
void atualizarLed();

#endif // LED_MANAGER_H
