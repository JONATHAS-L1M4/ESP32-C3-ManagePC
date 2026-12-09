#ifndef WOL_MANAGER_H
#define WOL_MANAGER_H

#include <Arduino.h>

void initWOL();

// Envia o Magic Packet. Retorna true se ao menos um pacote saiu do socket.
bool enviarWakeOnLan();

#endif // WOL_MANAGER_H
