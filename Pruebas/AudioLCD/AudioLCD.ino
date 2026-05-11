#include <Arduino.h>
#include <SPI.h>
#include <SD.h>
#include "Audio.h" // Librería: ESP32-audioI2S por schreibfaul1

// --- PINES DE LA MICROSD ---
#define SD_SCLK  12
#define SD_MISO  13
#define SD_MOSI  11
#define SD_CS    10

// --- PINES DE AUDIO I2S (Guition JC4827W543) ---
#define I2S_BCLK  42  // Bit Clock
#define I2S_LRCK  2   // Word Select (LRC)
#define I2S_DOUT  41  // Data Out (DIN)

SPIClass spiSD(HSPI);
Audio audio;

void setup() {
  Serial.begin(115200);
  delay(1000);
  Serial.println("\n--- Iniciando prueba de Audio en JC4827W543 ---");

  // 1. Inicializar la MicroSD
  spiSD.begin(SD_SCLK, SD_MISO, SD_MOSI, SD_CS);
  if (!SD.begin(SD_CS, spiSD)) {
    Serial.println("Error: No se pudo montar la microSD.");
    while (true) { delay(100); } // Detener si falla la SD
  }
  Serial.println("MicroSD montada correctamente.");

  // 2. Configurar el I2S para el NSD4168
  audio.setPinout(I2S_BCLK, I2S_LRCK, I2S_DOUT);
  audio.setVolume(15); // Volumen ajustable de 0 a 21

  // 3. Reproducir el archivo desde la raíz de la SD
  if (audio.connecttoFS(SD, "/test.mp3")) {
    Serial.println("Reproduciendo /test.mp3...");
  } else {
    Serial.println("Error: No se encontro el archivo /test.mp3 en la SD.");
  }
}

void loop() {
  // Esta función DEBE ejecutarse constantemente para que el audio no se trabe
  audio.loop(); 
}

// --- Callbacks opcionales de la librería ---
// Se disparan automáticamente y envían información útil al Monitor Serie
void audio_info(const char *info){
    Serial.print("Info de Audio: "); Serial.println(info);
}

void audio_eof_mp3(const char *info){  
    Serial.print("Fin de la canción: "); Serial.println(info);
}