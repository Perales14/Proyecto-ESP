# Catálogo de Funciones del Sistema BMO

Este documento define el comportamiento programado para BMO. Las funciones están estructuradas por módulos para facilitar su integración en la máquina de estados del ESP32 y en el esquema de herramientas (Function Calling) del servidor LLM.

---

## FASE 1: NÚCLEO BASE Y ESTADOS

### Gestor de Expresiones, Reloj y Modo Reposo

- **Descripción:** Controla la "cara" de BMO y su función de reloj de escritorio. Muestra expresiones vivas (feliz, atento, dudoso) durante la interacción. Si no hay actividad en el entorno por un tiempo, BMO entra en reposo: atenúa la pantalla, cierra los ojos y muestra la hora actual de forma continua.
- **Hardware Utilizado:** Pantalla TFT 4.3", Sensor Ultrasónico (HC-SR04), Módulo RTC (DS3231M).
- **Tipo de Activador (Trigger):** Tiempo de inactividad (Timeout en la lógica del ESP32) para entrar al modo reposo. Para salir de él, detección de nueva presencia usando el sensor ultrasónico (HC-SR04). Durante el reposo, actualización de la lectura de la hora actual con el módulo RTC DS3231M.
- **Salida del Sistema:** Renderizado de una imagen de fondo (ojos cerrados) y dibujo dinámico de texto (la hora) en la pantalla TFT 4.3", además de la reducción del PWM del brillo de la retroiluminación.

### Modo Pomodoro / Temporizador de Estudio

- **Descripción:** Asistente de productividad. BMO inicia un ciclo de trabajo (ej. 25 min) con una expresión de "concentración". Al terminar, avisa con una alarma amigable y pasa a "modo descanso" (5 min).
- **Hardware Utilizado:** Módulo RTC (DS3231M), Pantalla TFT 4.3", Módulo de Audio (MP3-TF-16P).
- **Tipo de Activador (Trigger):** Petición de voz procesada por el LLM mediante el micrófono de la Laptop ("Quiero estudiar", "Inicia pomodoro").
- **Salida del Sistema:** Dibujo de un cronómetro y cara de concentración en la pantalla TFT 4.3", y reproducción de audios pregrabados en la tarjeta SD usando el módulo MP3-TF-16P y bocina ("¡A trabajar!", "Hora de descansar").

### Despertador y Recordatorios

- **Descripción:** Sistema de alertas temporales independientes de la red. BMO interrumpe su estado actual a una hora especifica para emitir una alerta sonora y visual.
- **Hardware Utilizado:** Módulo RTC (DS3231M), Pantalla TFT 4.3", Módulo de Audio (MP3-TF-16P).
- **Tipo de Activador (Trigger):** Coincidencia estricta entre la lectura de hora actual del módulo RTC DS3231M y una variable de hora programada en el ESP32.
- **Salida del Sistema:** Cambio forzado a una animación de alerta en la pantalla TFT 4.3", y reproducción de una pista de alarma usando el módulo MP3-TF-16P.

---

## FASE 2: REACCIONES FÍSICAS Y CONTEXTO AMBIENTAL

### Saludo por Proximidad y Presencia

- **Descripción:** BMO detecta cuando alguien se acerca a su escritorio. Si es el primer encuentro del día, da los "buenos días". Si el usuario se aleja y vuelve, hace un saludo más casual.
- **Hardware Utilizado:** Sensor Ultrasónico (HC-SR04), Módulo de Audio (MP3-TF-16P).
- **Tipo de Activador (Trigger):** Lectura de un umbral de distancia bajo (ej. < 50 cm) con el sensor ultrasónico (HC-SR04), sostenido por un par de segundos.
- **Salida del Sistema:** Se interrumpe el estado de reposo, se dibuja una cara atenta/feliz en la pantalla TFT 4.3", y se reproduce una pista de saludo desde el módulo MP3-TF-16P.

### Termómetro Ambiental con Personalidad

