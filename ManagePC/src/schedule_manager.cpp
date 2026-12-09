#include "schedule_manager.h"
#include "telegram_manager.h"
#include "wol_manager.h"
#include "ssh_manager.h"
#include <Preferences.h>
#include <WiFi.h>
#include <time.h>

// ============================================================
// AGENDAMENTOS DIARIOS
// Ligar o PC (Wake-on-LAN) e desligar o PC (SSH).
// Persistencia em NVS (namespace "managepc") e disparo via NTP.
// Os dois agendamentos sao independentes: cada um tem seu proprio
// horario, estado e registro de ultimo disparo.
// ============================================================

static const char* NVS_NAMESPACE = "managepc";

// Tolerancia para disparo atrasado: se o loop estava ocupado (TLS/SSH) ou
// o Wi-Fi voltou logo depois do horario, o disparo ainda acontece.
static const int JANELA_DISPARO_MINUTOS = 10;

// Confirmacao que falhou fica pendente e e reenviada sem bloquear o loop.
static const uint32_t INTERVALO_REENVIO_MS = 15000;
static const uint8_t MAX_TENTATIVAS_ENVIO = 20;

// Para o desligamento, verificar o PC a cada 20 s (isSSHReady leva ate 1,5 s).
static const uint32_t INTERVALO_CHECAGEM_PC_MS = 20000;

// O libc do ESP32 (picolibc) nao possui a base IANA de fusos, entao nomes
// como "America/Sao_Paulo" sao ignorados e o horario ficaria em UTC.
// Sincronizamos em UTC e convertemos para Brasilia (UTC-3) manualmente.
static const time_t FUSO_BRASILIA = -3 * 3600;

struct Agenda {
  const char* chaveAtivo;
  const char* chaveHora;
  const char* chaveMinuto;
  const char* chaveUltimo;
  bool ativo;
  uint8_t hora;
  uint8_t minuto;
  char ultimoDisparo[20];
  // Reenvio da confirmacao (usado no agendamento de ligar).
  String confirmacaoPendente;
  uint8_t tentativasEnvio;
  uint32_t ultimaTentativaEnvio;
};

// Default ligar: 07:00 desativado. Default desligar: 23:00 desativado.
static Agenda agendaLigar = {
  "agOn", "agHora", "agMin", "agLast",
  false, 7, 0, "", "", 0, 0
};
static Agenda agendaDesligar = {
  "agOffOn", "agOffHora", "agOffMin", "agOffLast",
  false, 23, 0, "", "", 0, 0
};

static Preferences prefs;
static bool prefsAbertas = false;
static uint32_t ultimaTentativaNTP = 0;
static uint32_t ultimaChecagemPC = 0;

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

static void carregarAgenda(Agenda& a) {
  a.ativo  = prefs.getBool(a.chaveAtivo, a.ativo);
  a.hora   = prefs.getUChar(a.chaveHora, a.hora);
  a.minuto = prefs.getUChar(a.chaveMinuto, a.minuto);

  String ultimo = prefs.getString(a.chaveUltimo, "");
  ultimo.toCharArray(a.ultimoDisparo, sizeof(a.ultimoDisparo));

  if (a.hora > 23) a.hora = 7;
  if (a.minuto > 59) a.minuto = 0;
}

static void imprimirAgenda(const char* rotulo, const Agenda& a) {
  Serial.print(rotulo);
  Serial.print(": ");
  Serial.print(a.ativo ? "ATIVO" : "INATIVO");
  Serial.print(" as ");
  Serial.print(a.hora < 10 ? "0" : "");
  Serial.print(a.hora);
  Serial.print(":");
  Serial.print(a.minuto < 10 ? "0" : "");
  Serial.println(a.minuto);
}

