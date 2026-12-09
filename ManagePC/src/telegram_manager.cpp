#include "telegram_manager.h"
#include "config.h"
#include "led_manager.h"
#include "wol_manager.h"
#include "ssh_manager.h"
#include "wifi_manager.h"
#include "schedule_manager.h"
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <Preferences.h>

long long lastUpdateId = 0;
String comandoPendente = "";
String codigoConfirmacao = "";

// Criacao do agendamento de desligar: exige PIN de 6 digitos (acao critica).
int horaPendenteDesligar = -1;
int minutoPendenteDesligar = -1;
String pinAgendamentoDesligar = "";

// ============================================================
// CLIENTE HTTPS DO TELEGRAM
// Um unico WiFiClientSecure reaproveitado (keep-alive) evita um
// handshake TLS novo a cada mensagem/poll, que prendia o loop por
// varios segundos e fragmentava a memoria.
// ============================================================

static const uint32_t TIMEOUT_CONEXAO_MS = 4000;
static const uint32_t TIMEOUT_LEITURA_MS = 8000;
static const uint32_t INTERVALO_SYNC_OFFSET_MS = 5000;
static const char* NVS_TG_NAMESPACE = "managepc";
static const char* NVS_TG_OFFSET = "tgOffset";

static WiFiClientSecure tgClient;
static bool tgClientPronto = false;
static bool offsetCarregado = false;
static bool offsetSincronizado = false;
static long long offsetSalvo = -1;
static uint32_t tokenHashSalvo = 0;
static uint32_t ultimaTentativaOffset = 0;

// Hash simples do token: impede reaproveitar o offset de outro bot,
// que faria o bot ignorar todos os updates do token novo.
static uint32_t hashToken() {
  uint32_t hash = 2166136261u;
  const char* texto = BOT_TOKEN;
  while (*texto) {
    hash ^= (uint8_t)(*texto++);
    hash *= 16777619u;
  }
  return hash;
}

static WiFiClientSecure& clienteTelegram() {
  if (!tgClientPronto) {
    tgClient.setInsecure(); // Mantido para compatibilidade; validar CA fica como melhoria.
    tgClient.setHandshakeTimeout(10);
    tgClientPronto = true;
  }
  return tgClient;
}

static void prepararHttp(HTTPClient& https) {
  https.setConnectTimeout(TIMEOUT_CONEXAO_MS);
  https.setTimeout(TIMEOUT_LEITURA_MS);
  https.setReuse(true);
}

static void descartarConexaoTelegram() {
  tgClient.stop();
}

// Carrega o offset da NVS. Guardar o offset evita que um reboot
// reprocesse todo o backlog de updates e dispare comandos antigos.
static void carregarOffsetTelegram() {
  if (offsetCarregado) return;
  offsetCarregado = true;

  Preferences prefs;
  if (!prefs.begin(NVS_TG_NAMESPACE, true)) return;
  String salvo = prefs.getString(NVS_TG_OFFSET, "");
  uint32_t hashSalvo = prefs.getUInt("tgTok", 0);
  prefs.end();

  uint32_t hashAtual = hashToken();
  if (salvo.length() > 0 && hashSalvo == hashAtual) {
    lastUpdateId = atoll(salvo.c_str());
    offsetSalvo = lastUpdateId;
    tokenHashSalvo = hashAtual;
    offsetSincronizado = true;
    Serial.print("Telegram: offset salvo carregado (");
    Serial.print(salvo);
    Serial.println(").");
  } else if (salvo.length() > 0) {
    Serial.println("Telegram: offset pertencia a outro token; sera refeito.");
  }
}

static void salvarOffsetTelegram() {
  uint32_t hashAtual = hashToken();
  if (lastUpdateId == offsetSalvo && tokenHashSalvo == hashAtual) return;

  Preferences prefs;
  if (!prefs.begin(NVS_TG_NAMESPACE, false)) return;
  char buffer[24];
  snprintf(buffer, sizeof(buffer), "%lld", lastUpdateId);
  prefs.putString(NVS_TG_OFFSET, buffer);
  if (tokenHashSalvo != hashAtual) {
    prefs.putUInt("tgTok", hashAtual);
  }
  prefs.end();
  offsetSalvo = lastUpdateId;
  tokenHashSalvo = hashAtual;
}

