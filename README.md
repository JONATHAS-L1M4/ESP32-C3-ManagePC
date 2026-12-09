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
- `⏰ /agendar HH:MM` - Agenda o PC para ligar automaticamente no horário informado (hora de Brasília).
- `📅 /agendamento` - Mostra o agendamento (ativo/inativo, horário, hora atual e NTP) com botão para ativar/desativar.
- `✅ /agendar_on` - Ativa o agendamento salvo.
- `⛔ /agendar_off` - Desativa o agendamento.
- `🧪 /testar_ligar` - Envia o Wake-on-LAN na hora, sem alterar o agendamento (teste do WOL e da rede).
- `🛑 /agendar_desligar HH:MM` - Agenda o desligamento do PC (*Requer PIN de 6 dígitos*).
- `📅 /agendamento_desligar` - Mostra o agendamento de desligar com botão para ativar/desativar.
- `✅ /agendar_desligar_on` - Ativa o desligamento agendado.
- `⛔ /agendar_desligar_off` - Desativa o desligamento agendado.

---

## ⏰ Agendamento de ligar o PC

O firmware pode ligar o PC sozinho em um horário definido, todos os dias, via Wake-on-LAN.

- O horário é **sempre de Brasília** (UTC-3, sem horário de verão). A hora é sincronizada via NTP em **UTC** com `a.st1.ntp.br`, `b.st1.ntp.br` e `pool.ntp.org`, e convertida para UTC-3 no firmware (o `libc` do ESP32 não possui a base IANA, então `America/Sao_Paulo` não funciona e o horário ficaria 3h adiantado).
- A sincronização acontece em segundo plano: o loop nunca fica parado esperando o NTP. Se o Wi-Fi cair, o relógio interno continua valendo e o sync se refaz sozinho.
- O horário fica salvo na memória interna (NVS) e **sobrevive a reboot**. O último disparo também é gravado, então o WOL não se repete no mesmo minuto, nem depois de reiniciar.
- Só dispara quando o NTP já entregou uma hora válida e o agendamento está ativo.
- `lastFired` é gravado como `AAAA-MM-DD HH:MM`.
- O `/status` mostra também **Próximo** e **Último** disparo de ligar, para confirmar em qual dia e horário a placa acha que está.
- A cada 5 minutos o Serial imprime uma linha `[agenda]` com hora de Brasília, NTP e o estado dos dois agendamentos.
- O Magic Packet é enviado para `255.255.255.255` **e** para o broadcast da rede local (ex.: `192.168.1.255`), em 3 rodadas. Se o envio falhar, o disparo do dia **não é consumido** e é repetido dentro da janela.
- **Janela de 10 minutos:** se o loop estava ocupado (TLS/SSH) ou o Wi-Fi voltou logo depois do horário, o WOL ainda acontece, uma única vez por dia.
- Se o Wi-Fi estiver offline no horário, o disparo **não é consumido**: ele ocorre quando a rede voltar, dentro da janela.
- A confirmação no Telegram é reenviada a cada 15 s (até 20 tentativas) se o envio falhar.
- Botões inline alternam o agendamento (`ag:on`, `ag:off`, `ag:toggle`) e só funcionam para o `ALLOWED_CHAT_ID`.

---

## 🛑 Agendamento de desligar o PC

Além de ligar, o firmware pode desligar o PC sozinho em um horário definido, todos os dias, via SSH.

- Comando `/agendar_desligar HH:MM`: cria ou atualiza o horário e já ativa. Como é uma ação crítica, exige **PIN de 6 dígitos** gerado na hora (o mesmo modelo do `/desligar` manual). A execução no horário **não** pede PIN, pois a autorização foi dada na criação.
- `/agendamento_desligar` mostra estado, horário, hora de Brasília e NTP, com botão inline para ativar/desativar (`agd:on`, `agd:off`).
- `/agendar_desligar_on` e `/agendar_desligar_off` ativam e desativam.
- O horário fica salvo na NVS (`agOffOn`, `agOffHora`, `agOffMin`, `agOffLast`) e **sobrevive a reboot**. O último disparo é gravado como `AAAA-MM-DD HH:MM`, então desliga no máximo uma vez por dia.
- **Janela de 10 minutos**, igual ao agendamento de ligar: se o loop estava ocupado, o desligamento ainda acontece uma vez.
- Se o PC estiver inacessível no SSH (desligado ou fora da rede), o disparo **não é consumido**: a placa tenta de novo dentro da janela, verificando a porta 22 a cada 20 s.
- Antes de desligar, o bot envia **"🛑 Desligamento agendado executado!"** no Telegram e só então dispara o `Stop-Computer`. Se o envio falhar, o desligamento segue mesmo assim e fica registrado no Serial.
- Os agendamentos de **ligar** e **desligar** são independentes: horários, estado e último disparo separados, sem interferência entre eles.