void iniciarAgendamento() {
  abrirPrefs();
  carregarAgenda(agendaLigar);
  carregarAgenda(agendaDesligar);

  Serial.println();
  Serial.println("====================================");
  imprimirAgenda("Agendamento ligar", agendaLigar);
  imprimirAgenda("Agendamento desligar", agendaDesligar);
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

static bool disparouHoje(const Agenda& a, const struct tm& info) {
  char hoje[11];
  snprintf(hoje, sizeof(hoje), "%04d-%02d-%02d",
           info.tm_year + 1900, info.tm_mon + 1, info.tm_mday);
  return strncmp(a.ultimoDisparo, hoje, 10) == 0;
}

// ---- Agendamento de LIGAR ----
bool agendamentoAtivo() { return agendaLigar.ativo; }
uint8_t agendamentoHora() { return agendaLigar.hora; }
uint8_t agendamentoMinuto() { return agendaLigar.minuto; }

// ---- Agendamento de DESLIGAR ----
bool agendamentoDesligarAtivo() { return agendaDesligar.ativo; }
uint8_t agendamentoDesligarHora() { return agendaDesligar.hora; }
uint8_t agendamentoDesligarMinuto() { return agendaDesligar.minuto; }

// ---- Diagnostico ----
String ultimoDisparoLigarFormatado() {
  if (agendaLigar.ultimoDisparo[0] == '\0') {
    return "nunca";
  }
  return String(agendaLigar.ultimoDisparo);
}

String proximoDisparoLigarFormatado() {
  struct tm info;
  if (!obterHoraLocal(info)) {
    return "aguardando NTP";
  }
  int agoraMin = info.tm_hour * 60 + info.tm_min;
  int alvoMin = agendaLigar.hora * 60 + agendaLigar.minuto;
  bool hoje = (alvoMin >= agoraMin) && !disparouHoje(agendaLigar, info);

  char buffer[24];
  snprintf(buffer, sizeof(buffer), "%s as %02u:%02u",
           hoje ? "hoje" : "amanha",
           agendaLigar.hora, agendaLigar.minuto);
  return String(buffer);
}

static bool salvarHorario(Agenda& a, uint8_t novaHora, uint8_t novoMinuto,
                          const char* rotulo) {
  if (novaHora > 23 || novoMinuto > 59) {
    return false;
  }

  a.hora = novaHora;
  a.minuto = novoMinuto;
  a.ativo = true;

  abrirPrefs();
  prefs.putUChar(a.chaveHora, a.hora);
  prefs.putUChar(a.chaveMinuto, a.minuto);
  prefs.putBool(a.chaveAtivo, a.ativo);

  Serial.print(rotulo);
  Serial.print(" salvo: ");
  Serial.print(a.hora);
  Serial.print(":");
  Serial.println(a.minuto);
  return true;
}

static void salvarAtivo(Agenda& a, bool novoEstado, const char* rotulo) {
  a.ativo = novoEstado;
  abrirPrefs();
  prefs.putBool(a.chaveAtivo, a.ativo);

  Serial.print(rotulo);
  Serial.println(a.ativo ? " ativado." : " desativado.");
}

bool definirAgendamento(uint8_t novaHora, uint8_t novoMinuto) {
  return salvarHorario(agendaLigar, novaHora, novoMinuto, "Agendamento ligar");
}

void ativarAgendamento(bool novoEstado) {
  salvarAtivo(agendaLigar, novoEstado, "Agendamento ligar");
}

bool definirAgendamentoDesligar(uint8_t novaHora, uint8_t novoMinuto) {
  return salvarHorario(agendaDesligar, novaHora, novoMinuto, "Agendamento desligar");
}

void ativarAgendamentoDesligar(bool novoEstado) {
  salvarAtivo(agendaDesligar, novoEstado, "Agendamento desligar");
}

static void reenviarConfirmacaoPendente() {
  Agenda& a = agendaLigar;
  if (a.confirmacaoPendente.length() == 0) {
    return;
  }

  uint32_t agora = millis();
  if (agora - a.ultimaTentativaEnvio < INTERVALO_REENVIO_MS) {
    return;
  }
  a.ultimaTentativaEnvio = agora;

  if (a.tentativasEnvio >= MAX_TENTATIVAS_ENVIO) {
    Serial.println("Confirmacao do agendamento descartada apos varias falhas.");
    a.confirmacaoPendente = "";
    a.tentativasEnvio = 0;
  } else if (enviarTelegram(a.confirmacaoPendente)) {
    Serial.println("Confirmacao do agendamento enviada.");
    a.confirmacaoPendente = "";
    a.tentativasEnvio = 0;
  } else {
    a.tentativasEnvio++;
  }
}

static bool dentroDaJanela(const Agenda& a, const struct tm& info, int& diferenca) {
  int agoraMin = info.tm_hour * 60 + info.tm_min;
  int alvoMin = a.hora * 60 + a.minuto;
  diferenca = agoraMin - alvoMin;
  // Aceita o horario exato e uma janela curta de atraso. Sem isso, um loop
  // ocupado por alguns segundos no minuto certo perdia o disparo do dia.
  return diferenca >= 0 && diferenca <= JANELA_DISPARO_MINUTOS;
}

static void marcarDisparo(Agenda& a, const String& chave) {
  chave.toCharArray(a.ultimoDisparo, sizeof(a.ultimoDisparo));
  abrirPrefs();
  prefs.putString(a.chaveUltimo, chave);
}

// Retorna false se o Magic Packet nao pode ser enviado: nesse caso o
// disparo do dia NAO e consumido e o loop tenta de novo dentro da janela.
static bool dispararLigar(const String& chave, int diferenca) {
  if (!enviarWakeOnLan()) {
    Serial.println("Falha ao enviar Wake-on-LAN; tentando de novo no proximo ciclo.");
    return false;
  }

  Serial.println();
  Serial.println("====================================");
  Serial.print("AGENDAMENTO LIGAR DISPARADO: ");
  Serial.println(chave);
  if (diferenca > 0) {
    Serial.print("(atrasado em ");
    Serial.print(diferenca);
    Serial.println(" min)");
  }
  Serial.println("====================================");

  String mensagem = "⏰ Agendamento executado!\n\nWake-on-LAN enviado as " +
                    chave.substring(11) + " (horario de Brasilia).";
  if (diferenca > 0) {
    mensagem += "\nDisparo atrasado em " + String(diferenca) + " min.";
  }
  mensagem += "\n\nO PC deve iniciar em alguns segundos.";

  if (!enviarTelegram(mensagem)) {
    agendaLigar.confirmacaoPendente = mensagem;
    agendaLigar.tentativasEnvio = 1;
    agendaLigar.ultimaTentativaEnvio = millis();
    Serial.println("Falha ao enviar confirmacao. Nova tentativa em 15 s.");
  }
  return true;
}

static void dispararDesligar(const String& chave, int diferenca) {
  Serial.println();
  Serial.println("====================================");
  Serial.print("AGENDAMENTO DESLIGAR DISPARADO: ");
  Serial.println(chave);
  if (diferenca > 0) {
    Serial.print("(atrasado em ");
    Serial.print(diferenca);
    Serial.println(" min)");
  }
  Serial.println("====================================");

  // Confirma no Telegram ANTES de desligar. Se o envio falhar, o
  // desligamento segue mesmo assim (e fica registrado no Serial).
  String mensagem = "🛑 Desligamento agendado executado!\n\nDesligando o PC as " +
                    chave.substring(11) + " (horario de Brasilia).";
  if (diferenca > 0) {
    mensagem += "\nDisparo atrasado em " + String(diferenca) + " min.";
  }
  if (!enviarTelegram(mensagem)) {
    Serial.println("Falha ao enviar confirmacao do desligamento; seguindo com o shutdown.");
  }

  executarSSHShutdown();
}

static void verificarAgenda(Agenda& a, bool desligar) {
  if (!a.ativo) {
    return;
  }

  struct tm info;
  if (!obterHoraLocal(info)) {
    return;
  }

  // Ja disparou hoje? Vale mesmo depois de um reboot no meio do dia.
  if (disparouHoje(a, info)) {
    return;
  }

  int diferenca;
  if (!dentroDaJanela(a, info, diferenca)) {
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

  // Para desligar, o PC precisa estar acessivel por SSH. Se estiver
  // desligado/inacessivel, tenta de novo dentro da janela sem consumir.
  if (desligar) {
    uint32_t agora = millis();
    if (agora - ultimaChecagemPC < INTERVALO_CHECAGEM_PC_MS) {
      return;
    }
    ultimaChecagemPC = agora;
    if (!isSSHReady()) {
      Serial.println("Agendamento de desligar vencido, mas o PC nao responde no SSH. Nova tentativa em 20 s.");
      return;
    }
  }

  String chave = chaveMinutoAtual(info);

  if (desligar) {
    // Marca antes de agir para nao repetir o desligamento no mesmo dia.
    marcarDisparo(a, chave);
    dispararDesligar(chave, diferenca);
  } else {
    // So consome o disparo do dia se o Magic Packet realmente saiu.
    if (!dispararLigar(chave, diferenca)) {
      return;
    }
    marcarDisparo(a, chave);
    Serial.print("Ligar disparado hoje; ultimo disparo salvo: ");
    Serial.println(a.ultimoDisparo);
  }
}

// Uma linha a cada 5 min no Serial com o que o agendador esta vendo.
// E o que permite diagnosticar NTP errado, fuso trocado ou agenda inativa.
static void imprimirDiagnosticoPeriodico() {
  static uint32_t ultimaBatida = 0;
  uint32_t agora = millis();
  if (ultimaBatida != 0 && agora - ultimaBatida < 300000) {
    return;
  }
  ultimaBatida = agora;

  Serial.print("[agenda] ");
  if (horaValida()) {
    struct tm info;
    obterHoraLocal(info);
    Serial.print("hora Brasilia ");
    Serial.print(horaAtualFormatada());
    Serial.print(" | ");
  } else {
    Serial.print("sem hora NTP | ");
  }
  Serial.print("ligar ");
  Serial.print(agendaLigar.ativo ? "ATIVO " : "inativo ");
  Serial.print(agendaLigar.hora);
  Serial.print(":");
  Serial.print(agendaLigar.minuto);
  Serial.print(" (ultimo: ");
  Serial.print(ultimoDisparoLigarFormatado());
  Serial.print(") | desligar ");
  Serial.print(agendaDesligar.ativo ? "ATIVO " : "inativo ");
  Serial.print(agendaDesligar.hora);
  Serial.print(":");
  Serial.println(agendaDesligar.minuto);
}

void verificarAgendamento() {
  garantirNTP();

  // Reenvia uma confirmacao de ligar que falhou, sem bloquear o loop.
  reenviarConfirmacaoPendente();

  // A janela de desligar pode ser processada antes ou depois da de ligar:
  // sao independentes e nao interferem uma na outra.
  verificarAgenda(agendaLigar, false);
  verificarAgenda(agendaDesligar, true);

  imprimirDiagnosticoPeriodico();
}
