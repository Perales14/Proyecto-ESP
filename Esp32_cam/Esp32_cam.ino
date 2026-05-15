#include <../Constantes/Struct.h>
#include <../Constantes/States.h>
#include <../Constantes/BMO_protocol.h>
#include <../Constantes/Name_faces.h>
#include <../Constantes/Name_speak.h>
#include <DHT.h>
#include <MPU6050.h>
#include <RTClib.h>
#include <Wire.h>
#include "esp_camera.h"
#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiUdp.h>

TelemetriaBMO sensores;
ComandoBMO comandos;
EstadoSistema estadoActual = EstadoSistema::Idle;
// Cooldowns y temporizadores para eventos automáticos
unsigned long lastSaludoMs = 0;
unsigned long lastTempMs = 0;
unsigned long lastMaltratoMs = 0;
bool pirPrevState = false;
bool rtcDisponible = false;

const unsigned long SALUDO_COOLDOWN_MS = 60000;   // 1 minuto
const unsigned long TEMP_COOLDOWN_MS = 60000;     // 1 minuto
const unsigned long MALTRATO_COOLDOWN_MS = 5000;  // 5 segundos

// Contadores y temporizadores para POMODORO y ALARMA
unsigned long pomodoroStartMs = 0;
int pomodoroDurationMin = 0;
unsigned long lastPomodoroUpdateMs = 0;

int alarmHora = -1;  // -1 = no configurada
int alarmMinuto = -1;
bool alarmaSonando = false;
unsigned long alarmaStartMs = 0;                 // cuando comienza la alarma (sonido)
const unsigned long ALARMA_DURACION_MS = 15000;  // 15 segundos de alarma sonando

unsigned long lastEnojadoMs = 0;
bool mostrando_enojado = false;
const unsigned long ENOJADO_DURACION_MS = 3000;  // 3 segundos cara enojada

unsigned long lastEventoUnicoMs = 0;
EstadoSistema ultimoEventoUnico = EstadoSistema::Idle;
const unsigned long EVENTO_UNICO_COOLDOWN_MS = 500;  // evitar duplicados en el mismo segundo

unsigned long lastTelemetriaUdpMs = 0;
const unsigned long TELEMETRIA_UDP_INTERVAL_MS = 1000;

// --- RED Y SERVIDOR PARA SUBIDA DE FOTO ---
const char *WIFI_SSID = "A1";
const char *WIFI_PASSWORD = "noyc8191";
String CAMERA_UPLOAD_ENDPOINT = "http://10.38.231.174:5000/upload";
IPAddress PC_IP(10, 38, 231, 174);
const uint16_t UDP_TELEMETRIA_PORT = 4210;
const uint16_t UDP_COMANDOS_PORT = 4211;

// --- ESTADO ASINCRONO DE FOTO ---
volatile bool fotoSolicitudPendiente = false;
volatile bool fotoEnProceso = false;
volatile bool fotoResultadoListo = false;
volatile int fotoUltimoHttpCode = 0;
char fotoUltimaUrl[256] = { 0 };
portMUX_TYPE fotoMux = portMUX_INITIALIZER_UNLOCKED;
WiFiUDP udpBmo;

// --- PINES ASIGNADOS ---
#define DHT_PIN 13
#define PIR_PIN 2
#define DHT_TYPE DHT11
#define FLASH_PIN 4  // <--- Añade esto aquí

// Pines camara AI Thinker
#define PWDN_GPIO_NUM 32
#define RESET_GPIO_NUM -1
#define XCLK_GPIO_NUM 0
#define SIOD_GPIO_NUM 26
#define SIOC_GPIO_NUM 27
#define Y9_GPIO_NUM 35
#define Y8_GPIO_NUM 34
#define Y7_GPIO_NUM 39
#define Y6_GPIO_NUM 36
#define Y5_GPIO_NUM 21
#define Y4_GPIO_NUM 19
#define Y3_GPIO_NUM 18
#define Y2_GPIO_NUM 5
#define VSYNC_GPIO_NUM 25
#define HREF_GPIO_NUM 23
#define PCLK_GPIO_NUM 22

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

