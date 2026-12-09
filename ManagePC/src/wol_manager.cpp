#include "wol_manager.h"
#include "config.h"
#include <WiFi.h>
#include <WiFiUdp.h>

WiFiUDP udp;

void initWOL() {
  udp.begin(WOL_PORT);
}

// Envia o Magic Packet para um destino. Retorna true se o envio foi aceito.
static bool enviarPacote(const uint8_t* packet, size_t tamanho, IPAddress destino) {
  if (!udp.beginPacket(destino, WOL_PORT)) {
    Serial.print("Falha ao iniciar pacote para ");
    Serial.println(destino);
    return false;
  }
  udp.write(packet, tamanho);
  if (udp.endPacket() == 0) {
    Serial.print("Falha ao enviar pacote para ");
    Serial.println(destino);
    return false;
  }
  Serial.print("Magic Packet enviado para ");
  Serial.println(destino);
  return true;
}

// Envia para o broadcast geral e para o broadcast da rede local.
// Alguns roteadores deixam passar um e bloqueiam o outro; os dois juntos
// cobrem o caso em que o PC nao acordava com apenas 255.255.255.255.
bool enviarWakeOnLan() {
  Serial.println();
  Serial.println("====================================");
  Serial.println("WAKE-ON-LAN");
  Serial.println("====================================");

  uint8_t packet[102];

  // 6 bytes FF
  for (int i = 0; i < 6; i++) {
    packet[i] = 0xFF;
  }

  // MAC repetido 16 vezes
  for (int i = 0; i < 16; i++) {
    for (int j = 0; j < 6; j++) {
      packet[6 + (i * 6) + j] = PC_MAC[j];
    }
  }

  IPAddress broadcastGeral(255, 255, 255, 255);

  IPAddress ipLocal = WiFi.localIP();
  IPAddress broadcastRede(0, 0, 0, 0);
  bool temRede = ipLocal[0] != 0 && ipLocal[1] != 0;
  if (temRede) {
    broadcastRede = IPAddress(ipLocal[0], ipLocal[1], ipLocal[2], 255);
  }

  bool enviado = false;

  // 3 rodadas com pequeno intervalo: cobre perda de pacote no Wi-Fi.
  for (int rodada = 0; rodada < 3; rodada++) {
    if (enviarPacote(packet, sizeof(packet), broadcastGeral)) {
      enviado = true;
    }
    if (temRede && enviarPacote(packet, sizeof(packet), broadcastRede)) {
      enviado = true;
    }
    delay(150);
  }

  Serial.println(enviado ? "Wake-on-LAN concluído." : "Wake-on-LAN FALHOU.");
  return enviado;
}
