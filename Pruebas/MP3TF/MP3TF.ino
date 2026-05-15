NO FUNCIONAL CREO PARA EL MP3 TF

#include "Arduino.h"
#include "Audio.h"
#include "SD.h"
#include "SPI.h"

// Pines para tu placa JC4827W543
#define SD_CS          42
#define SPI_MOSI       11
#define SPI_MISO       13
#define SPI_SCK        12

#define I2S_BCLK       9
#define I2S_LRCK       45
#define I2S_DOUT       17

Audio audio;

void setup() {
    Serial.begin(115200);

    // 1. Configurar SPI para la SD
    SPI.begin(SPI_SCK, SPI_MISO, SPI_MOSI);
    
    // 2. Iniciar la SD
    if (!SD.begin(SD_CS)) {
        Serial.println("Error: ¡No se pudo leer la SD!");
        while(true);
    }

    // 3. Configurar el Audio
    audio.setPinout(I2S_BCLK, I2S_LRCK, I2S_DOUT);
    audio.setVolume(12); // Volumen de 0 a 21

    // 4. Abrir el archivo (asegúrate que se llame así en la SD)
    audio.connecttoFS(SD, "/musica.mp3");
}

void loop() {
    audio.loop(); // Esta función debe ejecutarse constantemente
}

// Opcional: Funciones de estado
void audio_info(const char *info){
    Serial.print("info        "); Serial.println(info);
}