String estadoSistemaToString(EstadoSistema estado) {
  switch (estado) {
    case EstadoSistema::Idle:
      return "IDLE";
    case EstadoSistema::Reposo:
      return "REPOSO";
    case EstadoSistema::Pomodoro:
      return "POMODORO";
    case EstadoSistema::Alarma:
      return "ALARMA";
    case EstadoSistema::Saludar:
      return "SALUDAR";
    case EstadoSistema::Hablar:
      return "HABLAR";
    case EstadoSistema::Foto:
      return "FOTO";
    case EstadoSistema::Imagen:
      return "IMAGEN";
    default:
      return "DESCONOCIDO";
  }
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
      comandos.texto = parametro;  // minutos de trabajo
      // Resetear contador Pomodoro: durará "parametro" minutos
      pomodoroStartMs = 0;
      pomodoroDurationMin = parametro.toInt();
      if (pomodoroDurationMin == 0) pomodoroDurationMin = 25;  // default
      break;

    case EstadoSistema::Alarma:
      {
        comandos.cara = ALERTA;
        comandos.audio_local = ArchivoAudio::ALARMA_BASE;
        comandos.texto = parametro;  // HH:MM objetivo

        // Extraer y guardar hora objetivo
        int separador = parametro.indexOf(":");
        if (separador > 0) {
          alarmHora = parametro.substring(0, separador).toInt();
          alarmMinuto = parametro.substring(separador + 1).toInt();
        }
        break;
      }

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
      comandos.texto = parametro;  // 0 o 1 (flash)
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

bool configurarCamara() {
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

  if (psramFound()) {
    config.frame_size = FRAMESIZE_SVGA;
    config.jpeg_quality = 10;
    config.fb_count = 2;
  } else {
    config.frame_size = FRAMESIZE_VGA;
    config.jpeg_quality = 12;
    config.fb_count = 1;
  }

  esp_err_t err = esp_camera_init(&config);
  if (err != ESP_OK) {
    Serial.printf("ERROR: esp_camera_init fallo (0x%x)\n", err);
    return false;
  }
  return true;
}

void conectarWiFiParaCamara() {
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  unsigned long inicio = millis();
  while (WiFi.status() != WL_CONNECTED && (millis() - inicio) < 15000) {
    delay(300);
    Serial.print(".");
  }

  if (WiFi.status() == WL_CONNECTED) {
    Serial.print("\nWiFi conectado. IP: ");
    Serial.println(WiFi.localIP());
  } else {
    Serial.println("\nWARN: No se pudo conectar WiFi para camara");
  }
}

void enviarComandoAlS3() {
  // Enviar JSON completo al ESP32-S3 por Serial1
  // Por ahora usamos Serial para debug
  String json = crearJsonComando(comandos);
  Serial.println(json);
  Serial1.println(json);
}

String serializarTelemetriaPlano() {
  String mensaje = "SENSORES|";
  mensaje += "estado=" + estadoSistemaToString(estadoActual);
  mensaje += "|temp=" + String(sensores.temperatura, 1);
  mensaje += "|hum=" + String(sensores.humedad, 1);
  mensaje += "|hora=" + String(sensores.hora);
  mensaje += "|min=" + String(sensores.minuto);
  mensaje += "|mov=" + String(sensores.movimientoDetectado ? 1 : 0);
  mensaje += "|golpe=" + String(sensores.maltratoDetectado ? 1 : 0);
  mensaje += "|wifi=" + String(WiFi.status() == WL_CONNECTED ? 1 : 0);
  return mensaje;
}

void enviarTelemetriaUDP() {
  if (WiFi.status() != WL_CONNECTED) {
    return;
  }

  String mensaje = serializarTelemetriaPlano();
  udpBmo.beginPacket(PC_IP, UDP_TELEMETRIA_PORT);
  udpBmo.print(mensaje);
  udpBmo.endPacket();
}

void procesarComandosUDP() {
  int packetSize = udpBmo.parsePacket();
  if (packetSize <= 0) {
    return;
  }

  String mensaje = "";
  while (udpBmo.available()) {
    mensaje += (char)udpBmo.read();
  }
  mensaje.trim();

  if (mensaje.length() == 0) {
    return;
  }

  Serial.print("[UDP RX] ");
  Serial.println(mensaje);

  bool ok = actualizarEstadoYComandoPersistente(mensaje);
  String respuesta = ok ? "ACK|OK|" + mensaje : "ACK|ERROR|" + mensaje;
  udpBmo.beginPacket(udpBmo.remoteIP(), udpBmo.remotePort());
  udpBmo.print(respuesta);
  udpBmo.endPacket();
}

// camera_fb_t *tomar_foto() {
//   return esp_camera_fb_get();
// }

camera_fb_t *tomar_foto() {
  // 1. Crear un puntero temporal para tirar los cuadros viejos
  camera_fb_t *fb_antiguo = NULL;
  
  // 2. Como fb_count es 2, hacemos un ciclo para vaciar los buffers acumulados
  int limite = 1;
  if(psramFound()){
    limite++;
  }
  for (int i = 0; i < limite; i++) {
    fb_antiguo = esp_camera_fb_get();
    if (fb_antiguo) {
      esp_camera_fb_return(fb_antiguo); // Lo tomamos y lo devolvemos vacío inmediatamente
      fb_antiguo = NULL;
    }
    vTaskDelay(10 / portTICK_PERIOD_MS); // Un respiro mínimo para el hardware
  }

  // 3. Ahora que el buffer está limpio, tomamos la foto real y fresca
  return esp_camera_fb_get();
}

bool subir_foto(camera_fb_t *fb, String &urlRecibida, int &httpCode) {
  if (fb == nullptr) {
    httpCode = -100;
    return false;
  }

  if (WiFi.status() != WL_CONNECTED) {
    conectarWiFiParaCamara();
  }
  if (WiFi.status() != WL_CONNECTED) {
    httpCode = -101;
    return false;
  }

  HTTPClient http;
  http.begin(CAMERA_UPLOAD_ENDPOINT);
  http.addHeader("Content-Type", "image/jpeg");
  httpCode = http.POST(fb->buf, fb->len);

  bool ok = false;
  if (httpCode > 0) {
    String body = http.getString();
    body.trim();
    if (httpCode == 200 && esUrlHttp(body)) {
      urlRecibida = body;
      ok = true;
    }
  }

  http.end();
  return ok;
}

void tareaCamaraCore0(void *parameter) {
  (void)parameter;

  for (;;) {
    bool haySolicitud = false;
    portENTER_CRITICAL(&fotoMux);
    if (fotoSolicitudPendiente && !fotoEnProceso) {
      fotoSolicitudPendiente = false;
      fotoEnProceso = true;
      haySolicitud = true;
      fotoResultadoListo = false;
      fotoUltimoHttpCode = 0;
      fotoUltimaUrl[0] = '\0';
    }
    portEXIT_CRITICAL(&fotoMux);

    if (haySolicitud) {
      bool usarFlash = (comandos.texto == "1");

      if (usarFlash) {
        digitalWrite(FLASH_PIN, HIGH);
        vTaskDelay(150 / portTICK_PERIOD_MS);  // Esperar a que el flash ilumine bien
      }
      camera_fb_t *fb = tomar_foto();
      if (usarFlash) {
        digitalWrite(FLASH_PIN, LOW);
      }
      String url;
      int httpCode = 0;
      bool exito = subir_foto(fb, url, httpCode);
      if (fb != nullptr) {
        esp_camera_fb_return(fb);
      }

      portENTER_CRITICAL(&fotoMux);
      fotoUltimoHttpCode = httpCode;
      if (exito) {
        size_t len = url.length();
        if (len >= sizeof(fotoUltimaUrl)) {
          len = sizeof(fotoUltimaUrl) - 1;
        }
        memcpy(fotoUltimaUrl, url.c_str(), len);
        fotoUltimaUrl[len] = '\0';
      }
      fotoResultadoListo = true;
      fotoEnProceso = false;
      portEXIT_CRITICAL(&fotoMux);
    }

    vTaskDelay(50 / portTICK_PERIOD_MS);
  }
}

String formatearTiempoPomodoro(int minutosRestantes) {
  int horas = minutosRestantes / 60;
  int minutos = minutosRestantes % 60;
  char buffer[10];
  sprintf(buffer, "%02d:%02d", horas, minutos);
  return String(buffer);
}

//UDP en vez de comunicacion por Bluetooth. el envio que sea a ip: 10.82.166.174, puerto cualquiera, se editara.

// --- ASIGNACION DE PINES ESP32-CAM (MODO SIN SD) ---
// Pin 1  (TX)  : HardwareSerial -> Conectar al RX del otro ESP
// Pin 3  (RX)  : HardwareSerial -> Conectar al TX del otro ESP
// Pin 13       : Digital IN/OUT -> DHT11 (100% seguro y estable)
// Pin 14       : I2C (SDA)      -> Libre y seguro
// Pin 15       : I2C (SCL)      -> Seguro (prefiere estar HIGH al arrancar por el pull-up del I2C)
// Pin 2        : Digital IN/OUT -> PIR (CONDICION: Debe estar en LOW al energizar la placa)


void lecturaSensores() {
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
  const float TEMP_THRESHOLD = 30.0;    // grados Celsius
  const float TEMP_D_THRESHOLD = 18.0;  // grados Celsius
  if (sensores.temperatura >= TEMP_THRESHOLD && (now - lastTempMs >= TEMP_COOLDOWN_MS)) {
    String cmd = String("HABLAR ") + ArchivoAudio::CLIMA_CAL;
    if (actualizarEstadoYComandoPersistente(cmd)) {
      lastTempMs = now;
    }
  } else if (sensores.temperatura <= TEMP_D_THRESHOLD && (now - lastTempMs >= TEMP_COOLDOWN_MS)) {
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
      sensores.maltratoDetectado = false;  // resetear flag hasta la próxima detección
    }
  }
}


