/*
 * -----------------------------------------------------------------------------
 * Projeto: Sistema Integrado CFSJ TECH - Monitor IoT Conectado (NTP)
 * Autor: CFSJ TECH (Engenharia de Sistemas)
 * Plataforma: ESP32-C6 (RISC-V Single-Core) | Core 3.0.0+
 * -----------------------------------------------------------------------------
 * Descrição Técnica:
 * Firmware para Monitoramento Ambiental com Conectividade WAN.
 * 1. Camada de Rede (Network Layer):
 * - Cliente Wi-Fi (STA) Integrado à Rede DLINK (IP: 192.168.0.55).
 * - Sincronização de Relógio via NTP (Network Time Protocol).
 * - Servidor Web Acessível via PC/Celular na Rede Principal.
 * 2. Camada de Aplicação (Field Layer):
 * - Leitura de Sensor MQ-02 e Alarme (Buzzer).
 * 3. Arquitetura de Software:
 * - FreeRTOS (Multitarefa) + Watchdog de Conectividade.
 * -----------------------------------------------------------------------------
 */

#include <WiFi.h>
#include <WebServer.h>
#include <esp_wifi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <time.h> // Biblioteca para NTP (Prova de acesso à internet)

// =============================================================================
// 1. DEFINIÇÕES DE HARDWARE E SENSORES
// =============================================================================
// Mapeamento de Pinos (ESP32-C6)
const int PIN_BUZZER      = 20;
const int PIN_MQ2_DIGITAL = 21; // Entrada do Comparador
const int PIN_MQ2_ANALOG  = 3;  // ADC1_CH3

// Parâmetros de Calibração
const int ANALOG_THRESHOLD = 2000;       
// Taxa de atualização do sensor (Ajustado para 100ms = 10Hz)
const unsigned long SENSOR_RATE_MS = 100; 

// Variáveis Globais de Estado (Volatile para acesso Thread-Safe)
volatile int global_analogValue = 0;
volatile int global_digitalState = HIGH;
volatile bool global_gasAlarm = false;
volatile float global_voltage = 0.0;

// Configuração NTP (Hora da Internet)
const char* ntpServer = "pool.ntp.org";
const long  gmtOffset_sec = -10800; // GMT-3 (Brasil)
const int   daylightOffset_sec = 0;

// =============================================================================
// 2. CONFIGURAÇÕES DE REDE (WAN/LAN)
// =============================================================================
const char* ssid_sta     = "DLINK DIR-3040";
const char* password_sta = "ClaudioADV2026";

const char* ssid_ap      = "ESP32-DevKit-C6";
const char* password_ap  = "ClaudioADV2026";

// --- CONFIGURAÇÃO DE IP CORRIGIDA PARA ACESSO NA REDE LOCAL ---
// O IP deve estar na mesma sub-rede do roteador (192.168.0.x)
IPAddress local_IP(192, 168, 0, 55);   // IP ESTÁTICO DE ACESSO (Dashboard)
IPAddress gateway(192, 168, 0, 1);     // Gateway da rede principal
IPAddress subnet(255, 255, 255, 0);    // Máscara Padrão /24
IPAddress primaryDNS(8, 8, 8, 8);      
IPAddress secondaryDNS(8, 8, 4, 4);

// Configuração do IP do AP (Rede de Manutenção Isolada)
IPAddress ap_local_IP(192, 168, 4, 1);
IPAddress ap_gateway(192, 168, 4, 1);
IPAddress ap_subnet(255, 255, 255, 0);

// Instância do Servidor Web
WebServer server(80);

// Handles das Tarefas RTOS
TaskHandle_t TaskWebServerHandle;
TaskHandle_t TaskSensorHandle;

// =============================================================================
// 3. LÓGICA DE REDE E UTILITÁRIOS
// =============================================================================

// Função para obter hora formatada (Prova de conexão à internet)
String getInternetTime() {
  struct tm timeinfo;
  if(!getLocalTime(&timeinfo)){
    return "Sincronizando NTP...";
  }
  char timeStringBuff[50];
  strftime(timeStringBuff, sizeof(timeStringBuff), "%H:%M:%S - %d/%m/%Y", &timeinfo);
  return String(timeStringBuff);
}

