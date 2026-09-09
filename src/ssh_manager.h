#ifndef SSH_MANAGER_H
#define SSH_MANAGER_H

#include <Arduino.h>

// Envia comando para bloquear o PC Windows
void executarSSHLock();

// Envia comando para desligar o PC Windows
void executarSSHShutdown();

// Envia comando para reiniciar o PC Windows
void executarSSHRestart();

// Envia comando para suspender o PC Windows
void executarSSHSuspend();

// Envia comando para fazer logoff no PC Windows
void executarSSHLogoff();

// Verifica se o PC esta online testando a conexao SSH na porta 22
bool isSSHReady();

#endif // SSH_MANAGER_H
