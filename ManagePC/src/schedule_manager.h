#ifndef SCHEDULE_MANAGER_H
#define SCHEDULE_MANAGER_H

#include <Arduino.h>

// Carrega os agendamentos (ligar e desligar) da NVS e inicia o NTP (sem bloquear).
void iniciarAgendamento();

// Deve ser chamado no loop (1x por segundo): dispara WOL/desligamento no horario.
void verificarAgendamento();

// ---- Agendamento de LIGAR (Wake-on-LAN) ----
bool agendamentoAtivo();
uint8_t agendamentoHora();
uint8_t agendamentoMinuto();

// Valida e salva um novo horario, ja ativando o agendamento.
bool definirAgendamento(uint8_t hora, uint8_t minuto);
void ativarAgendamento(bool ativo);

// Diagnostico para o /status.
String ultimoDisparoLigarFormatado();   // "nunca" ou "AAAA-MM-DD HH:MM"
String proximoDisparoLigarFormatado();  // "hoje as HH:MM" / "amanha as HH:MM"

// ---- Agendamento de DESLIGAR (SSH) ----
bool agendamentoDesligarAtivo();
uint8_t agendamentoDesligarHora();
uint8_t agendamentoDesligarMinuto();

bool definirAgendamentoDesligar(uint8_t hora, uint8_t minuto);
void ativarAgendamentoDesligar(bool ativo);

// Hora atual via NTP no formato HH:MM (ou "--:--" se ainda sem sync).
String horaAtualFormatada();
bool horaValida();

// "sincronizado" quando o NTP ja entregou a hora; "aguardando" ate la.
String ntpStatus();

#endif // SCHEDULE_MANAGER_H
