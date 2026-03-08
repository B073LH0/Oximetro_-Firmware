/* * PROJETO: Nodo Sensor Neonatal (Oximetria e Segurança Térmica)
 * TCC: Engenharia Biomédica - Daniel Botelho Silveira
 * DATA: 21/02/2026 | VERSÃO: 2.0 (Corrigida e Modular)
 */

#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include "MAX30105.h"           // Biblioteca SparkFun para o chip MAX30102
#include "spo2_algorithm.h"     // Algoritmo oficial da Maxim

// --- Definições de Pinos (Conforme seu Esquemático Final) ---
#define OLED_SDA 4
#define OLED_SCL 15
#define OLED_RST 16

#define SENSOR_SDA 32           // Pino 32 no seu Heltec 
#define SENSOR_SCL 33           // Pino 33 no seu Heltec 
#define SENSOR_INT 13           // Pino 20 no seu Heltec 

#define PIN_RED_FLAG 25         // Alerta 
#define PIN_GREEN_FLAG 12       // Status OK 
#define PIN_NTC 36              // Temperatura da Bateria 
#define PIN_BAT_LEVEL 37        // Nível da Bateria 

// --- Instâncias e Buffers ---
Adafruit_SSD1306 display(128, 64, &Wire, OLED_RST);
MAX30105 particleSensor;

uint32_t irBuffer[100];         // Dados infravermelhos (18 bits)
uint32_t redBuffer[100];        // Dados vermelhos (18 bits)
int32_t bufferLength = 100;     
int32_t spo2;                   // Valor final de Saturação
int8_t validSPO2;               // Flag de validade
int32_t heartRate;              // Valor final de Batimentos
int8_t validHeartRate;          // Flag de validade

// --- 1. Módulo de Inicialização de Hardware ---
void setupHardware() {
  Serial.begin(115200);
  pinMode(PIN_RED_FLAG, OUTPUT);
  pinMode(PIN_GREEN_FLAG, OUTPUT);
  pinMode(OLED_RST, OUTPUT);
  digitalWrite(OLED_RST, HIGH); // Habilita o display do Heltec
  
  // Inicializa barramento para a Tela
  Wire.begin(OLED_SDA, OLED_SCL);
  
  // Inicializa barramento para o Sensor (Wire1 - Exclusivo do ESP32)
  Wire1.begin(SENSOR_SDA, SENSOR_SCL, 400000); 
}

// --- 2. Módulo de Display OLED (Correção do printf) ---
void initDisplay() {
  if(!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    Serial.println(F("Erro: OLED não encontrado"));
    for(;;);
  }
  display.clearDisplay();
  display.setTextColor(WHITE);
  display.setTextSize(1);
  display.setCursor(0,0);
  display.println("TCC Daniel Botelho");
  display.println("Hardware Iniciado...");
  display.display();
}

// --- 3. Módulo do Sensor MAX30102 ---
void setupMAX30102() {
  if (!particleSensor.begin(Wire1, I2C_SPEED_FAST)) {
    Serial.println(F("Erro: Sensor MAX30102 não encontrado"));
    display.setCursor(0,20);
    display.println("Erro: Sensor OFF");
    display.display();
  } else {
    // Configurações otimizadas para monitoramento neonatal 
    byte ledBrightness = 100; 
    byte sampleAverage = 4; 
    byte ledMode = 2; 
    byte sampleRate = 100; 
    int pulseWidth = 411; 
    int adcRange = 4096; 

    particleSensor.setup(ledBrightness, sampleAverage, ledMode, sampleRate, pulseWidth, adcRange);
  }
}

// --- 4. Módulo de Gestão Energética (Bateria e NTC) ---
float readBatteryTemp() {
  int raw = analogRead(PIN_NTC);
  if(raw == 0) return 0;
  // Conversão Steinhart-Hart para NTC 10k 
  float voltage = raw * (3.3 / 4095.0);
  float res = (10000 * voltage) / (3.3 - voltage);
  float temp = 1.0 / (1.0 / 298.15 + log(res / 10000.0) / 3950.0);
  return temp - 273.15;
}

float readBatteryVoltage() {
  int raw = analogRead(PIN_BAT_LEVEL);
  // Cálculo baseado no divisor 100k/100k 
  return (raw * (3.3 / 4095.0)) * 2.0;
}

// --- 5. Módulo de Interface Visual (Leds e Tela) ---
void updateInterface(int hr, int ox, float vbat, float tbat) {
  display.clearDisplay();
  display.setCursor(0,0);
  display.setTextSize(1);
  
  // Linha de Status (Bateria e Temperatura)
  display.print("B: "); display.print(vbat, 1); display.print("V | ");
  display.print("T: "); display.print(tbat, 1); display.println("C");
  
  display.drawLine(0, 12, 128, 12, WHITE);
  
  // Dados Biométricos
  display.setCursor(0, 25);
  display.setTextSize(2);
  display.print("BPM: "); 
  if(validHeartRate) display.println(hr); else display.println("--");
  
  display.setCursor(0, 48);
  display.print("SpO2: "); 
  if(validSPO2) { display.print(ox); display.print("%"); } else { display.println("--%"); }
  
  display.display();

  // Lógica de Leds (Flags) 
  if (tbat > 45.0 || (validSPO2 && ox < 90)) {
    digitalWrite(PIN_RED_FLAG, HIGH);
    digitalWrite(PIN_GREEN_FLAG, LOW);
  } else if (validSPO2) {
    digitalWrite(PIN_RED_FLAG, LOW);
    digitalWrite(PIN_GREEN_FLAG, HIGH);
  }
}

// --- Execução Principal ---
void setup() {
  setupHardware();
  initDisplay();
  
  // SE ESTIVER SEM O SENSOR AGORA, COMENTE A LINHA ABAIXO:
  setupMAX30102(); 
}

void loop() {
  //float v = readBatteryVoltage();
  //float t = readBatteryTemp();
  // --- ADICIONE ESTAS DUAS LINHAS (Valores "fictícios" para não bugar a tela) ---
  float v = 3.3; // Simulando alimentação estável via USB
  float t = 25.0; // Simulando temperatura ambiente segura



  // Coleta do Buffer de Amostras
  for (byte i = 0 ; i < bufferLength ; i++) {
    while (particleSensor.available() == false) particleSensor.check();
    redBuffer[i] = particleSensor.getRed();
    irBuffer[i] = particleSensor.getIR();
    particleSensor.nextSample();
  }

  // Processamento do Algoritmo da Maxim
  maxim_heart_rate_and_oxygen_saturation(irBuffer, bufferLength, redBuffer, &spo2, &validSPO2, &heartRate, &validHeartRate);

  // Atualização das interfaces
  updateInterface(heartRate, spo2, v, t);
}