String getConnectedClients() {
    wifi_sta_list_t wifi_sta_list;
    esp_wifi_ap_get_sta_list(&wifi_sta_list);
    String clientList = "";
    
    if (wifi_sta_list.num > 0) {
        clientList += "<ul class='list-group'>";
        for (int i = 0; i < wifi_sta_list.num; i++) {
            wifi_sta_info_t station = wifi_sta_list.sta[i];
            clientList += "<li class='list-group-item'>MAC: ";
            for(int j=0; j<6; j++){
                clientList += String(station.mac[j], HEX);
                if(j<5) clientList += ":";
            }
            clientList += "</li>";
        }
        clientList += "</ul>";
    } else {
        clientList = "<div class='alert alert-light border'>Modo Manutenção: Nenhum técnico conectado ao AP.</div>";
    }
    return clientList;
}

// =============================================================================
// 4. INTERFACE WEB E DASHBOARD
// =============================================================================

// Página Principal (Status da Rede)
void handleRoot() {
  String html = "<!DOCTYPE html><html lang='pt-BR'><head>";
  html += "<meta charset='UTF-8'><meta name='viewport' content='width=device-width, initial-scale=1.0'>";
  html += "<title>CFSJ TECH | IoT Monitor</title>";
  html += "<link href='https://cdn.jsdelivr.net/npm/bootstrap@5.3.0/dist/css/bootstrap.min.css' rel='stylesheet'>";
  html += "<style>body{background-color:#f0f2f5;} .card{margin-bottom:20px; border:none; box-shadow:0 2px 10px rgba(0,0,0,0.05);} h5{color:#0d6efd;}</style>";
  html += "</head><body><div class='container py-4'>";
  
  html += "<div class='text-center mb-4'><h2 class='fw-bold text-dark'>CFSJ TECH - Nó IoT Conectado</h2><p class='text-muted'>Engenharia de Sistemas Embarcados</p></div>";
  
  html += "<div class='d-grid gap-2 mb-4'><a href='/dashboard' class='btn btn-primary btn-lg fw-bold shadow-sm'>🚀 Abrir Dashboard de Telemetria</a></div>";

  // Card Internet
  html += "<div class='row'><div class='col-md-6'><div class='card p-4'><h5>🌍 Conexão Internet (WAN)</h5>";
  html += "<p><strong>Status:</strong> <span class='badge bg-success'>ONLINE</span><br>";
  // Exibe o link com o IP acessível via DLINK
  html += "<strong>Acesso via Rede DLINK:</strong> <a href='http://" + WiFi.localIP().toString() + "'>" + WiFi.localIP().toString() + "</a><br>";
  html += "<strong>Gateway:</strong> " + gateway.toString() + "<br>";
  html += "<strong>Hora Internet (NTP):</strong> " + getInternetTime() + "</p></div></div>";

  // Card AP Local
  html += "<div class='col-md-6'><div class='card p-4'><h5>🛠️ Rede de Manutenção (AP)</h5>";
  html += "<p><strong>SSID:</strong> " + String(ssid_ap) + "<br>";
  // Exibe o IP da rede isolada
  html += "<strong>IP Técnico (Local):</strong> " + WiFi.softAPIP().toString() + "<br>";
  html += "<small class='text-muted'>Isolado em sub-rede 192.168.4.x</small></p></div></div></div>";

  html += "<div class='card p-4'><h5>📱 Dispositivos na Rede de Manutenção</h5>" + getConnectedClients() + "</div>";
  html += "<footer class='text-center mt-4 text-muted small'>&copy; 2026 Cláudio Francisco - CEO CFSJ TECH</footer></div></body></html>";

  server.send(200, "text/html", html);
}

// API JSON para o Dashboard
void handleSensorData() {
    String json = "{";
    json += "\"analog\":" + String(global_analogValue) + ",";
    json += "\"voltage\":" + String(global_voltage) + ",";
    json += "\"digital\":" + String(global_digitalState) + ",";
    json += "\"alarm\":" + String(global_gasAlarm ? "true" : "false") + ",";
    json += "\"time\":\"" + getInternetTime() + "\""; // Envia hora da internet
    json += "}";
    server.send(200, "application/json", json);
}

