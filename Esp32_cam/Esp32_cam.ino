#include <../Constantes/Struct.h>
#include <../Constantes/States.h>
#include <../Constantes/BMO_protocol.h>
#include <../Constantes/Name_faces.h>
#include <../Constantes/Name_speak.h>
#include <DHT.h>
#include <MPU6050.h>
#include <RTClib.h>
#include <Wire.h>

TelemetriaBMO sensores;
ComandoBMO comandos;
EstadoSistema estadoActual = EstadoSistema::Idle;
// Cooldowns y temporizadores para eventos automáticos
unsigned long lastSaludoMs = 0;
unsigned long lastTempMs = 0;
unsigned long lastMaltratoMs = 0;
bool pirPrevState = false;
bool rtcDisponible = false;

const unsigned long SALUDO_COOLDOWN_MS = 60000; // 1 minuto
const unsigned long TEMP_COOLDOWN_MS = 60000;   // 1 minuto
const unsigned long MALTRATO_COOLDOWN_MS = 5000; // 5 segundos

// --- PINES ASIGNADOS ---
#define DHT_PIN 13
#define PIR_PIN 2
#define DHT_TYPE DHT11

// --- OBJETOS DE SENSORES ---
DHT dht(DHT_PIN, DHT_TYPE);
MPU6050 mpu;
RTC_DS3231 rtc;

// --- UMBRALES DE DETECCIÓN ---
#define ACELERACION_THRESHOLD 15000  // Umbral para detectar golpes (aceleración en mg)
// ArchivoAudio archivos;
// EstadoEmocional

String normalizarTexto(String texto) {
  texto.trim();
  texto.toUpperCase();
  return texto;
}

bool esEnteroPositivo(const String &texto) {
  if (texto.length() == 0) {
    return false;
  }

  for (size_t i = 0; i < texto.length(); i++) {
    if (!isDigit(texto[i])) {
      return false;
    }
  }

  return texto.toInt() > 0;
}

bool esHoraMinutoValida(const String &texto) {
  const int separador = texto.indexOf(':');
  if (separador <= 0 || separador >= (texto.length() - 1)) {
    return false;
  }

  const String hh = texto.substring(0, separador);
  const String mm = texto.substring(separador + 1);

  if (!esEnteroPositivo(hh) && hh != "0" && hh != "00") {
    return false;
  }
  if (!esEnteroPositivo(mm) && mm != "0" && mm != "00") {
    return false;
  }

  const int hora = hh.toInt();
  const int minuto = mm.toInt();
  return hora >= 0 && hora <= 23 && minuto >= 0 && minuto <= 59;
}

bool esUrlHttp(const String &texto) {
  String t = texto;
  t.toUpperCase();
  return t.startsWith("HTTP://") || t.startsWith("HTTPS://");
}

bool terminaEnMp3(const String &texto) {
  String t = texto;
  t.toLowerCase();
  return t.endsWith(".mp3");
}

bool terminaEnImagenJpeg(const String &texto) {
  String t = texto;
  t.toLowerCase();
  return t.endsWith(".jpeg") || t.endsWith(".jpg");
}

void extraerComandoYParametro(const String &entrada, String &keyword, String &parametro) {
  String comando = entrada;
  comando.trim();

  const int primerEspacio = comando.indexOf(' ');
  if (primerEspacio < 0) {
    keyword = normalizarTexto(comando);
    parametro = "";
    return;
  }

  keyword = comando.substring(0, primerEspacio);
  parametro = comando.substring(primerEspacio + 1);
  keyword = normalizarTexto(keyword);
  parametro.trim();
}