static long long maiorUpdateId(const String& resposta) {
  long long maior = 0;
  int posicao = 0;
  while (true) {
    int achou = resposta.indexOf("\"update_id\":", posicao);
    if (achou < 0) break;

    int inicio = achou + (int)String("\"update_id\":").length();
    int fim = inicio;
    while (fim < (int)resposta.length() && isDigit(resposta[fim])) fim++;
    if (fim > inicio) {
      long long id = atoll(resposta.substring(inicio, fim).c_str());
      if (id > maior) maior = id;
    }
    posicao = fim > inicio ? fim : inicio;
  }
  return maior;
}

// Primeiro boot sem offset salvo: le apenas o update mais recente e
// descarta o backlog, em vez de reexecutar comandos antigos.
static bool sincronizarOffsetInicial() {
  String url = "https://api.telegram.org/bot" + String(BOT_TOKEN) +
               "/getUpdates?offset=-1&limit=1&timeout=0";

  HTTPClient https;
  prepararHttp(https);
  if (!https.begin(clienteTelegram(), url)) return false;

  int codigo = https.GET();
  String resposta;
  if (codigo > 0) resposta = https.getString();
  https.end();

  if (codigo != 200) {
    Serial.print("Telegram offset inicial: HTTP ");
    Serial.println(codigo);
    if (codigo < 0) descartarConexaoTelegram();
    return false;
  }

  long long maior = maiorUpdateId(resposta);
  if (maior > 0) lastUpdateId = maior;
  salvarOffsetTelegram();

  Serial.print("Telegram: backlog antigo ignorado; iniciando apos o update ");
  Serial.println(lastUpdateId);
  return true;
}

// ============================================================
// HELPERS JSON (sem ArduinoJson)
// ============================================================

// Escapa texto para dentro de uma string JSON.
static String escaparJson(const String& valor) {
  String saida;
  saida.reserve(valor.length() + 16);
  for (size_t i = 0; i < valor.length(); i++) {
    char c = valor[i];
    switch (c) {
      case '"':  saida += "\\\""; break;
      case '\\': saida += "\\\\"; break;
      case '\n': saida += "\\n";  break;
      case '\r': break;
      case '\t': saida += "\\t";  break;
      default:   saida += c;      break;
    }
  }
  return saida;
}

// Le uma string JSON a partir do indice da aspa de abertura, tratando escapes.
static String lerStringJson(const String& json, int inicioAspas) {
  String saida;
  if (inicioAspas < 0 || inicioAspas >= (int)json.length() || json[inicioAspas] != '"') {
    return saida;
  }
  for (int i = inicioAspas + 1; i < (int)json.length(); i++) {
    char c = json[i];
    if (c == '\\' && i + 1 < (int)json.length()) {
      char prox = json[++i];
      switch (prox) {
        case 'n': saida += '\n'; break;
        case 'r': saida += '\r'; break;
        case 't': saida += '\t'; break;
        case '"': saida += '"';  break;
        case '\\': saida += '\\'; break;
        case '/': saida += '/';  break;
        case 'u':
          // Sequencias \uXXXX: pula os 4 digitos (suficiente para comandos).
          i += 4;
          break;
        default: saida += prox; break;
      }
      continue;
    }
    if (c == '"') {
      break;
    }
    saida += c;
  }
  return saida;
}

static String urlEncode(const String& valor) {
  static const char* hex = "0123456789ABCDEF";
  String saida;
  for (size_t i = 0; i < valor.length(); i++) {
    unsigned char c = (unsigned char)valor[i];
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
        (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~') {
      saida += (char)c;
    } else {
      saida += '%';
      saida += hex[(c >> 4) & 0x0F];
      saida += hex[c & 0x0F];
    }
  }
  return saida;
}