### 🧪 Como testar o desligamento agendado

1. Envie `/agendar_desligar HH:MM` para 2 ou 3 minutos à frente e confirme com o PIN recebido.
2. Rode `/agendamento_desligar`: deve mostrar **ATIVO**, o horário e o NTP sincronizado.
3. No horário, deve chegar "🛑 Desligamento agendado executado!" e o PC deve desligar. No Serial, procure `AGENDAMENTO DESLIGAR DISPARADO`.
4. Teste com o PC desligado: o disparo não deve ser consumido e deve ser repetido dentro da janela quando o PC voltar.
5. Reinicie o ESP32 e confirme que o horário continua salvo e não repete um desligamento já feito no dia.
6. Alterne com os botões inline e confira em `/status` os dois agendamentos.

### 💬 Estabilidade do chat

- O offset do `getUpdates` é salvo na NVS: reiniciar a placa **não reprocessa** comandos antigos.
- No primeiro boot sem offset salvo, o backlog é descartado em vez de reexecutar tudo.
- As chamadas HTTPS usam conexão keep-alive, timeout de 4 s para conectar e 8 s para ler, com uma retentativa em falha de conexão. Antes, cada mensagem abria um handshake TLS novo sem timeout.
- O LED não bloqueia mais o loop (antes eram 2 s parados a cada comando).
- A tarefa SSH usa 50 KB de stack (o exemplo oficial da LibSSH-ESP32) e timeout de 10 s; o comando tem até 15 s para concluir.

### 📶 Wi-Fi resiliente

- `conectarWiFi()` apenas inicia a conexão, sem `while` bloqueante.
- `checkWiFi()` tenta reconectar no máximo **1 vez a cada 6 segundos** (10 por minuto), indefinidamente, sem travar Telegram/NTP.
- Cada tentativa é logada no Serial com contador e tempo offline.
- Ao reconectar, o IP é logado e o aviso "Wi-Fi reconectado" é enviado uma única vez (o primeiro boot envia a mensagem de ONLINE).

### 🧪 Como testar no hardware

1. **Wi-Fi:** ligue o ESP32 com o roteador desligado, aguarde os logs de tentativa (1 a cada 6s) e religue o roteador. O Telegram deve continuar respondendo e chegar um único aviso de reconexão.
2. **Agendamento:** envie `/agendar HH:MM` para daqui a 1 ou 2 minutos. Confira `/agendamento`, desligue o PC e aguarde o horário: deve chegar o aviso e o PC deve ligar (com WOL habilitado na BIOS/placa de rede).
3. **Persistência:** reinicie o ESP32 e rode `/agendamento`; ativo e horário devem continuar salvos, sem repetir um disparo já feito no mesmo minuto.
4. **Botões:** toque em "Desativar agendamento"/"Ativar agendamento" e confirme no chat e em `/status`.
5. **Reboot no minuto:** reinicie o ESP32 dentro do minuto agendado e confirme que o WOL não dispara de novo.
6. **Confirmação:** após o WOL do agendamento deve chegar “⏰ Agendamento executado!”; se o Wi-Fi cair, a mensagem é reenviada quando a rede voltar. No Serial, procure `AGENDAMENTO DISPARADO` e `Confirmacao do agendamento enviada`.
7. **Backlog:** reinicie a placa e confirme que comandos antigos não são reexecutados nem geram uma rajada de respostas no chat.
8. **Diagnóstico do agendamento de ligar:** com o PC **ligado**, agende para 2 minutos à frente. Se chegar "⏰ Agendamento executado!", o disparo está funcionando e o problema é o despertar do PC (BIOS `ErP/EuP` ativo, Inicialização Rápida do Windows ou fonte que corta a energia do ESP32 quando o PC desliga). Se **não** chegar, veja em `/status` se o NTP está "sincronizado", se o agendamento está "ATIVO" e o que aparece em "Próximo"/"Último".
9. **Teste isolado do WOL:** `/testar_ligar` envia o pacote na hora, sem mexer no agendamento. Use com o PC desligado para validar BIOS/rede.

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
   ┣ 📜 schedule_manager  # ⏰ Agendamento diário (NVS + NTP de Brasília)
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
3. Em **Ferramentas → Partition Scheme**, selecione **Huge APP (3MB No OTA/1MB SPIFFS)**. O firmware com LibSSH passa de 1,2 MB e não cabe na partição padrão (erro `text section exceeds available space in board`). No `arduino-cli`, use `--fqbn "esp32:esp32:esp32c3:PartitionScheme=huge_app"`.
4. Escolha a porta COM correta e clique em **Carregar**!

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
