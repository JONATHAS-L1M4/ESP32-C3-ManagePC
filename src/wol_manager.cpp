#include "wol_manager.h"
#include "config.h"
#include <WiFiUdp.h>

WiFiUDP udp;

void initWOL() {
  udp.begin(WOL_PORT);
}

void enviarWakeOnLan() {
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

  // Envia o Magic Packet 3 vezes
  for (int tentativa = 0; tentativa < 3; tentativa++) {
    udp.beginPacket(IPAddress(255, 255, 255, 255), WOL_PORT);
    udp.write(packet, sizeof(packet));
    udp.endPacket();

    Serial.print("Magic Packet ");
    Serial.print(tentativa + 1);
    Serial.println(" enviado.");

    delay(100);
  }

  Serial.println("Wake-on-LAN concluído.");
}