EstadoSistema identificarEstadoDesdeComando(String comando) {
  comando.trim();
  if (comando.length() == 0) {
    return EstadoSistema::Idle;
  }

  String keyword;
  String parametro;
  extraerComandoYParametro(comando, keyword, parametro);

  if (keyword == "REPOSO") {
    return EstadoSistema::Reposo;
  }

  if (keyword == "POMODORO" && esEnteroPositivo(parametro)) {
    return EstadoSistema::Pomodoro;
  }

  if (keyword == "ALARMA" && esHoraMinutoValida(parametro)) {
    return EstadoSistema::Alarma;
  }

  if (keyword == "SALUDAR") {
    return EstadoSistema::Saludar;
  }

  // HABLAR acepta URL o archivo local terminado en .mp3
  if (keyword == "HABLAR" && (esUrlHttp(parametro) || terminaEnMp3(parametro))) {
    return EstadoSistema::Hablar;
  }

  // FOTO <flash>, donde flash puede ser 0 o 1
  if (keyword == "FOTO" && (parametro == "0" || parametro == "1")) {
    return EstadoSistema::Foto;
  }

  // IMAGEN acepta URL o archivo local terminado en .jpeg/.jpg
  if (keyword == "IMAGEN" && (esUrlHttp(parametro) || terminaEnImagenJpeg(parametro))) {
    return EstadoSistema::Imagen;
  }

  return EstadoSistema::Idle;
}

void resetCamposDinamicosComando() {
  comandos.audio_local = "";
  comandos.audio_stream = "";
  comandos.imagen_local = "";
  comandos.imagen_url = "";
  comandos.texto = "";
}

bool actualizarEstadoYComandoPersistente(const String &entrada) {
  String keyword;
  String parametro;
  extraerComandoYParametro(entrada, keyword, parametro);

  EstadoSistema nuevoEstado = identificarEstadoDesdeComando(entrada);
  if (nuevoEstado == EstadoSistema::Idle) {
    return false;
  }

  estadoActual = nuevoEstado;
  resetCamposDinamicosComando();

  switch (estadoActual) {
    case EstadoSistema::Reposo:
      comandos.cara = REPOSO;
      break;

    case EstadoSistema::Pomodoro:
      comandos.cara = CONCENTRADO;
      comandos.audio_local = ArchivoAudio::POM_INICIO;
      comandos.texto = parametro; // minutos de trabajo
      break;

    case EstadoSistema::Alarma:
      comandos.cara = ALERTA;
      comandos.audio_local = ArchivoAudio::ALARMA_BASE;
      comandos.texto = parametro; // HH:MM objetivo
      break;

    case EstadoSistema::Saludar:
      comandos.cara = FELIZ;
      comandos.audio_local = ArchivoAudio::SALUDO_CAS;
      break;

    case EstadoSistema::Hablar:
      comandos.cara = HABLANDO;
      if (esUrlHttp(parametro)) {
        comandos.audio_stream = parametro;
      } else {
        comandos.audio_local = parametro;
      }
      break;

    case EstadoSistema::Foto:
      comandos.cara = FLASH;
      comandos.audio_local = ArchivoAudio::SYS_FOTO;
      comandos.texto = parametro; // 0 o 1 (flash)
      break;

    case EstadoSistema::Imagen:
      comandos.cara = ATENTO;
      if (esUrlHttp(parametro)) {
        comandos.imagen_url = parametro;
      } else {
        comandos.imagen_local = parametro;
      }
      break;

    case EstadoSistema::Idle:
    default:
      return false;
  }

  return true;
}



//UDP en vez de comunicacion por Bluetooth. el envio que sea a ip: 10.82.166.174, puerto cualquiera, se editara.

// --- ASIGNACION DE PINES ESP32-CAM (MODO SIN SD) ---
// Pin 1  (TX)  : HardwareSerial -> Conectar al RX del otro ESP
// Pin 3  (RX)  : HardwareSerial -> Conectar al TX del otro ESP
// Pin 13       : Digital IN/OUT -> DHT11 (100% seguro y estable)
// Pin 14       : I2C (SDA)      -> Libre y seguro
// Pin 15       : I2C (SCL)      -> Seguro (prefiere estar HIGH al arrancar por el pull-up del I2C)
// Pin 2        : Digital IN/OUT -> PIR (CONDICION: Debe estar en LOW al energizar la placa)
 