// Extrai o chat_id do primeiro "chat":{"id":...} do bloco.
static String extrairChatId(const String& bloco) {
  int posChat = bloco.indexOf("\"chat\":{");
  if (posChat < 0) {
    return "";
  }
  int posId = bloco.indexOf("\"id\":", posChat);
  if (posId < 0) {
    return "";
  }
  posId += 5;
  int fim = bloco.indexOf(",", posId);
  if (fim < 0) {
    fim = bloco.indexOf("}", posId);
  }
  if (fim <= posId) {
    return "";
  }
  String chatId = bloco.substring(posId, fim);
  chatId.trim();
  return chatId;
}

static bool somenteDigitos(const String& valor) {
  if (valor.length() == 0) {
    return false;
  }
  for (size_t i = 0; i < valor.length(); i++) {
    if (valor[i] < '0' || valor[i] > '9') {
      return false;
    }
  }
  return true;
}

// PIN de 6 digitos, sempre com zeros a esquerda quando necessario.
static String gerarPin6() {
  char buffer[7];
  snprintf(buffer, sizeof(buffer), "%06ld", (long)random(0, 1000000));
  return String(buffer);
}

// ============================================================
// ENVIO
// ============================================================

bool enviarTelegram(String mensagem, String botoes) {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("Wi-Fi desconectado. Mensagem nao enviada.");
    return false;
  }

  String url = "https://api.telegram.org/bot" + String(BOT_TOKEN) + "/sendMessage";

  String jsonPayload = "{\"chat_id\":\"" + String(ALLOWED_CHAT_ID) + "\",\"text\":\"" + escaparJson(mensagem) + "\"";
  if (botoes != "") {
    jsonPayload += ",\"reply_markup\":" + botoes;
  }
  jsonPayload += "}";

  // Duas tentativas: a primeira pode perder uma conexao keep-alive que o
  // servidor fechou; a segunda reconecta. Erros 4xx/5xx nao sao repetidos.
  for (int tentativa = 1; tentativa <= 2; tentativa++) {
    HTTPClient https;
    prepararHttp(https);
    if (!https.begin(clienteTelegram(), url)) {
      Serial.println("Telegram: falha ao preparar a requisicao.");
      return false;
    }
    https.addHeader("Content-Type", "application/json");

    int codigoHTTP = https.POST(jsonPayload);
    String resposta;
    if (codigoHTTP > 0) {
      resposta = https.getString();
    }
    https.end();

    if (codigoHTTP == 200) {
      return true;
    }
    if (codigoHTTP > 0) {
      Serial.print("Telegram sendMessage: HTTP ");
      Serial.println(codigoHTTP);
      Serial.println(resposta);
      return false;
    }

    Serial.print("Telegram sendMessage: falha de conexao (");
    Serial.print(codigoHTTP);
    Serial.print("), tentativa ");
    Serial.println(tentativa);
    descartarConexaoTelegram();
    delay(300);
  }

  return false;
}

// Responde um callback_query (remove o "carregando" do botao).
static void responderCallback(const String& callbackId, const String& texto) {
  if (WiFi.status() != WL_CONNECTED || callbackId == "") {
    return;
  }

  String url = "https://api.telegram.org/bot" + String(BOT_TOKEN) +
               "/answerCallbackQuery?callback_query_id=" + urlEncode(callbackId) +
               "&text=" + urlEncode(texto);

  HTTPClient https;
  prepararHttp(https);
  if (!https.begin(clienteTelegram(), url)) return;

  int codigoHTTP = https.GET();
  if (codigoHTTP > 0) https.getString(); // consome o corpo para nao sujar o keep-alive
  https.end();

  Serial.print("HTTP answerCallbackQuery: ");
  Serial.println(codigoHTTP);
  if (codigoHTTP < 0) descartarConexaoTelegram();
}

// ============================================================
// COMANDOS
// ============================================================

static String tecladoPrincipal() {
  return "{\"keyboard\":[[{\"text\":\"/ligar\"},{\"text\":\"/status\"}],"
         "[{\"text\":\"/bloquear\"},{\"text\":\"/logoff\"}],"
         "[{\"text\":\"/suspender\"},{\"text\":\"/desligar\"}],"
         "[{\"text\":\"/reiniciar\"},{\"text\":\"/agendamento\"}],"
         "[{\"text\":\"/agendamento_desligar\"}],"
         "[{\"text\":\"/ajuda\"}]],"
         "\"resize_keyboard\":true,\"is_persistent\":true}";
}