- **Descripción:** BMO se queja o comenta sobre el clima de la habitación de manera autónoma.
- **Hardware Utilizado:** Sensor DHT11, Pantalla TFT 4.3", Módulo de Audio (MP3-TF-16P).
- **Tipo de Activador (Trigger):** Lecturas fuera del umbral de confort (ej. > 30°C o < 18°C) obtenidas por el sensor de temperatura DHT11.
- **Salida del Sistema:** Dibujo de una cara "sudando" o "temblando" en la pantalla TFT 4.3", y reproducción de frase pregrabada desde el módulo MP3-TF-16P ("Hace mucho calor aquí").

### Detección de Interacción Física (Maltrato / Mareo)

- **Descripción:** Le da presencia física al robot. Si alguien levanta a BMO bruscamente, lo empuja o lo pone de cabeza, este protesta instantáneamente.
- **Hardware Utilizado:** Acelerómetro/Giroscopio (MPU6050), Pantalla TFT 4.3", Módulo de Audio (MP3-TF-16P).
- **Tipo de Activador (Trigger):** Lectura de aceleración/inclinación con el acelerómetro MPU6050 que supere el umbral de estabilidad (cambios bruscos en los ejes X, Y o Z).
- **Salida del Sistema:** Renderizado de expresión de mareo, enojo o sorpresa en la pantalla TFT 4.3", seguido inmediatamente de un audio de protesta disparado en el módulo MP3-TF-16P.
<!--

### Personalidad Contextual por Hora

- **Descripción:** Ajusta la actitud base del sistema. Por la mañana usa volumen alto y animaciones enérgicas. Por la madrugada, usa volumen bajo y expresiones soñolientas.
- **Hardware Utilizado:** Módulo RTC (DS3231M).
- **Tipo de Activador (Trigger):** Lectura de la franja horaria actual mediante el módulo RTC DS3231M (Mañana, Tarde, Noche).
- **Salida del Sistema:** Cambio de la variable de volumen global que afecta al módulo MP3-TF-16P y selección de un "set" de caras distinto para renderizar en la pantalla TFT 4.3".
  -->

---

## FASE 3: INTEGRACIÓN LLM, VISIÓN Y LOGS

### Conversación Híbrida y Procesamiento LLM

- **Descripción:** BMO actúa como un asistente inteligente real. Escucha la orden en la PC, la procesa y manda los comandos físicos al ESP32.
- **Hardware Utilizado:** Laptop (Micrófono y Cerebro LLM), ESP32-S3 (Receptor de comandos JSON).
- **Tipo de Activador (Trigger):** Detección de "Wake-Word" o botón presionado en la interfaz de la Laptop, usando su propio micrófono para capturar el texto.
- **Salida del Sistema:** El ESP32 recibe un JSON de la PC por Serial/Bluetooth. Extrae los datos y, en consecuencia: 1) Cambia la cara en la pantalla TFT 4.3" a modo "Hablando", y 2) Ejecuta la instrucción de hardware (ej. mandar reproducir la pista de audio pregrabada especificada en el JSON usando el módulo MP3-TF-16P, o cambiar a un estado visual específico).

### Visión: "BMO te Observa" / Foto Espontánea

- **Descripción:** Uso del módulo de cámara para tomar "snapshots" o fotos divertidas desde la perspectiva del robot.
- **Hardware Utilizado:** ESP32-CAM, Laptop.
- **Tipo de Activador (Trigger):** Comando procesado por el LLM en la Laptop o presencia cercana sostenida detectada por el sensor ultrasónico (HC-SR04) del ESP32.
- **Salida del Sistema:** Captura de un frame en formato JPEG usando el lente de la ESP32-CAM, que se envía via red hacia la Laptop (para guardarse) y opcionalmente dibuja un "flash" en la pantalla TFT 4.3".

### Registro de Eventos (Telemetría de Escritorio)

- **Descripción:** BMO recopila un historial de lo que pasa en su entorno a lo largo del día para enviarlo a la PC.
- **Hardware Utilizado:** Todos los sensores locales, ESP32, Laptop.
- **Tipo de Activador (Trigger):** Activación de cualquier evento local (lecturas pico del DHT11, movimientos en el MPU6050, proximidad en el HC-SR04).
- **Salida del Sistema:** El ESP32 empaqueta un string JSON y lo transmite a través del puerto Serial o Bluetooth hacia la Laptop, donde un script de Python/Node.js lo guarda en un archivo log.