void actuarSegunEstado() {
  unsigned long now = millis();

  // Si la tarea de camara termino, transformar resultado en flujo IMAGEN
  bool resultadoFotoDisponible = false;
  int httpCodeFoto = 0;
  char urlTemporal[256] = { 0 };
  portENTER_CRITICAL(&fotoMux);
  if (fotoResultadoListo) {
    resultadoFotoDisponible = true;
    httpCodeFoto = fotoUltimoHttpCode;
    memcpy(urlTemporal, fotoUltimaUrl, sizeof(urlTemporal));
    fotoResultadoListo = false;
  }
  portEXIT_CRITICAL(&fotoMux);

  if (resultadoFotoDisponible) {
    if (httpCodeFoto == 200 && strlen(urlTemporal) > 0) {
      comandos.cara = ATENTO;
      comandos.imagen_local = "";
      comandos.imagen_url = String(urlTemporal);
      estadoActual = EstadoSistema::Imagen;
    } else {
      comandos.cara = DUDOSO;
      comandos.texto = "FOTO_ERROR";
      estadoActual = EstadoSistema::Idle;
    }
  }

  // Actualizar hora en comandos para REPOSO y POMODORO
  if (estadoActual == EstadoSistema::Reposo) {
    char horaBuffer[10];
    sprintf(horaBuffer, "%02d:%02d", sensores.hora, sensores.minuto);
    comandos.texto = String(horaBuffer);
    comandos.cara = REPOSO;
    enviarComandoAlS3();
    return;
  }

  if (estadoActual == EstadoSistema::Pomodoro) {
    if (pomodoroStartMs == 0) {
      // Primera vez en Pomodoro: iniciar contador
      pomodoroStartMs = now;
      lastPomodoroUpdateMs = now;
      // Extraer duración del comando anterior
      pomodoroDurationMin = comandos.texto.toInt();
      if (pomodoroDurationMin == 0) pomodoroDurationMin = 25;  // default
    }

    unsigned long tiempoTranscurridoMs = now - pomodoroStartMs;
    unsigned long tiempoTranscurridoMin = tiempoTranscurridoMs / 60000;

    if (tiempoTranscurridoMin >= pomodoroDurationMin) {
      // Pomodoro terminó
      comandos.cara = FELIZ;
      comandos.audio_local = ArchivoAudio::POM_FIN;
      comandos.texto = "";
      enviarComandoAlS3();

      // Resetear Pomodoro y volver a Idle
      pomodoroStartMs = 0;
      pomodoroDurationMin = 0;
      estadoActual = EstadoSistema::Idle;
      return;
    }

    // Enviar tiempo restante cada segundo
    if ((now - lastPomodoroUpdateMs) >= 1000) {
      int minutosRestantes = pomodoroDurationMin - (int)tiempoTranscurridoMin;
      comandos.cara = CONCENTRADO;
      comandos.audio_local = ArchivoAudio::POM_INICIO;
      comandos.texto = formatearTiempoPomodoro(minutosRestantes);
      enviarComandoAlS3();
      lastPomodoroUpdateMs = now;
    }
    return;
  }

  // Verificar ALARMA independientemente del estado
  if (alarmHora >= 0 && alarmMinuto >= 0) {
    if (sensores.hora == alarmHora && sensores.minuto == alarmMinuto && !alarmaSonando) {
      // ¡Hora de sonar!
      alarmaSonando = true;
      alarmaStartMs = now;
      comandos.cara = ALERTA;
      comandos.audio_local = ArchivoAudio::ALARMA_BASE;
      enviarComandoAlS3();
    }

    if (alarmaSonando) {
      unsigned long tiempoAlarmaMs = now - alarmaStartMs;
      if (tiempoAlarmaMs >= ALARMA_DURACION_MS) {
        // Alarma terminó
        alarmaSonando = false;
        alarmHora = -1;
        alarmMinuto = -1;

        comandos.cara = FELIZ;
        comandos.audio_local = ArchivoAudio::ALARMA_FIN;
        enviarComandoAlS3();

        estadoActual = EstadoSistema::Idle;
      }
      return;
    }
  }

  // Manejo de MALTRATO con cara ENOJADO temporal
  if (mostrando_enojado) {
    unsigned long tiempoEnojadoMs = now - lastEnojadoMs;
    if (tiempoEnojadoMs >= ENOJADO_DURACION_MS) {
      mostrando_enojado = false;
      comandos.cara = FELIZ;
      comandos.audio_local = "";
      enviarComandoAlS3();
      estadoActual = EstadoSistema::Idle;
    }
    return;
  }

  // Eventos únicos que luego retornan a Idle
  if (estadoActual == EstadoSistema::Saludar) {
    if (ultimoEventoUnico != EstadoSistema::Saludar || (now - lastEventoUnicoMs) > EVENTO_UNICO_COOLDOWN_MS) {
      comandos.cara = FELIZ;
      enviarComandoAlS3();
      ultimoEventoUnico = EstadoSistema::Saludar;
      lastEventoUnicoMs = now;
      estadoActual = EstadoSistema::Idle;
    }
    return;
  }

  if (estadoActual == EstadoSistema::Hablar) {
    if (comandos.audio_local == ArchivoAudio::CLIMA_CAL) {
      comandos.cara = SUDANDO;
    } else if (comandos.audio_local == ArchivoAudio::CLIMA_FRIO) {
      comandos.cara = TEMBLANDO;
    } else if (comandos.audio_local == ArchivoAudio::PROT_GOLPE) {
      mostrando_enojado = true;
      lastEnojadoMs = now;
      comandos.cara = ENOJADO;
    } else {
      comandos.cara = HABLANDO;
    }

    if (ultimoEventoUnico != EstadoSistema::Hablar || (now - lastEventoUnicoMs) > EVENTO_UNICO_COOLDOWN_MS) {
      enviarComandoAlS3();
      ultimoEventoUnico = EstadoSistema::Hablar;
      lastEventoUnicoMs = now;
      if (!mostrando_enojado) {
        estadoActual = EstadoSistema::Idle;
      }
    }
    return;
  }

  // FOTO: solicitar captura y subida en Core 0; regresar a Idle mientras espera
  if (estadoActual == EstadoSistema::Foto) {
    bool puedeSolicitar = false;
    portENTER_CRITICAL(&fotoMux);
    if (!fotoEnProceso && !fotoSolicitudPendiente) {
      fotoSolicitudPendiente = true;
      puedeSolicitar = true;
    }
    portEXIT_CRITICAL(&fotoMux);

    if (puedeSolicitar) {
      Serial.println("[FOTO] Solicitud encolada para Core 0");
    }
    estadoActual = EstadoSistema::Idle;
    return;
  }

  // IMAGEN: enviar imagen local o URL
  if (estadoActual == EstadoSistema::Imagen) {
    comandos.cara = ATENTO;
    enviarComandoAlS3();
    estadoActual = EstadoSistema::Idle;
    return;
  }
}