static String textoAjuda() {
  return "🤖 COMANDOS DISPONIVEIS\n\n"
         "/ligar - Liga via WOL\n"
         "/bloquear - Bloqueia tela\n"
         "/desligar - Desliga PC\n"
         "/reiniciar - Reinicia PC\n"
         "/suspender - Suspende PC\n"
         "/logoff - Faz logoff\n"
         "/agendar HH:MM - Agenda ligar o PC\n"
         "/agendamento - Mostra/alterna agendamento\n"
         "/agendar_on - Ativa agendamento\n"
         "/agendar_off - Desativa agendamento\n"
         "/testar_ligar - Envia WOL agora (teste)\n"
         "/agendar_desligar HH:MM - Agenda desligar o PC\n"
         "/agendamento_desligar - Mostra/alterna desligamento\n"
         "/agendar_desligar_on - Ativa desligamento\n"
         "/agendar_desligar_off - Desativa desligamento\n"
         "/status - Mostra status\n"
         "/ajuda - Mostra comandos";
}

static String keyboardAgendamento() {
  if (agendamentoAtivo()) {
    return "{\"inline_keyboard\":[[{\"text\":\"Desativar agendamento\",\"callback_data\":\"ag:off\"}]]}";
  }
  return "{\"inline_keyboard\":[[{\"text\":\"Ativar agendamento\",\"callback_data\":\"ag:on\"}]]}";
}

static String keyboardAgendamentoDesligar() {
  if (agendamentoDesligarAtivo()) {
    return "{\"inline_keyboard\":[[{\"text\":\"Desativar desligamento\",\"callback_data\":\"agd:off\"}]]}";
  }
  return "{\"inline_keyboard\":[[{\"text\":\"Ativar desligamento\",\"callback_data\":\"agd:on\"}]]}";
}

static String horarioFormatado(uint8_t h, uint8_t m) {
  char buffer[6];
  snprintf(buffer, sizeof(buffer), "%02d:%02d", h, m);
  return String(buffer);
}

static String textoAgendamento() {
  String mensagem = "⏰ AGENDAMENTO DE LIGAR O PC\n\n";
  mensagem += "Estado: ";
  mensagem += agendamentoAtivo() ? "ATIVO" : "INATIVO";
  mensagem += "\nHorario: ";
  mensagem += horarioFormatado(agendamentoHora(), agendamentoMinuto());
  mensagem += "\nHora atual (Brasilia): ";
  mensagem += horaAtualFormatada();
  mensagem += "\nNTP: ";
  mensagem += ntpStatus();
  return mensagem;
}

static String textoAgendamentoDesligar() {
  String mensagem = "🛑 AGENDAMENTO DE DESLIGAR O PC\n\n";
  mensagem += "Estado: ";
  mensagem += agendamentoDesligarAtivo() ? "ATIVO" : "INATIVO";
  mensagem += "\nHorario: ";
  mensagem += horarioFormatado(agendamentoDesligarHora(), agendamentoDesligarMinuto());
  mensagem += "\nHora atual (Brasilia): ";
  mensagem += horaAtualFormatada();
  mensagem += "\nNTP: ";
  mensagem += ntpStatus();
  return mensagem;
}

// Le "HH:MM" e devolve hora/minuto validados.
static bool lerHorario(String argumento, int& h, int& m) {
  argumento.trim();
  int separador = argumento.indexOf(':');
  if (separador <= 0) {
    return false;
  }

  String parteHora = argumento.substring(0, separador);
  String parteMinuto = argumento.substring(separador + 1);
  parteHora.trim();
  parteMinuto.trim();

  if (!somenteDigitos(parteHora) || !somenteDigitos(parteMinuto) ||
      parteHora.length() > 2 || parteMinuto.length() > 2) {
    return false;
  }

  h = parteHora.toInt();
  m = parteMinuto.toInt();
  return h <= 23 && m <= 59;
}

