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

long long lastUpdateId = 0;
String comandoPendente = "";
String codigoConfirmacao = "";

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

// ============================================================
// ENVIO
// ============================================================

void enviarTelegram(String mensagem, String botoes) {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("Wi-Fi desconectado. Mensagem nao enviada.");
    return;
  }

  WiFiClientSecure client;
  client.setInsecure(); // Para teste.
  HTTPClient https;

  String url = "https://api.telegram.org/bot" + String(BOT_TOKEN) + "/sendMessage";

  Serial.println();
  Serial.println("Enviando mensagem para Telegram...");

  https.begin(client, url);
  https.addHeader("Content-Type", "application/json");

  String jsonPayload = "{\"chat_id\":\"" + String(ALLOWED_CHAT_ID) + "\",\"text\":\"" + escaparJson(mensagem) + "\"";
  if (botoes != "") {
    jsonPayload += ",\"reply_markup\":" + botoes;
  }
  jsonPayload += "}";

  int codigoHTTP = https.POST(jsonPayload);

  Serial.print("HTTP Telegram: ");
  Serial.println(codigoHTTP);

  if (codigoHTTP > 0) {
    String resposta = https.getString();
    Serial.println("Resposta Telegram:");
    Serial.println(resposta);
  }

  https.end();
}

// Responde um callback_query (remove o "carregando" do botao).
static void responderCallback(const String& callbackId, const String& texto) {
  if (WiFi.status() != WL_CONNECTED || callbackId == "") {
    return;
  }

  WiFiClientSecure client;
  client.setInsecure();
  HTTPClient https;

  String url = "https://api.telegram.org/bot" + String(BOT_TOKEN) +
               "/answerCallbackQuery?callback_query_id=" + urlEncode(callbackId) +
               "&text=" + urlEncode(texto);

  https.begin(client, url);
  int codigoHTTP = https.GET();
  Serial.print("HTTP answerCallbackQuery: ");
  Serial.println(codigoHTTP);
  https.end();
}

// ============================================================
// COMANDOS
// ============================================================

static String tecladoPrincipal() {
  return "{\"keyboard\":[[{\"text\":\"/ligar\"},{\"text\":\"/status\"}],"
         "[{\"text\":\"/bloquear\"},{\"text\":\"/logoff\"}],"
         "[{\"text\":\"/suspender\"},{\"text\":\"/desligar\"}],"
         "[{\"text\":\"/reiniciar\"},{\"text\":\"/agendamento\"}],"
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
         "/status - Mostra status\n"
         "/ajuda - Mostra comandos";
}

static String keyboardAgendamento() {
  if (agendamentoAtivo()) {
    return "{\"inline_keyboard\":[[{\"text\":\"Desativar agendamento\",\"callback_data\":\"ag:off\"}]]}";
  }
  return "{\"inline_keyboard\":[[{\"text\":\"Ativar agendamento\",\"callback_data\":\"ag:on\"}]]}";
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

  if (comandoPendente != "" && texto.toInt() > 0) {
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
    codigoConfirmacao = String(random(100, 1000));
    enviarTelegram("⚠️ Você solicitou: " + texto + "\n\nPara confirmar, envie apenas o código:\n" + codigoConfirmacao);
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
      mensagem += "Agendamento: ATIVO as " + horarioFormatado(agendamentoHora(), agendamentoMinuto()) + "\n\n";
    } else {
      mensagem += "Agendamento: INATIVO (" + horarioFormatado(agendamentoHora(), agendamentoMinuto()) + ")\n\n";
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

  WiFiClientSecure client;
  client.setInsecure();
  HTTPClient https;

  char offsetStr[32];
  snprintf(offsetStr, sizeof(offsetStr), "%lld", lastUpdateId + 1);
  String url = "https://api.telegram.org/bot" + String(BOT_TOKEN) + "/getUpdates?offset=" + String(offsetStr) + "&timeout=2";
  https.begin(client, url);

  int codigoHTTP = https.GET();
  if (codigoHTTP == 200) {
    String resposta = https.getString();
    processarResposta(resposta);
  }
  https.end();
}
