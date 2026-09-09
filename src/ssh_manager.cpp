#include "ssh_manager.h"
#include "config.h"
#include <libssh/libssh.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <WiFiClient.h>

void executeSSHCommand(const char* command) {
  ssh_session my_ssh_session = ssh_new();
  if (my_ssh_session == NULL) return;

  ssh_options_set(my_ssh_session, SSH_OPTIONS_HOST, WINDOWS_HOST);
  ssh_options_set(my_ssh_session, SSH_OPTIONS_USER, WINDOWS_USER);
  int strict = 0;
  ssh_options_set(my_ssh_session, SSH_OPTIONS_STRICTHOSTKEYCHECK, &strict);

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
    ssh_channel_free(channel);
    return;
  }

  rc = ssh_channel_request_exec(channel, command);
  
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

void executarSSHLock() {
  xTaskCreate(ssh_task, "ssh_task", 16384, (void*)"tsdiscon console", 1, NULL);
}

void executarSSHShutdown() {
  xTaskCreate(ssh_task, "ssh_task", 16384, (void*)"powershell -command \"Start-Sleep -Seconds 5; Stop-Computer -Force\"", 1, NULL);
}

void executarSSHRestart() {
  xTaskCreate(ssh_task, "ssh_task", 16384, (void*)"powershell -command \"Start-Sleep -Seconds 5; Restart-Computer -Force\"", 1, NULL);
}

void executarSSHSuspend() {
  xTaskCreate(ssh_task, "ssh_task", 16384, (void*)"powershell -command \"Start-Sleep -Seconds 5; rundll32.exe powrprof.dll,SetSuspendState 0,1,0\"", 1, NULL);
}

void executarSSHLogoff() {
  xTaskCreate(ssh_task, "ssh_task", 16384, (void*)"logoff 1", 1, NULL);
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
