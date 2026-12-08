#include "ssh_manager.h"
#include "config.h"
#include <libssh/libssh.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <WiFiClient.h>

// O exemplo oficial da LibSSH-ESP32 usa 51200 bytes de stack. Com 16 KB a
// tarefa estourava a pilha e derrubava a placa (o "chat travando").
static const uint32_t SSH_TASK_STACK = 51200;
static const long SSH_TIMEOUT_S = 10;

void executeSSHCommand(const char* command) {
  ssh_session my_ssh_session = ssh_new();
  if (my_ssh_session == NULL) return;

  ssh_options_set(my_ssh_session, SSH_OPTIONS_HOST, WINDOWS_HOST);
  ssh_options_set(my_ssh_session, SSH_OPTIONS_USER, WINDOWS_USER);
  int strict = 0;
  ssh_options_set(my_ssh_session, SSH_OPTIONS_STRICTHOSTKEYCHECK, &strict);

  // Sem timeout, uma rede ruim ou um PC desligado prendia a tarefa por tempo
  // indeterminado e segurava recursos.
  long timeout = SSH_TIMEOUT_S;
  ssh_options_set(my_ssh_session, SSH_OPTIONS_TIMEOUT, &timeout);

  int rc = ssh_connect(my_ssh_session);
  if (rc != SSH_OK) {
    Serial.println("Erro ao conectar no SSH");
    ssh_free(my_ssh_session);
    return;
  }

  rc = ssh_userauth_password(my_ssh_session, NULL, WINDOWS_PASSWORD);
  if (rc != SSH_AUTH_SUCCESS) {
    Serial.println("Erro de autenticacao no SSH");
    ssh_disconnect(my_ssh_session);
    ssh_free(my_ssh_session);
    return;
  }

  ssh_channel channel = ssh_channel_new(my_ssh_session);
  if (channel == NULL) {
    ssh_disconnect(my_ssh_session);
    ssh_free(my_ssh_session);
    return;
  }

  rc = ssh_channel_open_session(channel);
  if (rc != SSH_OK) {
    Serial.println("Erro ao abrir canal SSH");
    ssh_channel_free(channel);
    ssh_disconnect(my_ssh_session);
    ssh_free(my_ssh_session);
    return;
  }

  rc = ssh_channel_request_exec(channel, command);
  if (rc != SSH_OK) {
    Serial.println("Erro ao executar comando SSH");
    ssh_channel_close(channel);
    ssh_channel_free(channel);
    ssh_disconnect(my_ssh_session);
    ssh_free(my_ssh_session);
    return;
  }

  // Espera o comando terminar (ou o canal fechar) por ate 15 s. Fechar na
  // hora podia abortar comandos com Start-Sleep/Stop-Computer.
  uint32_t limite = millis() + 15000;
  char buffer[128];
  while (millis() < limite) {
    if (ssh_channel_is_eof(channel)) break;
    int lidos = ssh_channel_read_nonblocking(channel, buffer, sizeof(buffer), 0);
    if (lidos == SSH_ERROR) break;
    if (lidos <= 0) {
      vTaskDelay(pdMS_TO_TICKS(50));
    }
  }

  ssh_channel_send_eof(channel);
  ssh_channel_close(channel);
  ssh_channel_free(channel);
  ssh_disconnect(my_ssh_session);
  ssh_free(my_ssh_session);

  Serial.println("Comando SSH executado com sucesso.");
}

void ssh_task(void *pvParameters) {
  const char* command = (const char*)pvParameters;
  executeSSHCommand(command);
  vTaskDelete(NULL);
}

static void criarTarefaSSH(const char* command) {
  BaseType_t criada = xTaskCreate(ssh_task, "ssh_task", SSH_TASK_STACK,
                                  (void*)command, 1, NULL);
  if (criada != pdPASS) {
    Serial.print("Falha ao criar tarefa SSH (heap livre: ");
    Serial.print(ESP.getFreeHeap());
    Serial.println(" bytes)");
  }
}

void executarSSHLock() {
  criarTarefaSSH("tsdiscon console");
}

void executarSSHShutdown() {
  criarTarefaSSH("powershell -command \"Start-Sleep -Seconds 5; Stop-Computer -Force\"");
}

void executarSSHRestart() {
  criarTarefaSSH("powershell -command \"Start-Sleep -Seconds 5; Restart-Computer -Force\"");
}

void executarSSHSuspend() {
  criarTarefaSSH("powershell -command \"Start-Sleep -Seconds 5; rundll32.exe powrprof.dll,SetSuspendState 0,1,0\"");
}

void executarSSHLogoff() {
  criarTarefaSSH("logoff 1");
}

bool isSSHReady() {
  WiFiClient client;
  // Tenta conectar na porta 22 (SSH) com um timeout de 1500 milissegundos
  if (client.connect(WINDOWS_HOST, 22, 1500)) {
    client.stop();
    return true;
  }
  return false;
}