static void tratarAgendar(const String& texto) {
  String argumento = texto.substring(8);
  argumento.trim();

  int separador = argumento.indexOf(':');
  if (separador <= 0) {
    enviarTelegram("⚠️ Use /agendar HH:MM, por exemplo /agendar 07:00");
    return;
  }

  String parteHora = argumento.substring(0, separador);
  String parteMinuto = argumento.substring(separador + 1);
  parteHora.trim();
  parteMinuto.trim();

  if (!somenteDigitos(parteHora) || !somenteDigitos(parteMinuto) ||
      parteHora.length() > 2 || parteMinuto.length() > 2) {
    enviarTelegram("❌ Horario invalido. Use /agendar HH:MM (00:00 a 23:59).");
    ledErro();
    return;
  }

  int h = parteHora.toInt();
  int m = parteMinuto.toInt();
  if (h > 23 || m > 59) {
    enviarTelegram("❌ Horario invalido. Use /agendar HH:MM (00:00 a 23:59).");
    ledErro();
    return;
  }

  if (!definirAgendamento((uint8_t)h, (uint8_t)m)) {
    enviarTelegram("❌ Nao foi possivel salvar o agendamento.");
    ledErro();
    return;
  }

  ledSucesso();
  enviarTelegram("✅ Agendamento ativado para " + horarioFormatado((uint8_t)h, (uint8_t)m) +
                 ".\n\nO PC sera ligado via Wake-on-LAN nesse horario (hora de Brasilia).",
                 keyboardAgendamento());
}

// /agendar_desligar HH:MM: acao critica, exige PIN de 6 digitos na criacao.
static void tratarAgendarDesligar(const String& texto) {
  String argumento = texto.substring(strlen("/agendar_desligar "));

  int h = 0;
  int m = 0;
  if (!lerHorario(argumento, h, m)) {
    enviarTelegram("❌ Horario invalido. Use /agendar_desligar HH:MM (00:00 a 23:59).");
    ledErro();
    return;
  }

  horaPendenteDesligar = h;
  minutoPendenteDesligar = m;
  pinAgendamentoDesligar = gerarPin6();

  ledSucesso();
  enviarTelegram("⚠️ Agendar DESLIGAMENTO para " + horarioFormatado((uint8_t)h, (uint8_t)m) +
                 " (hora de Brasilia).\n\nPara confirmar, envie apenas o PIN:\n" +
                 pinAgendamentoDesligar);
}