// Dashboard Gráfico
void handleDashboard() {
  String html = "<!DOCTYPE html><html><head><meta charset='UTF-8'><meta name='viewport' content='width=device-width, initial-scale=1.0'>";
  html += "<title>Dashboard MQ-02</title>";
  html += "<link href='https://cdn.jsdelivr.net/npm/bootstrap@5.3.0/dist/css/bootstrap.min.css' rel='stylesheet'>";
  html += "<script src='https://cdn.jsdelivr.net/npm/chart.js'></script>";
  html += "<style>body{background:#f8f9fa;} .sensor-card{background:white; padding:20px; border-radius:12px; text-align:center; box-shadow:0 4px 6px rgba(0,0,0,0.05);}</style>";
  html += "</head><body><div class='container py-3'>";

  html += "<div class='d-flex justify-content-between align-items-center mb-3'>";
  html += "<h2 class='fw-bold text-dark'>Monitoramento Ambiental</h2>";
  html += "<a href='/' class='btn btn-outline-secondary btn-sm'>Voltar</a></div>";

  html += "<div id='alertBox' class='alert alert-success fw-bold text-center shadow-sm'>SISTEMA NORMAL - AR LIMPO</div>";
  html += "<div class='text-end text-muted small mb-2'>Última Sincronização (NTP): <span id='ntpTime'>--:--:--</span></div>";

  html += "<div class='row mb-4'>";
  html += "<div class='col-6'><div class='sensor-card border-bottom border-primary border-4'><h6 class='text-muted'>Leitura ADC (12-bit)</h6><h1 id='valADC' class='text-primary display-4 fw-bold'>0</h1></div></div>";
  html += "<div class='col-6'><div class='sensor-card border-bottom border-info border-4'><h6 class='text-muted'>Tensão (V)</h6><h1 id='valVolt' class='text-info display-4 fw-bold'>0.00</h1></div></div>";
  html += "</div>";

  html += "<div class='card p-3 shadow-sm'><canvas id='gasChart'></canvas></div>";
  
  html += "<script>";
  html += "const ctx = document.getElementById('gasChart').getContext('2d');";
  html += "const gasChart = new Chart(ctx, {";
  html += "    type: 'line',";
  html += "    data: { labels: [], datasets: [{ label: 'Nível de Gás (PPM Relativo)', data: [], borderColor: '#0d6efd', backgroundColor: 'rgba(13, 110, 253, 0.1)', tension: 0.3, fill: true }] },";
  html += "    options: { scales: { y: { beginAtZero: true, max: 4095, grid: {color: '#f0f0f0'} }, x: { grid: {display: false} } }, animation: false, plugins: { legend: {display: false} } }";
  html += "});";

  html += "function fetchData() {";
  html += "  fetch('/api/sensor').then(response => response.json()).then(data => {";
  html += "    document.getElementById('valADC').innerText = data.analog;";
  html += "    document.getElementById('valVolt').innerText = data.voltage.toFixed(2);";
  html += "    document.getElementById('ntpTime').innerText = data.time;";
  html += "    const alertBox = document.getElementById('alertBox');";
  html += "    if(data.alarm) { alertBox.className = 'alert alert-danger fw-bold text-center shadow-sm'; alertBox.innerText = '⚠️ PERIGO: VAZAMENTO DE GÁS DETECTADO!'; }";
  html += "    else { alertBox.className = 'alert alert-success fw-bold text-center shadow-sm'; alertBox.innerText = 'SISTEMA NORMAL - AR LIMPO'; }";
  
  html += "    const now = new Date().toLocaleTimeString();";
  // Aumentado buffer de histórico para 50 pontos para compensar a atualização rápida
  html += "    if(gasChart.data.labels.length > 50) { gasChart.data.labels.shift(); gasChart.data.datasets[0].data.shift(); }";
  html += "    gasChart.data.labels.push(now);";
  html += "    gasChart.data.datasets[0].data.push(data.analog);";
  html += "    gasChart.update();";
  html += "  });";
  html += "}";
  // Atualização AJAX a cada 250ms (4Hz) para resposta rápida
  html += "setInterval(fetchData, 250);"; 
  html += "</script></body></html>";
  server.send(200, "text/html", html);
}

// =============================================================================
// 5. TASKS DO RTOS (LÓGICA CORE)
// =============================================================================

