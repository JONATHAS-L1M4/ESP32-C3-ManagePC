#ifndef SCHEDULE_MANAGER_H
#define SCHEDULE_MANAGER_H

#include <Arduino.h>

// Carrega o agendamento da NVS e inicia o NTP (sem bloquear).
void iniciarAgendamento();

// Deve ser chamado no loop (1x por segundo): dispara o WOL no horario.
void verificarAgendamento();

bool agendamentoAtivo();
uint8_t agendamentoHora();
uint8_t agendamentoMinuto();

// Valida e salva um novo horario, ja ativando o agendamento.
bool definirAgendamento(uint8_t hora, uint8_t minuto);
void ativarAgendamento(bool ativo);

// Hora atual via NTP no formato HH:MM (ou "--:--" se ainda sem sync).
String horaAtualFormatada();
bool horaValida();

// "sincronizado" quando o NTP ja entregou a hora; "aguardando" ate la.
String ntpStatus();

#endif // SCHEDULE_MANAGER_H