void processarComando(String chatId, String texto) {
  Serial.println();
  Serial.println("====================================");
  Serial.println("NOVO COMANDO RECEBIDO");
  Serial.println("====================================");
  Serial.print("Chat ID: ");
  Serial.println(chatId);
  Serial.print("Comando: ");
  Serial.println(texto);

  texto.trim();

  if (chatId != String(ALLOWED_CHAT_ID)) {
    Serial.println("USUARIO NAO AUTORIZADO!");
    ledErro();
    return;
  }

  Serial.println("Usuario autorizado.");

  if (texto == "/ligar") {
    Serial.println("Comando /ligar recebido.");
    ledSucesso();
    enviarTelegram("⚡ Ligando o PC...");
    enviarWakeOnLan();
    enviarTelegram("✅ Magic Packet enviado!\n\nO PC deve iniciar se o Wake-on-LAN estiver configurado corretamente.");
    return;
  }

  if (texto == "/bloquear") {
    Serial.println("Comando /bloquear recebido.");
    enviarTelegram("🔒 Bloqueando o PC via SSH...");
    ledSucesso();
    executarSSHLock();
    enviarTelegram("✅ Comando de bloqueio enviado!");
    return;
  }

  if (horaPendenteDesligar >= 0 && somenteDigitos(texto) && texto.length() <= 6) {
    if (texto == pinAgendamentoDesligar) {
      if (definirAgendamentoDesligar((uint8_t)horaPendenteDesligar, (uint8_t)minutoPendenteDesligar)) {
        ledSucesso();
        enviarTelegram("✅ Desligamento agendado para " +
                       horarioFormatado((uint8_t)horaPendenteDesligar, (uint8_t)minutoPendenteDesligar) +
                       ".\n\nO PC sera desligado via SSH nesse horario (hora de Brasilia).",
                       keyboardAgendamentoDesligar());
      } else {
        ledErro();
        enviarTelegram("❌ Nao foi possivel salvar o agendamento de desligar.");
      }
    } else {
      ledErro();
      enviarTelegram("❌ PIN incorreto! O agendamento de desligar foi cancelado.");
    }
    horaPendenteDesligar = -1;
    minutoPendenteDesligar = -1;
    pinAgendamentoDesligar = "";
    return;
  }

  if (comandoPendente != "" && somenteDigitos(texto) && texto.length() <= 6) {
    String codDigitado = texto;
    codDigitado.trim();
    if (codDigitado == codigoConfirmacao) {
      ledSucesso();
      if (comandoPendente == "/desligar") {
        enviarTelegram("🛑 Desligando o PC via SSH...");
        executarSSHShutdown();
      } else if (comandoPendente == "/reiniciar") {
        enviarTelegram("🔄 Reiniciando o PC via SSH...");
        executarSSHRestart();
      } else if (comandoPendente == "/suspender") {
        enviarTelegram("💤 Suspendendo o PC via SSH...");
        executarSSHSuspend();
      } else if (comandoPendente == "/logoff") {
        enviarTelegram("👤 Fazendo logoff no PC via SSH...");
        executarSSHLogoff();
      }
      enviarTelegram("✅ Comando executado!");
      comandoPendente = "";
      codigoConfirmacao = "";
    } else {
      ledErro();
      enviarTelegram("❌ Código incorreto! O comando foi cancelado.");
      comandoPendente = "";
      codigoConfirmacao = "";
    }
    return;
  }

  if (texto == "/desligar" || texto == "/reiniciar" || texto == "/suspender" || texto == "/logoff") {
    comandoPendente = texto;
    codigoConfirmacao = gerarPin6();
    enviarTelegram("⚠️ Você solicitou: " + texto + "\n\nPara confirmar, envie apenas o código:\n" + codigoConfirmacao);
    return;
  }

  if (texto.startsWith("/agendar_desligar ")) {
    Serial.println("Comando /agendar_desligar recebido.");
    tratarAgendarDesligar(texto);
    return;
  }

  if (texto == "/agendar_desligar") {
    enviarTelegram("⚠️ Use /agendar_desligar HH:MM, por exemplo /agendar_desligar 23:00");
    return;
  }

  if (texto == "/agendamento_desligar") {
    Serial.println("Comando /agendamento_desligar recebido.");
    ledSucesso();
    enviarTelegram(textoAgendamentoDesligar(), keyboardAgendamentoDesligar());
    return;
  }

  if (texto == "/agendar_desligar_on") {
    Serial.println("Comando /agendar_desligar_on recebido.");
    ativarAgendamentoDesligar(true);
    ledSucesso();
    enviarTelegram("✅ Desligamento ativado para " +
                   horarioFormatado(agendamentoDesligarHora(), agendamentoDesligarMinuto()) + ".",
                   keyboardAgendamentoDesligar());
    return;
  }

  if (texto == "/agendar_desligar_off") {
    Serial.println("Comando /agendar_desligar_off recebido.");
    ativarAgendamentoDesligar(false);
    ledSucesso();
    enviarTelegram("⛔ Desligamento agendado desativado.", keyboardAgendamentoDesligar());
    return;
  }

  if (texto.startsWith("/agendar ")) {
    Serial.println("Comando /agendar recebido.");
    tratarAgendar(texto);
    return;
  }

  if (texto == "/agendar") {
    enviarTelegram("⚠️ Use /agendar HH:MM, por exemplo /agendar 07:00");
    return;
  }

  if (texto == "/agendamento") {
    Serial.println("Comando /agendamento recebido.");
    ledSucesso();
    enviarTelegram(textoAgendamento(), keyboardAgendamento());
    return;
  }

  if (texto == "/agendar_on") {
    Serial.println("Comando /agendar_on recebido.");
    ativarAgendamento(true);
    ledSucesso();
    enviarTelegram("✅ Agendamento ativado para " + horarioFormatado(agendamentoHora(), agendamentoMinuto()) + ".",
                   keyboardAgendamento());
    return;
  }

  if (texto == "/agendar_off") {
    Serial.println("Comando /agendar_off recebido.");
    ativarAgendamento(false);
    ledSucesso();
    enviarTelegram("⛔ Agendamento desativado.", keyboardAgendamento());
    return;
  }

  if (texto == "/testar_ligar") {
    Serial.println("Comando /testar_ligar recebido.");
    ledSucesso();
    enviarTelegram("🧪 Testando Wake-on-LAN...");
    bool ok = enviarWakeOnLan();
    if (ok) {
      enviarTelegram("✅ Magic Packet enviado para o broadcast da rede.\n\n"
                     "Se o PC nao ligar, confira no BIOS a opcao ErP/EuP (precisa estar "
                     "desativada) e no Windows a Inicializacao Rapida.");
    } else {
      enviarTelegram("❌ Falha ao enviar o Magic Packet. Verifique o Wi-Fi (/status).");
    }
    return;
  }

  if (texto == "/status") {
    Serial.println("Comando /status recebido.");
    ledSucesso();

    bool pcLigado = isSSHReady();
    String pcStatusStr = pcLigado ? "LIGADO (SSH Pronto)" : "DESLIGADO (ou Inacessível)";
    bool online = wifiEstaConectado();

    String mensagem = "📶 ESP32-C3 ONLINE\n\n";
    mensagem += "Wi-Fi: ";
    mensagem += online ? "conectado" : "DESCONECTADO";
    mensagem += "\n";

    if (online) {
      mensagem += "IP: " + WiFi.localIP().toString() + "\n";
    } else {
      mensagem += "Offline ha: " + String(wifiSegundosOffline()) + " s\n";
    }

    mensagem += "Tentativas Wi-Fi: " + String(wifiTentativas()) + "\n";
    mensagem += "Hora (Brasilia): " + horaAtualFormatada() + " (NTP: " + ntpStatus() + ")\n";
    if (agendamentoAtivo()) {
      mensagem += "Agendamento ligar: ATIVO as " + horarioFormatado(agendamentoHora(), agendamentoMinuto()) + "\n";
    } else {
      mensagem += "Agendamento ligar: INATIVO (" + horarioFormatado(agendamentoHora(), agendamentoMinuto()) + ")\n";
    }
    mensagem += "  Proximo: " + proximoDisparoLigarFormatado() + "\n";
    mensagem += "  Ultimo: " + ultimoDisparoLigarFormatado() + "\n";
    if (agendamentoDesligarAtivo()) {
      mensagem += "Agendamento desligar: ATIVO as " + horarioFormatado(agendamentoDesligarHora(), agendamentoDesligarMinuto()) + "\n\n";
    } else {
      mensagem += "Agendamento desligar: INATIVO (" + horarioFormatado(agendamentoDesligarHora(), agendamentoDesligarMinuto()) + ")\n\n";
    }
    mensagem += "💻 PC Status: " + pcStatusStr;

    enviarTelegram(mensagem);
    return;
  }

  if (texto == "/ajuda" || texto == "/start") {
    Serial.println("Comando /ajuda recebido.");
    ledSucesso();
    enviarTelegram(textoAjuda(), tecladoPrincipal());
    return;
  }

  Serial.println("Comando invalido!");
  ledErro();
  enviarTelegram("❌ Comando inválido.\n\nUse /ajuda para ver os comandos.");
}