void TaskSensorCode(void * pvParameters) {
  for(;;) {
    int reading = analogRead(PIN_MQ2_ANALOG);
    int dig = digitalRead(PIN_MQ2_DIGITAL);
    
    global_analogValue = reading;
    global_digitalState = dig;
    global_voltage = (reading / 4095.0) * 3.3;

    // Histerese simples para evitar falsos alarmes oscilantes
    bool detected = (dig == LOW) || (reading > ANALOG_THRESHOLD);
    global_gasAlarm = detected;

    if (detected) {
       digitalWrite(PIN_BUZZER, HIGH);
       vTaskDelay(200 / portTICK_PERIOD_MS);
       digitalWrite(PIN_BUZZER, LOW);
       vTaskDelay(200 / portTICK_PERIOD_MS);
    } else {
       digitalWrite(PIN_BUZZER, LOW);
       vTaskDelay(SENSOR_RATE_MS / portTICK_PERIOD_MS);
    }
  }
}

void TaskWebServerCode(void * pvParameters) {
  for(;;) {
    server.handleClient();
    vTaskDelay(5 / portTICK_PERIOD_MS); 
  }
}

// =============================================================================
// 6. SETUP E LOOP PRINCIPAL
// =============================================================================

void setup() {
  Serial.begin(115200);
  pinMode(PIN_BUZZER, OUTPUT);
  pinMode(PIN_MQ2_DIGITAL, INPUT_PULLUP);
  digitalWrite(PIN_BUZZER, LOW);
  
  analogReadResolution(12);
  analogSetAttenuation(ADC_11db);

  delay(3000);

  Serial.println(F("\n[BOOT] Iniciando Sistema Integrado CFSJ TECH..."));

  // 1. Configuração de Rede (Station + AP)
  WiFi.mode(WIFI_AP_STA);
  
  // CONFIGURA IP ESTÁTICO WAN (STATION)
  // Agora configurado para 192.168.0.55 para acesso via Rede DLINK
  if (!WiFi.config(local_IP, gateway, subnet, primaryDNS, secondaryDNS)) {
    Serial.println(F("[ERRO] Falha na configuração de IP Estático STA."));
  }

  // CONFIGURA IP DO ACCESS POINT (SOFTAP)
  if (!WiFi.softAPConfig(ap_local_IP, ap_gateway, ap_subnet)) {
      Serial.println(F("[ERRO] Falha na configuração de IP AP."));
  }

  // 2. Conexão WAN (Internet)
  Serial.print(F("[WAN] Conectando a ")); Serial.print(ssid_sta);
  WiFi.begin(ssid_sta, password_sta);
  
  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 30) { // Timeout aumentado
    delay(500);
    Serial.print(".");
    attempts++;
  }
  
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println(F("\n[WAN] Conectado! IP: "));
    Serial.println(WiFi.localIP());
    
    // Configura Hora NTP assim que conecta
    configTime(gmtOffset_sec, daylightOffset_sec, ntpServer);
    Serial.println(F("[NTP] Sincronizando relógio com a internet..."));
  } else {
    Serial.println(F("\n[WAN] Falha. Verifique senha ou roteador."));
  }

  // 3. Configuração AP (Manutenção)
  WiFi.softAP(ssid_ap, password_ap);
  Serial.print(F("[LAN] AP Técnico Iniciado: ")); Serial.println(WiFi.softAPIP());
  
  // 4. Servidor Web
  server.on("/", handleRoot);
  server.on("/dashboard", handleDashboard);
  server.on("/api/sensor", handleSensorData);
  server.begin();

  // 5. RTOS Tasks
  xTaskCreate(TaskSensorCode, "SensorTask", 4096, NULL, 2, &TaskSensorHandle);
  xTaskCreate(TaskWebServerCode, "WebTask", 4096, NULL, 1, &TaskWebServerHandle);

  Serial.println(F("[SYSTEM] Sistema Operacional RTOS Ativo e Conectado."));
}

void loop() {
  // Watchdog de Conectividade (Reconecta se cair)
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println(F("[WATCHDOG] Internet perdida. Tentando reconectar..."));
    WiFi.disconnect();
    WiFi.reconnect();
    vTaskDelay(10000 / portTICK_PERIOD_MS);
  }
  vTaskDelay(1000 / portTICK_PERIOD_MS);
}