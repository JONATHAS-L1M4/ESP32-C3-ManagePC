<div align="center">
  <img src="https://cdn-icons-png.flaticon.com/512/841/841110.png" alt="ManagePC Logo" width="120" />

  # 🖥️ ManagePC - ESP32-C3
  
  **Controle total do seu PC Windows via Telegram, de qualquer lugar do mundo!**

  [![C++](https://img.shields.io/badge/C++-00599C?style=for-the-badge&logo=c%2B%2B&logoColor=white)]()
  [![ESP32](https://img.shields.io/badge/ESP32-E7352C?style=for-the-badge&logo=espressif&logoColor=white)]()
  [![Telegram](https://img.shields.io/badge/Telegram-2CA5E0?style=for-the-badge&logo=telegram&logoColor=white)]()
  [![Windows](https://img.shields.io/badge/Windows-0078D6?style=for-the-badge&logo=windows&logoColor=white)]()
</div>

---

## 📖 Sobre o Projeto

O **ManagePC** transforma um **ESP32-C3** em um assistente de gerenciamento remoto altamente seguro para o seu computador Windows. Através de um bot privado no **Telegram**, você pode ligar, desligar, reiniciar e gerenciar seu PC de forma simples e segura, tudo pela palma da sua mão.

## ✨ Recursos Principais

| Recurso | Descrição |
|---|---|
| ⚡ **Wake-on-LAN (WOL)** | Liga o seu computador remotamente enviando pacotes mágicos (*Magic Packet*) pela rede local. |
| 🛡️ **SSH Nativo Seguro** | Envia comandos diretamente para o servidor OpenSSH do Windows, sem precisar de apps de terceiros rodando no PC. |
| 🔒 **Segurança 2FA Dinâmica** | Comandos críticos (desligar, reiniciar) exigem confirmação via **PIN de 6 dígitos** gerado dinamicamente para evitar toques acidentais ou acessos indesejados. |
| 🚦 **Feedback Visual LED** | O LED nativo da placa pisca para indicar erros ou sucesso das operações (ex: 1 piscada longa de sucesso, 2 curtas de erro). |

### 🛠️ Comandos Suportados no Telegram:
- `🟢 /ligar` - Acorda o PC (WOL).
- `🔒 /bloquear` - Bloqueia a tela do Windows (`Win + L`).
- `🔴 /desligar` - Desliga o computador de forma segura (*Requer PIN*).
- `🔄 /reiniciar` - Reinicia o sistema operacional (*Requer PIN*).
- `💤 /suspender` - Coloca o PC em estado de hibernação/suspensão.
- `👤 /logoff` - Encerra a sessão do usuário atual.

---

## 📂 Estrutura do Projeto

O código foi arquitetado e modulado em **C++** orientado a objetos para garantir máxima performance, estabilidade e facilidade de manutenção:

```text
📦 ESP32-C3-ManagePC
 ┣ 📜 ManagePC.ino        # Ponto de entrada limpo e organizado do sistema
 ┗ 📂 src
   ┣ 📜 config.cpp        # 🔑 Central de credenciais (ÚNICO arquivo a ser editado!)
   ┣ 📜 wifi_manager      # 🌐 Gerenciamento e reconexão automática do Wi-Fi
   ┣ 📜 telegram_manager  # 🤖 API do Telegram e máquina de estados para 2FA
   ┣ 📜 ssh_manager       # 💻 Cliente SSH embarcado para automação no Windows
   ┣ 📜 wol_manager       # 🚀 Utilitário UDP para pacotes Wake-on-LAN
   ┗ 📜 led_manager       # 💡 Controle do LED onboard para feedback visual
```

---

## 💻 Requisitos

Para colocar este projeto para rodar, você precisará de:

1. **Hardware:** Placa com chip ESP32-C3 (ou superior).
2. **Software:** [Arduino IDE](https://www.arduino.cc/en/software).
3. **Placas:** Pacote oficial do `esp32` instalado na IDE.
4. **Bibliotecas Necessárias:** 
   - `LibSSH-ESP32` (Busque por "ewpa" no Gerenciador de Bibliotecas).
5. **Configuração do Windows:**
   - **Servidor OpenSSH** instalado e ativado (Configurações > Aplicativos > Recursos Opcionais).
   - O computador deve estar conectado via **Cabo Ethernet** para o Wake-on-LAN funcionar perfeitamente.

---

## ⚙️ Instalação e Uso

### 1. Preparando o Ambiente
Faça o clone ou baixe este repositório e abra o arquivo `ManagePC.ino` na Arduino IDE.

### 2. Configurando as Credenciais
Navegue até a aba do arquivo `src/config.cpp` e insira as suas configurações reais:
- 🛜 **SSID e Senha** da sua rede Wi-Fi.
- 🤖 **BOT_TOKEN** (gerado no BotFather) e **ALLOWED_CHAT_ID** (seu ID numérico do Telegram).
- 🌐 **Endereço MAC** da placa de rede do seu PC.
- 🔑 **Host, Usuário e Senha** de login do Windows (para o acesso SSH).

### 3. Compilando e Carregando
1. Conecte seu ESP32-C3 via cabo USB ao PC.
2. Na IDE, selecione a placa: `ESP32C3 Dev Module`.
   > *Dica: Dependendo da placa, pode ser necessário habilitar "USB CDC on Boot" no menu Tools.*
3. Escolha a porta COM correta e clique em **Carregar**!

---

## 💡 Dicas Importantes

> [!IMPORTANT]
> **Para o comando `/ligar` funcionar adequadamente:**  
> Vá no **Gerenciador de Dispositivos** do Windows -> Propriedades da sua Placa de Rede -> Aba *Gerenciamento de Energia* -> Ative a opção: **"Permitir que este dispositivo acorde o computador"** e **"Permitir que apenas um Magic Packet acorde o computador"**.
> Além disso, algumas placas-mãe requerem que o "Wake on LAN" ou "Power on By PCIE/MAC" seja ativado na **BIOS**.

---
<div align="center">
  <i>Criado para facilitar a vida e proteger o acesso ao seu PC.</i><br>
  <strong>Divirta-se codificando! 🚀</strong>
</div>
