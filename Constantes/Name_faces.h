  // Definición de las expresiones faciales (Pantalla TFT)
enum EstadoEmocional {
  // 1. Estados Base y de Interacción (Fases 1 y 3)
  REPOSO,         // Ojos cerrados, pantalla atenuada, muestra la hora continua[cite: 8, 13].
  FELIZ,          // Expresión viva usada en saludos y encuentros[cite: 8, 35].
  ATENTO,         // Expresión viva al detectar presencia o escuchar[cite: 8, 35].
  DUDOSO,         // Expresión viva durante el procesamiento de información[cite: 8].
  HABLANDO,       // Animación activa al recibir comandos JSON para audio/TTS[cite: 61].
  SONOLIENTO,     // Expresiones de madrugada reguladas por la franja horaria[cite: 51].

  // 2. Estados de Productividad y Tiempo (Fase 1)
  CONCENTRADO,    // Muestra cronómetro y cara de concentración en modo Pomodoro[cite: 15, 19].
  ALERTA,         // Animación de alerta visual forzada por el despertador[cite: 28].

  // 3. Reacciones Físicas y Ambientales (Fase 2)
  SUDANDO,        // El termómetro ambiental supera el umbral de confort alto[cite: 40].
  TEMBLANDO,      // El termómetro ambiental cae por debajo del umbral de confort[cite: 40].
  MAREADO,        // Aceleración brusca en los ejes detectada por el MPU6050[cite: 48].
  ENOJADO,        // Reacción de protesta ante maltrato físico[cite: 48].
  SORPRENDIDO,    // Reacción alternativa de protesta ante manipulación[cite: 48].

  // 4. Utilidades (Fase 3)
  FLASH           // Dibujo de un flash en pantalla al capturar una foto[cite: 69].
};