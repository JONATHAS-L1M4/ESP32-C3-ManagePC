# ManagePC - ESP32-C3

Este projeto utiliza um **ESP32-C3** para atuar como um gerenciador remoto do seu computador Windows. Ele permite que você envie comandos diretamente através de um bot no **Telegram**, de qualquer lugar do mundo!

## 🚀 Recursos Principais
* **Ligar o PC:** Utiliza *Wake-on-LAN* (WOL) para acordar a placa de rede do seu computador remotamente.
* **Comandos SSH Seguros:** Gerencia o sistema operacional de forma nativa enviando comandos para o servidor SSH do Windows.
  * `/bloquear`: Bloqueia a tela do Windows.
  * `/desligar`: Desliga o computador de forma segura.
  * `/reiniciar`: Reinicia o sistema operacional.
  * `/suspender`: Coloca o PC em estado de hibernação/suspensão.
  * `/logoff`: Encerra a sessão do usuário atual.
* **Segurança Avançada (2FA Dinâmico):** Toda vez que um comando sensível de sistema é requisitado (como desligar ou reiniciar), o ESP32 gera um PIN numérico aleatório de 6 dígitos. Você deve responder à mensagem com esse PIN para confirmar a ação, impedindo que o PC seja desligado por acidente.

## 📂 Estrutura do Projeto
O código foi completamente refatorado e modulado em C++ para a facilidade de uso na Arduino IDE:
* `ManagePC.ino`: Arquivo principal limpo (Ponto de entrada do sistema).
* `src/config.cpp`: Central de credenciais (Senhas do Wi-Fi, Windows, Tokens do Telegram, etc). É o único arquivo que você precisa editar para configurar o projeto.
* `src/telegram_manager`: Comunicação com a API do bot e processamento da máquina de estados (Senhas 2FA).
* `src/ssh_manager`: Cliente SSH embarcado para executar scripts no Windows.
* `src/wol_manager`: Utilitário de UDP Magic Packet.
* `src/led_manager`: Feedback visual de erros (2 piscadas) ou sucesso (1 piscada longa de 2s) pelo LED da própria placa.

## 💻 Requisitos
1. [Arduino IDE](https://www.arduino.cc/en/software).
2. Pacote de placas ESP32 instalado na IDE.
3. Biblioteca **LibSSH-ESP32** instalada (busque por ewpa no Gerenciador de Bibliotecas da Arduino IDE).
4. Windows configurado com **Servidor OpenSSH** instalado e ativado (via "Recursos Opcionais" do Windows).
5. O computador deve estar conectado via cabo (Ethernet) para o recurso de ligar remoto (WOL) funcionar 100%.

## ⚙️ Como Usar
1. Abra o projeto na Arduino IDE clicando no arquivo `ManagePC.ino`.
2. Acesse a aba do arquivo `src/config.cpp` e insira as suas credenciais reais:
   - SSID e Senha do Wi-Fi da sua casa.
   - `BOT_TOKEN` e `ALLOWED_CHAT_ID` gerados pelo BotFather no Telegram.
   - Endereço MAC da placa de rede do seu PC.
   - `WINDOWS_HOST`, `WINDOWS_USER`, e `WINDOWS_PASSWORD`.
3. Conecte o ESP32-C3 via USB. Selecione a placa `ESP32C3 Dev Module` (habilite "USB CDC on Boot" se necessário) e a porta correta.
4. Clique em **Carregar**!

## 💡 Dica Importante
Lembre-se de ir até o **Gerenciador de Dispositivos** do Windows, acessar as Propriedades da sua Placa de Rede, ir na aba "Gerenciamento de Energia" e garantir que a opção *"Permitir que um Magic Packet ative o computador"* esteja ligada para o comando `/ligar` funcionar perfeitamente.
