#ifndef BMO_PROTOCOL_H
#define BMO_PROTOCOL_H

#include <ArduinoJson.h>

struct ComandoBMO {
  int cara;             // Expresiones base (Enum EstadoEmocional)
  String texto;         // Para la hora o el cronómetro
  int brillo;           // 0-100 para el PWM de la LCD
  int volumen;          // 0-100 para el audio
  String audio_local;   // Nombre del archivo .mp3 precargado
  String audio_stream;  // URL para el audio TTS de la IA
  String imagen_local;  // Nombre del archivo de imagen local (.jpeg/.jpg)
  String imagen_url;    // URL para descargar y mostrar una imagen
};

// Función para convertir el Struct a un String JSON (Para el ESP32-CAM)
String crearJsonComando(ComandoBMO cmd) {
  StaticJsonDocument<448> doc;
  doc["cara"]         = cmd.cara;
  doc["texto"]        = cmd.texto;
  doc["brillo"]       = cmd.brillo;
  doc["volumen"]      = cmd.volumen;
  doc["audio_local"]  = cmd.audio_local;
  doc["audio_stream"] = cmd.audio_stream;
  doc["imagen_local"] = cmd.imagen_local;
  doc["imagen_url"]   = cmd.imagen_url;

  String output;
  serializeJson(doc, output);
  return output;
}

// Función para llenar el Struct desde un JSON (Para el ESP32-S3)
bool cargarComandoDesdeJson(String json, ComandoBMO &cmd) {
  StaticJsonDocument<640> doc;
  DeserializationError error = deserializeJson(doc, json);
  
  if (error) return false;

  cmd.cara         = doc["cara"] | 0;
  cmd.texto        = doc["texto"].as<String>();
  cmd.brillo       = doc["brillo"] | 100;
  cmd.volumen      = doc["volumen"] | 50;
  cmd.audio_local  = doc["audio_local"].as<String>();
  cmd.audio_stream = doc["audio_stream"].as<String>();
  cmd.imagen_local = doc["imagen_local"].as<String>();
  cmd.imagen_url   = doc["imagen_url"].as<String>();
  
  return true;
}

#endif