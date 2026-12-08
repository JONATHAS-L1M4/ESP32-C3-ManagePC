#include "schedule_manager.h"
#include "telegram_manager.h"
#include "wol_manager.h"
#include <Preferences.h>
#include <WiFi.h>
#include <time.h>

// ============================================================
// AGENDAMENTO DE LIGAR O PC
// Persistencia em NVS (namespace "managepc") e disparo via NTP.
// ============================================================

static const char* NVS_NAMESPACE = "managepc";
static const char* CHAVE_ATIVO  = "agOn";
static const char* CHAVE_HORA   = "agHora";
static const char* CHAVE_MINUTO = "agMin";
static const char* CHAVE_ULTIMO = "agLast";

// Default: 07:00 desativado.
static bool ativo = false;
static uint8_t hora = 7;
static uint8_t minuto = 0;
static char ultimoDisparo[20] = "";

static Preferences prefs;
static bool prefsAbertas = false;
static uint32_t ultimaTentativaNTP = 0;

// Se a placa ligou antes do roteador, o primeiro configTzTime pode ter
// falhado sem DNS. Reconfigura o SNTP quando o Wi-Fi voltar.
static void garantirNTP() {
  if (horaValida() || WiFi.status() != WL_CONNECTED) {
    return;
  }
  uint32_t agora = millis();
  if (ultimaTentativaNTP != 0 && agora - ultimaTentativaNTP < 60000) {
    return;
  }
  ultimaTentativaNTP = agora;
  Serial.println("NTP sem hora valida; reiniciando sincronizacao...");
  configTzTime("America/Sao_Paulo", "a.st1.ntp.br", "b.st1.ntp.br", "pool.ntp.org");
}

static void abrirPrefs() {
  if (!prefsAbertas) {
    prefs.begin(NVS_NAMESPACE, false);
    prefsAbertas = true;
  }
}

void iniciarAgendamento() {
  abrirPrefs();
  ativo  = prefs.getBool(CHAVE_ATIVO, false);
  hora   = prefs.getUChar(CHAVE_HORA, 7);
  minuto = prefs.getUChar(CHAVE_MINUTO, 0);

  String ultimo = prefs.getString(CHAVE_ULTIMO, "");
  ultimo.toCharArray(ultimoDisparo, sizeof(ultimoDisparo));

  if (hora > 23) hora = 7;
  if (minuto > 59) minuto = 0;

  Serial.println();
  Serial.println("====================================");
  Serial.print("Agendamento: ");
  Serial.print(ativo ? "ATIVO" : "INATIVO");
  Serial.print(" as ");
  Serial.print(hora < 10 ? "0" : "");
  Serial.print(hora);
  Serial.print(":");
  Serial.print(minuto < 10 ? "0" : "");
  Serial.println(minuto);
  Serial.println("Sincronizando hora via NTP (em segundo plano)...");

  // configTzTime nao bloqueia: o sync acontece em background.
  // Horario e UTC; o fuso converte para Brasilia (UTC-3, sem horario de verao).
  configTzTime("America/Sao_Paulo", "a.st1.ntp.br", "b.st1.ntp.br", "pool.ntp.org");
}

bool horaValida() {
  return time(nullptr) > 1600000000;
}

static bool obterHoraLocal(struct tm& info) {
  time_t agora = time(nullptr);
  if (agora <= 1600000000) {
    return false;
  }
  localtime_r(&agora, &info);
  return true;
}

String horaAtualFormatada() {
  struct tm info;
  if (!obterHoraLocal(info)) {
    return "--:--";
  }
  char buffer[6];
  snprintf(buffer, sizeof(buffer), "%02d:%02d", info.tm_hour, info.tm_min);
  return String(buffer);
}

String ntpStatus() {
  return horaValida() ? "sincronizado" : "aguardando";
}

static String chaveMinutoAtual(const struct tm& info) {
  char buffer[20];
  snprintf(buffer, sizeof(buffer), "%04d-%02d-%02d %02d:%02d",
           info.tm_year + 1900, info.tm_mon + 1, info.tm_mday,
           info.tm_hour, info.tm_min);
  return String(buffer);
}

bool agendamentoAtivo() { return ativo; }
uint8_t agendamentoHora() { return hora; }
uint8_t agendamentoMinuto() { return minuto; }

bool definirAgendamento(uint8_t novaHora, uint8_t novoMinuto) {
  if (novaHora > 23 || novoMinuto > 59) {
    return false;
  }

  hora = novaHora;
  minuto = novoMinuto;
  ativo = true;

  abrirPrefs();
  prefs.putUChar(CHAVE_HORA, hora);
  prefs.putUChar(CHAVE_MINUTO, minuto);
  prefs.putBool(CHAVE_ATIVO, ativo);

  Serial.print("Agendamento salvo: ");
  Serial.print(hora);
  Serial.print(":");
  Serial.println(minuto);
  return true;
}

void ativarAgendamento(bool novoEstado) {
  ativo = novoEstado;
  abrirPrefs();
  prefs.putBool(CHAVE_ATIVO, ativo);

  Serial.print("Agendamento ");
  Serial.println(ativo ? "ativado." : "desativado.");
}

void verificarAgendamento() {
  garantirNTP();

  if (!ativo) {
    return;
  }

  struct tm info;
  if (!obterHoraLocal(info)) {
    return;
  }

  if (info.tm_hour != hora || info.tm_min != minuto) {
    return;
  }

  String chave = chaveMinutoAtual(info);
  if (chave == String(ultimoDisparo)) {
    return;
  }

  // Marca antes de enviar para nao repetir o disparo no mesmo minuto.
  chave.toCharArray(ultimoDisparo, sizeof(ultimoDisparo));
  abrirPrefs();
  prefs.putString(CHAVE_ULTIMO, chave);

  Serial.println();
  Serial.println("====================================");
  Serial.print("AGENDAMENTO DISPARADO: ");
  Serial.println(chave);
  Serial.println("====================================");

  enviarWakeOnLan();
  enviarTelegram("⏰ Agendamento executado!\n\nWake-on-LAN enviado as " + chave.substring(11) + ".");
}
