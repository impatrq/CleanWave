#include <Arduino.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include <SPI.h>
#include <LoRa.h>

// ================== LoRa SX1278 ==================
#define LORA_SCK    18
#define LORA_MISO   19
#define LORA_MOSI   23
#define LORA_SS     5
#define LORA_RST    14
#define LORA_DIO0   2

#define LORA_FREQ       433E6
#define LORA_SF         9
#define LORA_BW         125E3
#define LORA_CR         5
#define LORA_TX_POWER   17
#define LORA_SYNC_WORD  0xA5
#define NODE_ID         "ESP32_01"

bool loraOk = false;
unsigned long contadorPaquetes = 0;

// ================== Sensor de pH ==================
const int pHPin = 34;
const float VREF = 3.3;
const int ADC_RES = 4095;

float voltage7 = 2.50;   // tu valor real medido en buffer 7.00
float voltage4 = 3.10;   // tu valor real medido en buffer 4.01
float pH7 = 7.00;
float pH4 = 4.01;

float slope = (pH7 - pH4) / (voltage7 - voltage4);
float offset = pH7 - slope * voltage7;

const float pH_MIN = 6.5;
const float pH_MAX = 8.5;

const float TEMP_REFERENCIA = 25.0;
const float COEF_TEMP_PH = 0.03;

// ================== Sensor de temperatura DS18B20 ==================
OneWire oneWire(4);
DallasTemperature sensors(&oneWire);

const float TEMP_MIN = 10.0;
const float TEMP_MAX = 25.0;

// ================== Sensor de turbidez ==================
const int turbidezPin = 32;
float voltageLimpia = 1.772;
float voltageSucia  = 0.569;
const float TURBIDEZ_MAX = 20.0;

// ================== Sensor TDS ==================
#define TdsSensorPin 35
const float TDS_MV_REFERENCIA = 606.0;  // agua relativamente limpia = nivel 1

// Escala de sólidos disueltos: límite superior (mV) de cada nivel.
// A más sólidos disueltos, más conductividad y más voltaje.
const int TDS_NIVELES = 5;
const float TDS_LIMITES_MV[TDS_NIVELES - 1] = {
  TDS_MV_REFERENCIA * 1.00,  // nivel 1: <= 606 mV
  TDS_MV_REFERENCIA * 1.50,  // nivel 2: <= 909 mV
  TDS_MV_REFERENCIA * 2.00,  // nivel 3: <= 1212 mV
  TDS_MV_REFERENCIA * 2.75   // nivel 4: <= 1667 mV, nivel 5: por encima
};
const char* TDS_DESCRIPCION[TDS_NIVELES] = {
  "LIMPIA",
  "ACEPTABLE",
  "MODERADA",
  "ALTA",
  "MUY ALTA"
};
const int TDS_NIVEL_MAX_OK = 2;

// ================== Función de lectura ADC filtrada ==================
int leerADCFiltrado(int pin, int muestras = 30, bool enMilivolts = false) {
  int valores[muestras];
  for (int i = 0; i < muestras; i++) {
    valores[i] = enMilivolts ? analogReadMilliVolts(pin) : analogRead(pin);
    delay(5);
  }
  for (int i = 0; i < muestras - 1; i++) {
    for (int j = 0; j < muestras - i - 1; j++) {
      if (valores[j] > valores[j + 1]) {
        int temp = valores[j];
        valores[j] = valores[j + 1];
        valores[j + 1] = temp;
      }
    }
  }
  int descarte = muestras / 5;
  long suma = 0;
  int cuenta = 0;
  for (int i = descarte; i < muestras - descarte; i++) {
    suma += valores[i];
    cuenta++;
  }
  return suma / cuenta;
}

// ================== Compensación de pH por temperatura ==================
float compensarPHporTemp(float pHmedido, float tempActual) {
  return pHmedido + COEF_TEMP_PH * (tempActual - TEMP_REFERENCIA);
}

// ================== Nivel de sólidos disueltos (1 = limpia) ==================
int calcularNivelTDS(float milivolts) {
  for (int i = 0; i < TDS_NIVELES - 1; i++) {
    if (milivolts <= TDS_LIMITES_MV[i]) return i + 1;
  }
  return TDS_NIVELES;
}

// ================== Inicialización LoRa ==================
bool iniciarLoRa() {
  SPI.begin(LORA_SCK, LORA_MISO, LORA_MOSI, LORA_SS);
  LoRa.setPins(LORA_SS, LORA_RST, LORA_DIO0);

  if (!LoRa.begin(LORA_FREQ)) {
    return false;
  }

  LoRa.setSpreadingFactor(LORA_SF);
  LoRa.setSignalBandwidth(LORA_BW);
  LoRa.setCodingRate4(LORA_CR);
  LoRa.setTxPower(LORA_TX_POWER);
  LoRa.setSyncWord(LORA_SYNC_WORD);
  return true;
}

