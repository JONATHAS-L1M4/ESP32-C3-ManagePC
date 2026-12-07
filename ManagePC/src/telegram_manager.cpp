#include "telegram_manager.h"
#include "config.h"
#include "led_manager.h"
#include "wol_manager.h"
#include "ssh_manager.h"
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>

long long lastUpdateId = 0;
String comandoPendente = "";
String codigoConfirmacao = "";



void enviarTelegram(String mensagem, String botoes) {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("Wi-Fi desconectado. Mensagem não enviada.");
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

  mensagem.replace("\n", "\\n");
  String jsonPayload = "{\"chat_id\":\"" + String(ALLOWED_CHAT_ID) + "\",\"text\":\"" + mensagem + "\"";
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

void processarComando(String chatId, String texto) {
  Serial.println();
  Serial.println("====================================");
  Serial.println("NOVO COMANDO RECEBIDO");
  Serial.println("====================================");
  Serial.print("Chat ID: ");
  Serial.println(chatId);
  Serial.print("Comando: ");
  Serial.println(texto);

  if (chatId != String(ALLOWED_CHAT_ID)) {
    Serial.println("USUÁRIO NÃO AUTORIZADO!");
    ledErro();
    return;
  }

  Serial.println("Usuário autorizado.");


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

  if (texto == "/status") {
    Serial.println("Comando /status recebido.");
    ledSucesso();
    
    bool pcLigado = isSSHReady();
    String pcStatusStr = pcLigado ? "LIGADO (SSH Pronto)" : "DESLIGADO (ou Inacessível)";
    
    String mensagem = "🟢 ESP32-C3 ONLINE\n\nWi-Fi: conectado\nIP: " + WiFi.localIP().toString() + "\n\n💻 PC Status: " + pcStatusStr;
    enviarTelegram(mensagem);
    return;
  }

  if (texto == "/ajuda") {
    Serial.println("Comando /ajuda recebido.");
    ledSucesso();
    String mensagem = "🤖 COMANDOS DISPONÍVEIS\n\n/ligar - Liga via WOL\n/bloquear - Bloqueia tela\n/desligar - Desliga PC\n/reiniciar - Reinicia PC\n/suspender - Suspende PC\n/logoff - Faz logoff\n/status - Mostra status\n/ajuda - Mostra comandos";
    String botoes = "{\"keyboard\":[[{\"text\":\"/ligar\"},{\"text\":\"/status\"}],[{\"text\":\"/bloquear\"},{\"text\":\"/logoff\"}],[{\"text\":\"/suspender\"},{\"text\":\"/desligar\"}],[{\"text\":\"/reiniciar\"},{\"text\":\"/ajuda\"}]],\"resize_keyboard\":true,\"is_persistent\":true}";
    enviarTelegram(mensagem, botoes);
    return;
  }

  if (texto == "/start") {
    Serial.println("Comando /ajuda recebido.");
    ledSucesso();
    String mensagem = "🤖 COMANDOS DISPONÍVEIS\n\n/ligar - Liga via WOL\n/bloquear - Bloqueia tela\n/desligar - Desliga PC\n/reiniciar - Reinicia PC\n/suspender - Suspende PC\n/logoff - Faz logoff\n/status - Mostra status\n/ajuda - Mostra comandos";
    String botoes = "{\"keyboard\":[[{\"text\":\"/ligar\"},{\"text\":\"/status\"}],[{\"text\":\"/bloquear\"},{\"text\":\"/logoff\"}],[{\"text\":\"/suspender\"},{\"text\":\"/desligar\"}],[{\"text\":\"/reiniciar\"},{\"text\":\"/ajuda\"}]],\"resize_keyboard\":true,\"is_persistent\":true}";
    enviarTelegram(mensagem, botoes);
    return;
  }

  Serial.println("Comando inválido!");
  ledErro();
  enviarTelegram("❌ Comando inválido.\n\nUse /ajuda para ver os comandos.");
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
  String url = "https://api.telegram.org/bot" + String(BOT_TOKEN) + "/getUpdates?offset=" + String(offsetStr) + "&timeout=5";
  https.begin(client, url);

  int codigoHTTP = https.GET();
  if (codigoHTTP == 200) {
    String resposta = https.getString();

    int posUpdate = resposta.indexOf("\"update_id\":");
    if (posUpdate >= 0) {
      int inicioId = posUpdate + String("\"update_id\":").length();
      int fimId = resposta.indexOf(",", inicioId);
      if (fimId > inicioId) {
        String idTexto = resposta.substring(inicioId, fimId);
        lastUpdateId = atoll(idTexto.c_str());

        int posChat = resposta.indexOf("\"chat\":{\"id\":");
        if (posChat >= 0) {
          int inicioChat = posChat + String("\"chat\":{\"id\":").length();
          int fimChat = resposta.indexOf(",", inicioChat);
          if (fimChat > inicioChat) {
            String chatId = resposta.substring(inicioChat, fimChat);

            int posTexto = resposta.indexOf("\"text\":\"");
            if (posTexto >= 0) {
              int inicioTexto = posTexto + String("\"text\":\"").length();
              int fimTexto = resposta.indexOf("\"", inicioTexto);
              if (fimTexto > inicioTexto) {
                String texto = resposta.substring(inicioTexto, fimTexto);
                processarComando(chatId, texto);
              }
            }
          }
        }
      }
    }
  }
  https.end();
}