void lecturaSensores(){
  // ========== DHT11: Temperatura y Humedad ==========
  sensores.temperatura = dht.readTemperature();
  sensores.humedad = dht.readHumidity();
  
  // Validar lecturas del DHT11 (puede devolver NaN si falla)
  if (isnan(sensores.temperatura)) {
    sensores.temperatura = 0.0;
  }
  if (isnan(sensores.humedad)) {
    sensores.humedad = 0.0;
  }

  // ========== RTC: Hora y Minuto ==========
  if (rtcDisponible) {
    DateTime ahora = rtc.now();
    sensores.hora = ahora.hour();
    sensores.minuto = ahora.minute();
  }

  // ========== MPU6050: Detección de Maltratos (Golpes) ==========
  int16_t ax, ay, az;
  mpu.getAcceleration(&ax, &ay, &az);
  
  // Calcular magnitud de aceleración total
  long aceleracionTotal = sqrt((ax * ax) + (ay * ay) + (az * az));
  
  // Si la aceleración supera el umbral, es un golpe
  if (aceleracionTotal > ACELERACION_THRESHOLD) {
    sensores.maltratoDetectado = true;
  }

  // PIR: Movimiento (leer estado actual)
  sensores.movimientoDetectado = digitalRead(PIR_PIN) == HIGH;

}

void evaluarEventos() {
  unsigned long now = millis();

  // 1) Saludo por proximidad: detectar flanco de subida del PIR
  bool pirState = sensores.movimientoDetectado;
  if (pirState && !pirPrevState && (now - lastSaludoMs >= SALUDO_COOLDOWN_MS)) {
    if (actualizarEstadoYComandoPersistente("SALUDAR")) {
      lastSaludoMs = now;
    }
  }
  pirPrevState = pirState;

  // 2) Temperatura ambiente: notificar si supera umbral y respeta cooldown
  const float TEMP_THRESHOLD = 30.0; // grados Celsius
  const float TEMP_D_THRESHOLD = 18.0; // grados Celsius
  if (sensores.temperatura >= TEMP_THRESHOLD && (now - lastTempMs >= TEMP_COOLDOWN_MS)) {
    String cmd = String("HABLAR ") + ArchivoAudio::CLIMA_CAL;
    if (actualizarEstadoYComandoPersistente(cmd)) {
      lastTempMs = now;
    }
  }
  else if (sensores.temperatura <= TEMP_D_THRESHOLD && (now - lastTempMs >= TEMP_COOLDOWN_MS)) {
    String cmd = String("HABLAR ") + ArchivoAudio::CLIMA_FRIO;
    if (actualizarEstadoYComandoPersistente(cmd)) {
      lastTempMs = now;
    }
  }

  // 3) Detección física (maltrato): evento puntual con cooldown
  if (sensores.maltratoDetectado && (now - lastMaltratoMs >= MALTRATO_COOLDOWN_MS)) {
    String cmd = String("HABLAR ") + ArchivoAudio::PROT_GOLPE;
    if (actualizarEstadoYComandoPersistente(cmd)) {
      lastMaltratoMs = now;
      sensores.maltratoDetectado = false; // resetear flag hasta la próxima detección
    }
  }
}


void loop(){
  // Leer sensores y evaluar eventos periódicamente
  lecturaSensores();
  evaluarEventos();
  delay(1000); // evaluar cada segundo
}

void setup(){
  Serial.begin(115200);
  delay(1000);
  
  // ========== INICIALIZAR DHT11 ==========
  dht.begin();
  
  // ========== INICIALIZAR I2C ==========
  Wire.begin(14, 15);  // SDA=14, SCL=15
  
  // ========== INICIALIZAR MPU6050 ==========
  mpu.initialize();
  if (!mpu.testConnection()) {
    Serial.println("ERROR: MPU6050 no detectado!");
  }
  
  // ========== INICIALIZAR RTC ==========
  rtcDisponible = rtc.begin();
  if (!rtcDisponible) {
    Serial.println("ERROR: RTC no detectado!");
  }
  
  // ========== INICIALIZAR PIR ==========
  pinMode(PIR_PIN, INPUT);
  // Descomentar si necesitas interrupción:
  // attachInterrupt(digitalPinToInterrupt(PIR_PIN), isr_pir, CHANGE);
  
  Serial.println("Sistema inicializado correctamente");
}