// ============================================================
// CALLBACKS (botoes inline)
// ============================================================

static void processarCallback(const String& callbackId, const String& chatId, const String& data) {
  Serial.println();
  Serial.println("CALLBACK RECEBIDO: " + data);

  if (chatId != String(ALLOWED_CHAT_ID)) {
    Serial.println("CALLBACK DE USUARIO NAO AUTORIZADO!");
    ledErro();
    return;
  }

  if (data == "ag:on" || data == "ag:off" || data == "ag:toggle") {
    bool novoEstado = (data == "ag:on");
    if (data == "ag:toggle") {
      novoEstado = !agendamentoAtivo();
    }

    ativarAgendamento(novoEstado);
    ledSucesso();

    responderCallback(callbackId, novoEstado ? "Agendamento ativado" : "Agendamento desativado");
    enviarTelegram(textoAgendamento(), keyboardAgendamento());
    return;
  }

  if (data == "agd:on" || data == "agd:off" || data == "agd:toggle") {
    bool novoEstado = (data == "agd:on");
    if (data == "agd:toggle") {
      novoEstado = !agendamentoDesligarAtivo();
    }

    ativarAgendamentoDesligar(novoEstado);
    ledSucesso();

    responderCallback(callbackId, novoEstado ? "Desligamento ativado" : "Desligamento desativado");
    enviarTelegram(textoAgendamentoDesligar(), keyboardAgendamentoDesligar());
    return;
  }

  responderCallback(callbackId, "Acao desconhecida");
}

