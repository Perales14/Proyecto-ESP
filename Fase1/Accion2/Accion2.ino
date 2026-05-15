#include <Arduino.h>
#include <Arduino_GFX_Library.h>
#include <RTClib.h>
#include <SoftwareSerial.h>
#include <DFRobotDFPlayerMini.h>

// --- Configuración de Pantalla (Basada en tu código) ---
#define TFT_WIDTH  480
#define TFT_HEIGHT 272
#define LCD_BL     1

Arduino_DataBus *bus = new Arduino_ESP32QSPI(45, 47, 21, 48, 40, 39);
Arduino_GFX *gfx = new Arduino_NV3041A(bus, GFX_NOT_DEFINED, 0, true);

// --- Periféricos ---
RTC_DS3231 rtc;
DFRobotDFPlayerMini mp3;
#define PIN_PIR 18

// --- Variables de Estado Pomodoro ---
enum EstadoBMO { REPOSO, TRABAJO, DESCANSO };
EstadoBMO estadoActual = REPOSO;
unsigned long tiempoObjetivo = 0;
bool pantallaEncendida = true;

void setup() {
  Serial.begin(115200);     // Comunicación con Laptop (LLM)
  Serial2.begin(9600, SERIAL_8N1, 16, 17); // Comunicación con MP3

  // Inicializar Display
  pinMode(LCD_BL, OUTPUT);
  digitalWrite(LCD_BL, HIGH);
  gfx->begin();
  gfx->fillScreen(0x0000);

  // Inicializar RTC
  if (!rtc.begin()) {
    Serial.println("No se encontró RTC");
  }

  // Inicializar MP3
  if (!mp3.begin(Serial2)) {
    Serial.println("Error al iniciar MP3-TF-16P");
  }
  mp3.volume(20); 

  pinMode(PIN_PIR, INPUT);
  
  mostrarCara("^_^", "BMO LISTO");
}

void loop() {
  // 1. Escuchar comando de la Laptop (Trigger LLM)
  if (Serial.available()) {
    String comando = Serial.readStringUntil('\n');
    if (comando.indexOf("INICIAR_POMODORO") >= 0) {
      iniciarPomodoro(25); // 25 minutos
    }
  }

  // 2. Lógica de Temporizador
  if (estadoActual != REPOSO) {
    actualizarTemporizador();
  }

  // 3. Ahorro de energía con PIR
  gestionarPresencia();
  
  delay(1000);
}

void iniciarPomodoro(int minutos) {
  estadoActual = TRABAJO;
  tiempoObjetivo = rtc.now().unixtime() + (minutos * 60);
  mp3.play(1); // Audio: "¡A trabajar!" (Archivo 0001.mp3)
  mostrarCara(">_<", "CONCENTRADO...");
}

void actualizarTemporizador() {
  DateTime ahora = rtc.now();
  long restante = tiempoObjetivo - ahora.unixtime();

  if (restante <= 0) {
    finalizarCiclo();
  } else {
    dibujarReloj(restante);
  }
}

void finalizarCiclo() {
  if (estadoActual == TRABAJO) {
    estadoActual = DESCANSO;
    tiempoObjetivo = rtc.now().unixtime() + (5 * 60); // 5 min descanso
    mp3.play(2); // Audio: "Hora de descansar" (Archivo 0002.mp3)
    mostrarCara("O_O", "DESCANSO");
  } else {
    estadoActual = REPOSO;
    mostrarCara("^_^", "CICLO COMPLETADO");
    mp3.play(3); // Audio: "Buen trabajo"
  }
}

// --- Funciones de Interfaz ---

void mostrarCara(const char* expresion, const char* texto) {
  gfx->fillScreen(0x07E0); // Color verde BMO
  gfx->setTextColor(0x0000);
  gfx->setTextSize(5);
  
  // Dibujar "Ojos"
  gfx->setCursor(160, 100);
  gfx->print(expresion);
  
  gfx->setTextSize(2);
  gfx->setCursor(150, 220);
  gfx->print(texto);
}

void dibujarReloj(long segundos) {
  int m = segundos / 60;
  int s = segundos % 60;
  char buffer[10];
  sprintf(buffer, "%02d:%02d", m, s);
  
  gfx->fillRect(180, 150, 120, 40, 0x07E0); // Limpiar zona
  gfx->setCursor(185, 155);
  gfx->setTextSize(4);
  gfx->setTextColor(0x0000);
  gfx->print(buffer);
}

void gestionarPresencia() {
  int presencia = digitalRead(PIN_PIR);
  if (presencia == HIGH) {
    digitalWrite(LCD_BL, HIGH);
    pantallaEncendida = true;
  } else if (estadoActual == REPOSO) {
    // Solo apaga si no está en sesión de estudio
    digitalWrite(LCD_BL, LOW);
    pantallaEncendida = false;
  }
}