#include "esp_camera.h"
#include <WiFi.h>
#include <HTTPClient.h>

// --- Configuraciones de Red ---
const char* ssid = "TU_WIFI";
const char* password = "TU_PASSWORD";
String serverName = "http://192.168.100.14:5000/upload"; // Tu IP y puerto de Python

// --- Variables Globales ---
volatile bool capturarFoto = false; // Bandera para comunicar el Core 1 con el Core 0
const int pinSensor = 13; // Pin de sensor de ejemplo (no uses los de la SD si la tienes puesta)

// --- Configuración de la cámara (Modelo AI Thinker) ---
#define PWDN_GPIO_NUM     32
#define RESET_GPIO_NUM    -1
#define XCLK_GPIO_NUM      0
#define SIOD_GPIO_NUM     26
#define SIOC_GPIO_NUM     27
#define Y9_GPIO_NUM       35
#define Y8_GPIO_NUM       34
#define Y7_GPIO_NUM       39
#define Y6_GPIO_NUM       36
#define Y5_GPIO_NUM       21
#define Y4_GPIO_NUM       19
#define Y3_GPIO_NUM       18
#define Y2_GPIO_NUM        5
#define VSYNC_GPIO_NUM    25
#define HREF_GPIO_NUM     23
#define PCLK_GPIO_NUM     22

void configCamara() {
  camera_config_t config;
  config.ledc_channel = LEDC_CHANNEL_0;
  config.ledc_timer = LEDC_TIMER_0;
  config.pin_d0 = Y2_GPIO_NUM;
  config.pin_d1 = Y3_GPIO_NUM;
  config.pin_d2 = Y4_GPIO_NUM;
  config.pin_d3 = Y5_GPIO_NUM;
  config.pin_d4 = Y6_GPIO_NUM;
  config.pin_d5 = Y7_GPIO_NUM;
  config.pin_d6 = Y8_GPIO_NUM;
  config.pin_d7 = Y9_GPIO_NUM;
  config.pin_xclk = XCLK_GPIO_NUM;
  config.pin_pclk = PCLK_GPIO_NUM;
  config.pin_vsync = VSYNC_GPIO_NUM;
  config.pin_href = HREF_GPIO_NUM;
  config.pin_sccb_sda = SIOD_GPIO_NUM;
  config.pin_sccb_scl = SIOC_GPIO_NUM;
  config.pin_pwdn = PWDN_GPIO_NUM;
  config.pin_reset = RESET_GPIO_NUM;
  config.xclk_freq_hz = 20000000;
  config.pixel_format = PIXFORMAT_JPEG;
  
  if(psramFound()){
    config.frame_size = FRAMESIZE_UXGA; // Resolución alta si hay PSRAM
    config.jpeg_quality = 10;
    config.fb_count = 2;
  } else {
    config.frame_size = FRAMESIZE_SVGA;
    config.jpeg_quality = 12;
    config.fb_count = 1;
  }
  
  esp_camera_init(&config);
}

// =========================================================
// TAREA CORE 0: RED Y CÁMARA (Pesado)
// =========================================================
void TareaRedYCamara(void * parameter) {
  for(;;) {
    // Si el Core 1 levantó la bandera
    if (capturarFoto) {
      Serial.println("Core 0: Tomando foto...");
      camera_fb_t * fb = esp_camera_fb_get();
      if (!fb) {
        Serial.println("Fallo al capturar");
        capturarFoto = false;
        continue;
      }

      if(WiFi.status() == WL_CONNECTED){
        HTTPClient http;
        http.begin(serverName);
        
        // Enviamos el buffer de la imagen
        int httpResponseCode = http.POST(fb->buf, fb->len);
        
        if (httpResponseCode > 0) {
          Serial.printf("Core 0: Foto enviada! Código HTTP: %d\n", httpResponseCode);
        } else {
          Serial.printf("Core 0: Error al enviar: %s\n", http.errorToString(httpResponseCode).c_str());
        }
        http.end();
      } else {
        Serial.println("Core 0: Error, WiFi desconectado.");
      }
      
      esp_camera_fb_return(fb); // Obligatorio liberar la memoria
      capturarFoto = false; // Bajamos la bandera
    }
    
    // Delay para no asfixiar el Watchdog Timer del Core 0
    vTaskDelay(100 / portTICK_PERIOD_MS); 
  }
}

// =========================================================
// TAREA CORE 1: SENSORES Y SERIAL NORMAL (Ligero y rápido)
// =========================================================
void TareaSensoresYLogica(void * parameter) {
  String mensajeSerial = "";
  
  for(;;) {
    // 1. Lectura de sensores (Ejemplo)
    int valorSensor = digitalRead(pinSensor);
    
    // Aquí iría tu lógica básica (tus 20 IFs xd)
    /*
    if (valorSensor == HIGH) {
       // Hacer algo
    }
    */

    // 2. Procesar Serial normal (USB/UART)
    while (Serial.available()) {
      char c = Serial.read();
      if (c == '\n') {
        mensajeSerial.trim(); // Limpiamos basura
        
        if (mensajeSerial == "foto") {
          Serial.println("Core 1: Comando 'foto' recibido. Avisando al Core 0...");
          capturarFoto = true; // Levantamos bandera
        }
        mensajeSerial = ""; // Reseteamos el string para el próximo comando
      } else {
        mensajeSerial += c;
      }
    }

    // Delay corto para que la lógica corra fluida
    vTaskDelay(50 / portTICK_PERIOD_MS);
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(pinSensor, INPUT);
  
  Serial.println("\nIniciando ESP32-CAM...");

  // Iniciar Wi-Fi
  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nWiFi Conectado!");

  // Iniciar Cámara
  configCamara();
  Serial.println("Cámara configurada.");

  // Crear Tareas en FreeRTOS
  xTaskCreatePinnedToCore(TareaRedYCamara, "TareaCamara", 10000, NULL, 1, NULL, 0);
  xTaskCreatePinnedToCore(TareaSensoresYLogica, "TareaSensores", 10000, NULL, 1, NULL, 1);
  
  Serial.println("Tareas iniciadas. Escribe 'foto' en el monitor serial para disparar.");
}

void loop() {
  vTaskDelete(NULL); 
}