#include <Arduino.h>
#include <Arduino_GFX_Library.h>
#include <SPI.h>
#include <SD.h>
#include <Wire.h>
#include <RTClib.h>

// --- Hardware ---
#define TFT_WIDTH     480
#define TFT_HEIGHT    272
#define LCD_BL        1
#define PIR_PIN       18 
#define TIMEOUT_MS    20000 

// --- Estados ---
enum BMODisplayMode { AUTO, FELIZ, DORMIDO, DUDOSO };
BMODisplayMode currentMode = AUTO;

Arduino_DataBus *bus = new Arduino_ESP32QSPI(45, 47, 21, 48, 40, 39);
Arduino_GFX *gfx = new Arduino_NV3041A(bus, GFX_NOT_DEFINED, 0, true);
RTC_DS3231 rtc;

bool isAsleep = false;
uint32_t lastMovementTime = 0;

#define BMO_TEAL          0x667B 
#define BMO_SLEEP         0x1269 // Teal muy oscuro (Noche)
#define BMO_BLACK         0x0000
#define COLOR_WHITE       0xFFFF

void setup() {
  Serial.begin(115200);
  pinMode(LCD_BL, OUTPUT);
  digitalWrite(LCD_BL, HIGH);
  gfx->begin();
  gfx->fillScreen(BMO_BLACK);
  rtc.begin();
  pinMode(PIR_PIN, INPUT);
  
  lastMovementTime = millis();
  mostrarCaraFeliz();
  
  Serial.println("--- BMO Control Activo ---");
  Serial.println("Envia: 1=Feliz, 2=Dormido, 3=Dudoso, 4=Modo Auto (PIR)");
}

void loop() {
  // --- CONTROL POR SERIAL ---
  if (Serial.available() > 0) {
    char cmd = Serial.read();
    switch(cmd) {
      case '1': currentMode = FELIZ;   despertarBMO(); break;
      case '2': currentMode = DORMIDO; dormirBMO();    break;
      case '3': currentMode = DUDOSO;  mostrarCaraDudosa(); break;
      case '4': currentMode = AUTO;    Serial.println("Modo Automatico ON"); break;
    }
  }

  // --- LOGICA DE ESTADOS ---
  if (currentMode == AUTO) {
    bool movimiento = digitalRead(PIR_PIN);
    uint32_t currentTime = millis();

    if (movimiento) {
      lastMovementTime = currentTime;
      if (isAsleep) despertarBMO();
    }

    if (!isAsleep && (currentTime - lastMovementTime > TIMEOUT_MS)) {
      dormirBMO();
    }
  }

  if (isAsleep) {
    actualizarRelojDormido();
  }
  
  delay(100); 
}

// --- Expresiones de BMO ---

void mostrarCaraFeliz() {
  isAsleep = false;
  digitalWrite(LCD_BL, HIGH);
  gfx->fillScreen(BMO_TEAL);
  gfx->fillCircle(160, 110, 25, BMO_BLACK); // Ojo Izq
  gfx->fillCircle(320, 110, 25, BMO_BLACK); // Ojo Der
  // Boca sonriente (Arco)
  gfx->drawArc(240, 150, 45, 46, 0, 180, BMO_BLACK);
}

void mostrarCaraDudosa() {
  isAsleep = false;
  digitalWrite(LCD_BL, HIGH);
  gfx->fillScreen(BMO_TEAL);
  // Ojos planos (rectangulos)
  gfx->fillRect(130, 120, 60, 5, BMO_BLACK);
  gfx->fillRect(290, 120, 60, 5, BMO_BLACK);
  // Boca de lado
  gfx->fillRect(210, 170, 60, 6, BMO_BLACK);
}

void dormirBMO() {
  isAsleep = true;
  analogWrite(LCD_BL, 40); // Bajamos brillo significativamente
  gfx->fillScreen(BMO_SLEEP);
  // Ojos cerrados
  gfx->fillRect(130, 120, 60, 5, COLOR_WHITE);
  gfx->fillRect(290, 120, 60, 5, COLOR_WHITE);
  Serial.println("BMO: Zzzzz...");
}

void despertarBMO() {
  isAsleep = false;
  analogWrite(LCD_BL, 255); // Bajamos brillo significativamente
//digitalWrite(LCD_BL, HIGH);
  mostrarCaraFeliz();
}

void actualizarRelojDormido() {
  DateTime now = rtc.now();
  static int lastSec = -1;
  
  if (now.second() != lastSec) {
    // Usamos el color de fondo nocturno para borrar el texto anterior
    gfx->fillRect(140, 200, 220, 40, BMO_SLEEP); 
    
    gfx->setCursor(165, 230);
    gfx->setTextColor(COLOR_WHITE);
    gfx->setTextSize(3); // Un poco más pequeño para que no estorbe la cara
    
    char buffer[10];
    sprintf(buffer, "%02d:%02d:%02d", now.hour(), now.minute(), now.second());
    gfx->println(buffer);
    lastSec = now.second();
  }
}

// void actualizarRelojDormido() {
//   // DateTime now = rtc.now();
//   static int lastSec = -1;
  
//   if (now.second() != lastSec) { // Solo redibujar si el segundo cambió
//     gfx->fillRect(140, 180, 220, 50, BMO_BLACK); // Limpiar zona de texto
//     gfx->setCursor(155, 215);
//     gfx->setTextColor(COLOR_WHITE);
//     gfx->setTextSize(4);
    
//     // char buffer[10];
//     // sprintf(buffer, "%02d:%02d:%02d", now.hour(), now.minute(), now.second());
//     // gfx->println(buffer);
//     lastSec = now.second();
//   }
// }