// ============================================================
// POLLING
// ============================================================

// Processa um unico update (bloco JSON entre dois "update_id").
static void processarUpdate(const String& bloco) {
  int posCallback = bloco.indexOf("\"callback_query\":");
  if (posCallback >= 0) {
    String chatId = extrairChatId(bloco);
    String callbackId;
    int posId = bloco.indexOf("\"id\":\"", posCallback);
    if (posId >= 0) {
      callbackId = lerStringJson(bloco, posId + 5);
    }
    int posData = bloco.indexOf("\"data\":\"", posCallback);
    String data = posData >= 0 ? lerStringJson(bloco, posData + 7) : "";
    processarCallback(callbackId, chatId, data);
    return;
  }

  int posTexto = bloco.indexOf("\"text\":\"");
  if (posTexto >= 0) {
    String chatId = extrairChatId(bloco);
    String texto = lerStringJson(bloco, posTexto + 7);
    processarComando(chatId, texto);
  }
}

static void processarResposta(const String& resposta) {
  long long maiorUpdate = lastUpdateId;
  int posicao = 0;

  while (true) {
    int posUpdate = resposta.indexOf("\"update_id\":", posicao);
    if (posUpdate < 0) {
      break;
    }

    int inicioId = posUpdate + String("\"update_id\":").length();
    int fimId = inicioId;
    while (fimId < (int)resposta.length() && isDigit(resposta[fimId])) {
      fimId++;
    }
    if (fimId == inicioId) {
      posicao = inicioId;
      continue;
    }

    long long id = atoll(resposta.substring(inicioId, fimId).c_str());
    if (id > maiorUpdate) {
      maiorUpdate = id;
    }

    int proximo = resposta.indexOf("\"update_id\":", fimId);
    String bloco = resposta.substring(fimId, proximo < 0 ? resposta.length() : proximo);

    if (id > lastUpdateId) {
      processarUpdate(bloco);
    }

    posicao = fimId;
  }

  lastUpdateId = maiorUpdate;
}

void verificarTelegram() {
  if (WiFi.status() != WL_CONNECTED) {
    return;
  }

  carregarOffsetTelegram();

  // Antes de comecar a processar, alinha o offset sem executar o backlog.
  if (!offsetSincronizado) {
    uint32_t agora = millis();
    if (ultimaTentativaOffset == 0 ||
        agora - ultimaTentativaOffset >= INTERVALO_SYNC_OFFSET_MS) {
      ultimaTentativaOffset = agora;
      offsetSincronizado = sincronizarOffsetInicial();
    }
    return;
  }

  char offsetStr[32];
  snprintf(offsetStr, sizeof(offsetStr), "%lld", lastUpdateId + 1);
  String url = "https://api.telegram.org/bot" + String(BOT_TOKEN) +
               "/getUpdates?offset=" + String(offsetStr) + "&timeout=2";

  HTTPClient https;
  prepararHttp(https);
  if (!https.begin(clienteTelegram(), url)) {
    Serial.println("Telegram getUpdates: falha ao preparar a requisicao.");
    return;
  }

  int codigoHTTP = https.GET();
  String resposta;
  if (codigoHTTP > 0) {
    resposta = https.getString();
  }
  // Fecha o HTTPClient antes de processar: os comandos podem enviar
  // mensagens e reutilizar o mesmo cliente keep-alive.
  https.end();

  if (codigoHTTP != 200) {
    Serial.print("Telegram getUpdates: HTTP ");
    Serial.println(codigoHTTP);
    if (codigoHTTP < 0) descartarConexaoTelegram();
    return;
  }

  if (resposta.length() > 0) {
    processarResposta(resposta);
    salvarOffsetTelegram();
  }
}
