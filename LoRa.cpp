#include <Arduino.h>
#include <SPI.h>
#include <LoRa.h>

#define LORA_SCK    18
#define LORA_MISO   19
#define LORA_MOSI   23
#define LORA_SS     5
#define LORA_RST    14
#define LORA_DIO0   2

int contador = 0;

void setup() {
    Serial.begin(115200);
    delay(1000);

    SPI.begin(LORA_SCK, LORA_MISO, LORA_MOSI, LORA_SS);
    LoRa.setPins(LORA_SS, LORA_RST, LORA_DIO0);

    if (!LoRa.begin(433E6)) {
        Serial.println("ERROR: LoRa no detectado. Revisá el cableado.");
        while (true);   // se queda acá si no hay módulo
    }

    LoRa.setSpreadingFactor(9);
    LoRa.setSignalBandwidth(125E3);
    LoRa.setCodingRate4(5);
    LoRa.setTxPower(17);
    LoRa.setSyncWord(0xA5);

    Serial.println("LoRa OK — iniciando transmisión de prueba");
}

void loop() {
    Serial.print("Enviando paquete #");
    Serial.println(contador);

    LoRa.beginPacket();
    LoRa.print("PING:");
    LoRa.print(contador);
    LoRa.endPacket();

    Serial.println("Enviado OK");
    contador++;
    delay(3000);
}