// ================== Envío de datos por LoRa ==================
// Formato: ID,pH,temp,turbidez%,tds_mV,nivelTDS,estado
// Ejemplo: ESP32_01,7.23,18.5,4.2,540,1,OK
void enviarDatosLoRa(float ph, float temp, float turbidez, int tdsMv, int nivelTds, bool aguaOk) {
  if (!loraOk) {
    Serial.println("[LoRa] Módulo no disponible, no se envía");
    return;
  }

  String payload = String(NODE_ID);
  payload += ",";  payload += String(ph, 2);
  payload += ",";  payload += String(temp, 1);
  payload += ",";  payload += String(turbidez, 1);
  payload += ",";  payload += String(tdsMv);
  payload += ",";  payload += String(nivelTds);
  payload += ",";  payload += aguaOk ? "OK" : "ALERTA";

  LoRa.beginPacket();
  LoRa.print(payload);
  LoRa.endPacket();

  Serial.print("[LoRa] Paquete #");
  Serial.print(contadorPaquetes);
  Serial.print(" enviado: ");
  Serial.println(payload);
  contadorPaquetes++;
}

void setup() {
  Serial.begin(115200);
  delay(1000);

  analogReadResolution(12);
  analogSetAttenuation(ADC_11db);

  sensors.begin();

  loraOk = iniciarLoRa();
  if (loraOk) {
    Serial.println("LoRa OK - transmisión activa");
  } else {
    Serial.println("ERROR: LoRa no detectado. Revisá el cableado. Los sensores siguen funcionando.");
  }
}

void loop() {
  // --- Temperatura (primero, para compensar pH y TDS después) ---
  sensors.requestTemperatures();
  float temp = sensors.getTempCByIndex(0);
  bool tempOk = (temp >= TEMP_MIN && temp <= TEMP_MAX);

  // --- pH ---
  int rawPH = leerADCFiltrado(pHPin);
  float voltagePH = rawPH * (VREF / ADC_RES);
  float pHValue = slope * voltagePH + offset;
  float pHCompensado = compensarPHporTemp(pHValue, temp);
  bool pHOk = (pHCompensado >= pH_MIN && pHCompensado <= pH_MAX);

  // --- Turbidez ---
  int rawTurbidez = leerADCFiltrado(turbidezPin);
  float voltageTurbidez = rawTurbidez * (VREF / ADC_RES);
  float turbidezPct = (voltageLimpia - voltageTurbidez) / (voltageLimpia - voltageSucia) * 100.0;
  turbidezPct = constrain(turbidezPct, 0, 100);
  bool turbidezOk = (turbidezPct <= TURBIDEZ_MAX);

  // --- TDS ---
  int tdsMilivolts = leerADCFiltrado(TdsSensorPin, 30, true);
  int nivelTDS = calcularNivelTDS(tdsMilivolts);
  bool tdsOk = (nivelTDS <= TDS_NIVEL_MAX_OK);

  // ================== Impresión de resultados ==================
  Serial.println("========================");

  Serial.print("pH -> Voltaje: ");
  Serial.print(voltagePH, 3);
  Serial.print(" V | pH (sin comp.): ");
  Serial.print(pHValue, 2);
  Serial.print(" | pH compensado: ");
  Serial.print(pHCompensado, 2);
  Serial.println(pHOk ? " -> OK" : " -> FUERA DE RANGO");

  Serial.print("Temperatura: ");
  Serial.print(temp);
  Serial.print(" °C");
  Serial.println(tempOk ? " -> OK" : " -> FUERA DE RANGO");

  Serial.print("Turbidez -> Voltaje: ");
  Serial.print(voltageTurbidez, 3);
  Serial.print(" V | Turbidez: ");
  Serial.print(turbidezPct, 1);
  Serial.print(" %");
  Serial.println(turbidezOk ? " -> OK" : " -> FUERA DE RANGO");

  Serial.print("TDS -> Voltaje: ");
  Serial.print(tdsMilivolts);
  Serial.print(" mV | Nivel: ");
  Serial.print(nivelTDS);
  Serial.print("/");
  Serial.print(TDS_NIVELES);
  Serial.print(" (");
  Serial.print(TDS_DESCRIPCION[nivelTDS - 1]);
  Serial.print(")");
  Serial.println(tdsOk ? " -> OK" : " -> FUERA DE RANGO");

  // ================== Diagnóstico general ==================
  bool aguaOk = pHOk && tempOk && turbidezOk && tdsOk;
  Serial.print("Estado general del agua: ");
  Serial.println(aguaOk ? "BUENO" : "CONTAMINADA / FUERA DE PARAMETROS");

  // ================== Transmisión LoRa ==================
  enviarDatosLoRa(pHCompensado, temp, turbidezPct, tdsMilivolts, nivelTDS, aguaOk);

  Serial.println("========================");

  delay(2000);
}