# Sistema Integrado de Monitoramento Ambiental IoT (ESP32-C6)

![C++](https://img.shields.io/badge/C++-00599C?style=for-the-badge&logo=c%2B%2B&logoColor=white)
![Espressif](https://img.shields.io/badge/ESP32--C6-E7352C?style=for-the-badge&logo=espressif&logoColor=white)
![FreeRTOS](https://img.shields.io/badge/FreeRTOS-20232A?style=for-the-badge&logo=rtos&logoColor=white)

## Resumo Executivo
Este repositório documenta o firmware de um nó de telemetria IoT de alta disponibilidade, focado no monitoramento ambiental de gases inflamáveis (sensor MQ-02). Desenvolvido para a arquitetura **RISC-V Single-Core (ESP32-C6)**, o sistema utiliza **FreeRTOS** para o gerenciamento determinístico de múltiplas tarefas e implementa uma topologia de rede de dupla camada, garantindo tanto a conectividade WAN/LAN quanto uma interface isolada para manutenção técnica.



## Arquitetura do Sistema

O projeto foi concebido sob a ótica da Engenharia de Sistemas Embarcados, segmentando as responsabilidades em camadas distintas:

### 1. Camada de Rede e Infraestrutura de TI
A infraestrutura de comunicação foi projetada para resiliência e redundância operacional:
* **Modo Station (STA):** Conexão com a rede principal (WAN/LAN) operando com IP estático (`192.168.0.55`) para integração com o gateway e sincronização de tempo via protocolo NTP (`pool.ntp.org`).
* **Modo Access Point (AP):** Criação simultânea de uma sub-rede isolada (`192.168.4.1`) destinada exclusivamente a diagnósticos e manutenções técnicas locais, operando independentemente da infraestrutura primária.
* **Watchdog de Conectividade:** Rotina de supervisão que monitora o estado da rede principal e executa reconexões automáticas em caso de falha, garantindo a continuidade do serviço.

### 2. Camada de Aplicação e Telemetria (Field Layer)
* **Aquisição de Dados:** Leitura analógica (12-bit ADC) e digital do sensor de gás MQ-02.
* **Tratamento de Sinais:** Conversão de valores ADC para tensão real e aplicação de histerese por software para mitigar oscilações e falsos positivos no acionamento do alarme.
* **Acesso a Dados Thread-Safe:** Utilização de variáveis globais declaradas como `volatile` para garantir a integridade dos dados compartilhados entre as tarefas concorrentes do RTOS.

### 3. Interface e Visualização
* **Servidor Web Embarcado:** Hospedado no próprio microcontrolador, fornecendo páginas HTML estilizadas com Bootstrap.
* **Dashboard em Tempo Real:** Interface assíncrona baseada em AJAX e Chart.js que consome uma API REST interna (`/api/sensor`) a 4Hz para plotagem gráfica do nível de gás relativo e status do sistema.

## Estrutura do FreeRTOS

O processamento é distribuído em tarefas independentes, otimizando o uso da CPU:

| Tarefa | Prioridade | Stack Size | Descrição Técnica |
| :--- | :--- | :--- | :--- |
| `TaskSensorCode` | 2 (Alta) | 4096 bytes | Loop de controle hard-real-time responsável pela amostragem do sensor a 10Hz e acionamento do hardware de alarme (buzzer). |
| `TaskWebServerCode` | 1 (Baixa)| 4096 bytes | Tratamento das requisições HTTP entrantes e processamento do tráfego de rede (soft-real-time). |

## Diagrama de Pinos (Pinout)

| Componente | Pino ESP32-C6 | Função |
| :--- | :--- | :--- |
| **MQ-02 (Analógico)** | `GPIO 3` (ADC1_CH3) | Aquisição de nível relativo de gás (0-3.3V) |
| **MQ-02 (Digital)** | `GPIO 21` | Gatilho digital do comparador (Input Pullup) |
| **Buzzer** | `GPIO 20` | Acionamento do alarme sonoro (Output) |

## Pré-requisitos e Dependências

* **Hardware:** Placa de desenvolvimento baseada no ESP32-C6, Sensor MQ-02, Buzzer 3.3V/5V.
* **Software:** Arduino IDE com ESP32 Core versão 3.0.0 ou superior.
* **Bibliotecas Embutidas Utilizadas:** `<WiFi.h>`, `<WebServer.h>`, `<esp_wifi.h>`, `<freertos/FreeRTOS.h>`, `<time.h>`.

## Configuração e Implantação

1. Clone este repositório para o seu ambiente de desenvolvimento.
2. Abra o arquivo fonte na sua IDE.
3. Localize a seção **`2. CONFIGURAÇÕES DE REDE (WAN/LAN)`** no código fonte.
4. Altere as credenciais `ssid_sta` e `password_sta` para corresponderem à sua infraestrutura de rede local.
5. Ajuste os parâmetros de `local_IP` e `gateway` para refletirem a sub-rede do seu roteador principal.
6. Compile e carregue o firmware para o ESP32-C6.
7. Acesse o sistema via navegador através do IP configurado (`http://192.168.0.55`) ou conecte-se à rede de manutenção (`ESP32-DevKit-C6`).

---
**Data de Atualização:** Fevereiro de 2026.
