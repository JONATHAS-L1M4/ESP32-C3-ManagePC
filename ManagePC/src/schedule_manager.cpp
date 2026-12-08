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

// Tolerancia para disparo atrasado: se o loop estava ocupado (TLS/SSH) ou
// o Wi-Fi voltou logo depois do horario, o disparo ainda acontece.
static const int JANELA_DISPARO_MINUTOS = 10;

// Confirmacao que falhou fica pendente e e reenviada sem bloquear o loop.
static const uint32_t INTERVALO_REENVIO_MS = 15000;
static const uint8_t MAX_TENTATIVAS_ENVIO = 20;
static String confirmacaoPendente;
static uint8_t tentativasEnvio = 0;
static uint32_t ultimaTentativaEnvio = 0;

static Preferences prefs;
static bool prefsAbertas = false;
static uint32_t ultimaTentativaNTP = 0;

// O libc do ESP32 (picolibc) nao possui a base IANA de fusos, entao nomes
// como "America/Sao_Paulo" sao ignorados e o horario ficaria em UTC.
// Sincronizamos em UTC e convertemos para Brasilia (UTC-3) manualmente.
static const time_t FUSO_BRASILIA = -3 * 3600;

static void iniciarSNTP() {
  configTzTime("UTC0", "a.st1.ntp.br", "b.st1.ntp.br", "pool.ntp.org");
}

// Se a placa ligou antes do roteador, o primeiro sync pode ter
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
  iniciarSNTP();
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

  // Nao bloqueia: o sync acontece em background.
  // UTC no SNTP; obterHoraLocal() converte para Brasilia (UTC-3).
  iniciarSNTP();
}

bool horaValida() {
  return time(nullptr) > 1600000000;
}

static bool obterHoraLocal(struct tm& info) {
  time_t agora = time(nullptr);
  if (agora <= 1600000000) {
    return false;
  }
  // gmtime_r nao depende do TZ do sistema; aplicamos o fuso manualmente.
  agora += FUSO_BRASILIA;
  gmtime_r(&agora, &info);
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

static bool disparouHoje(const struct tm& info) {
  char hoje[11];
  snprintf(hoje, sizeof(hoje), "%04d-%02d-%02d",
           info.tm_year + 1900, info.tm_mon + 1, info.tm_mday);
  return strncmp(ultimoDisparo, hoje, 10) == 0;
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

  // Reenvia uma confirmacao que falhou (Wi-Fi/TLS), sem bloquear o loop.
  if (confirmacaoPendente.length() > 0) {
    uint32_t agora = millis();
    if (agora - ultimaTentativaEnvio >= INTERVALO_REENVIO_MS) {
      ultimaTentativaEnvio = agora;
      if (tentativasEnvio >= MAX_TENTATIVAS_ENVIO) {
        Serial.println("Confirmacao do agendamento descartada apos varias falhas.");
        confirmacaoPendente = "";
        tentativasEnvio = 0;
      } else if (enviarTelegram(confirmacaoPendente)) {
        Serial.println("Confirmacao do agendamento enviada.");
        confirmacaoPendente = "";
        tentativasEnvio = 0;
      } else {
        tentativasEnvio++;
      }
    }
  }

  if (!ativo) {
    return;
  }

  struct tm info;
  if (!obterHoraLocal(info)) {
    return;
  }

  // Ja disparou hoje? Vale mesmo depois de um reboot no meio do dia.
  if (disparouHoje(info)) {
    return;
  }

  int agoraMin = info.tm_hour * 60 + info.tm_min;
  int alvoMin = hora * 60 + minuto;
  int diferenca = agoraMin - alvoMin;

  // Aceita o horario exato e uma janela curta de atraso. Sem isso, um loop
  // ocupado por alguns segundos no minuto certo perdia o disparo do dia.
  if (diferenca < 0 || diferenca > JANELA_DISPARO_MINUTOS) {
    return;
  }

  // Nunca consome o disparo sem rede: se o roteador ainda nao voltou, tenta
  // de novo enquanto estiver dentro da janela.
  if (WiFi.status() != WL_CONNECTED) {
    static uint32_t ultimoAvisoOffline = 0;
    if (millis() - ultimoAvisoOffline >= 30000) {
      ultimoAvisoOffline = millis();
      Serial.println("Agendamento vencido, mas Wi-Fi offline. Aguardando conexao...");
    }
    return;
  }

  String chave = chaveMinutoAtual(info);

  // Marca antes de enviar para nao repetir o disparo no mesmo dia.
  chave.toCharArray(ultimoDisparo, sizeof(ultimoDisparo));
  abrirPrefs();
  prefs.putString(CHAVE_ULTIMO, chave);

  Serial.println();
  Serial.println("====================================");
  Serial.print("AGENDAMENTO DISPARADO: ");
  Serial.println(chave);
  if (diferenca > 0) {
    Serial.print("(atrasado em ");
    Serial.print(diferenca);
    Serial.println(" min)");
  }
  Serial.println("====================================");

  enviarWakeOnLan();

  String mensagem = "⏰ Agendamento executado!\n\nWake-on-LAN enviado as " +
                    chave.substring(11) + " (horario de Brasilia).";
  if (diferenca > 0) {
    mensagem += "\nDisparo atrasado em " + String(diferenca) + " min.";
  }
  mensagem += "\n\nO PC deve iniciar em alguns segundos.";

  if (!enviarTelegram(mensagem)) {
    confirmacaoPendente = mensagem;
    tentativasEnvio = 1;
    ultimaTentativaEnvio = millis();
    Serial.println("Falha ao enviar confirmacao. Nova tentativa em 15 s.");
  }
}