void loop() {
  // Leer sensores y evaluar eventos periódicamente
  lecturaSensores();
  procesarComandosUDP();
  evaluarEventos();
  actuarSegunEstado();
  if (millis() - lastTelemetriaUdpMs >= TELEMETRIA_UDP_INTERVAL_MS) {
    enviarTelemetriaUDP();
    lastTelemetriaUdpMs = millis();
  }
  delay(1000);  // evaluar cada segundo
}

void setup() {
  Serial.begin(115200);
  Serial1.begin(115200);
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

  // ========== INICIALIZAR FLASH ==========
  pinMode(FLASH_PIN, OUTPUT);
  digitalWrite(FLASH_PIN, LOW);  // Asegurar que empiece apagado

  // ========== INICIALIZAR CAMARA + WIFI ==========
  bool camaraOK = configurarCamara();
  if (camaraOK) {
    Serial.println("Camara inicializada");
  }
  conectarWiFiParaCamara();
  if (WiFi.status() == WL_CONNECTED) {
    udpBmo.begin(UDP_COMANDOS_PORT);
    Serial.print("UDP escuchando en puerto ");
    Serial.println(UDP_COMANDOS_PORT);
  }

  // ========== TAREA DE CAMARA EN CORE 0 ==========
  xTaskCreatePinnedToCore(
    tareaCamaraCore0,
    "CamaraCore0",
    12000,
    nullptr,
    1,
    nullptr,
    0);

  Serial.println("Sistema inicializado correctamente");
}
