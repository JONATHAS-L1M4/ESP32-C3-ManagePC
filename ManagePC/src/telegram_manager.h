#ifndef TELEGRAM_MANAGER_H
#define TELEGRAM_MANAGER_H

#include <Arduino.h>

bool enviarTelegram(String mensagem, String botoes = "");
void verificarTelegram();

#endif // TELEGRAM_MANAGER_H
