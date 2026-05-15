#include <Arduino.h>
#include <SPI.h>
#include <SD.h>
#include "Audio.h" 

// --- PINES DE LA MICROSD ---
#define SD_SCLK  12
#define SD_MISO  13
#define SD_MOSI  11
#define SD_CS    10

// --- PINES DE AUDIO I2S (Guition JC4827W543) ---
#define I2S_BCLK  42  
#define I2S_LRCK  2   
#define I2S_DOUT  41  

SPIClass spiSD(HSPI);
Audio audio;

int volumenActual = 10; // Volumen inicial (0 a 21)

void setup() {
  Serial.begin(115200);
  delay(1000);
  Serial.println("\n--- BMO: Prueba de Audio ---");
  Serial.println("Instrucciones de Volumen:");
  Serial.println("-> Escribe un numero del 0 al 21");
  Serial.println("-> O escribe '+' para subir y '-' para bajar");

  // Inicializar SD
  spiSD.begin(SD_SCLK, SD_MISO, SD_MOSI, SD_CS);
  if (!SD.begin(SD_CS, spiSD)) {
    Serial.println("Error: No se pudo montar la microSD.");
    while (true) { delay(100); } 
  }
  
  // Configurar Audio
  audio.setPinout(I2S_BCLK, I2S_LRCK, I2S_DOUT);
  audio.setVolume(volumenActual);

  // Reproducir tu rola
  if (audio.connecttoFS(SD, "/atlantis.mp3")) {
    Serial.println("Reproduciendo /atlantis.mp3...");
  } else {
    Serial.println("Error: No se encontro el archivo /atlantis.mp3");
  }
}

void loop() {
  // Mantener el audio fluyendo
  audio.loop(); 

  // --- CONTROL DE VOLUMEN POR SERIAL ---
  if (Serial.available() > 0) {
    String comando = Serial.readStringUntil('\n');
    comando.trim(); // Limpiar espacios o saltos de linea invisibles

    if (comando == "+") {
      volumenActual++;
      if (volumenActual > 21) volumenActual = 21;
      audio.setVolume(volumenActual);
      Serial.print("Volumen subio a: "); Serial.println(volumenActual);
    } 
    else if (comando == "-") {
      volumenActual--;
      if (volumenActual < 0) volumenActual = 0;
      audio.setVolume(volumenActual);
      Serial.print("Volumen bajo a: "); Serial.println(volumenActual);
    } 
    else if (comando.length() > 0) {
      // Si escribiste un numero
      int nuevoVolumen = comando.toInt();
      
      // Validar que este en el rango permitido
      if (nuevoVolumen >= 0 && nuevoVolumen <= 21) {
        volumenActual = nuevoVolumen;
        audio.setVolume(volumenActual);
        Serial.print("Volumen ajustado a: "); Serial.println(volumenActual);
      } else {
        Serial.println("Error: El volumen debe ser entre 0 y 21.");
      }
    }
  }
}

// Callbacks opcionales
void audio_info(const char *info){
    // Comentado para que no llene el monitor serie de texto, pero puedes descomentarlo
    // Serial.print("Info: "); Serial.println(info);
}

void audio_eof_mp3(const char *info){  
    Serial.print("Fin de la canción: "); Serial.println(info);
}