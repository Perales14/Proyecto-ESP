# 🤖 BMO Control Panel - Guía de Pruebas

## Descripción

Esta es una interfaz web simple para probar el firmware del **ESP32-CAM** sin necesidad del ESP32-S3.

Te permite:

- Enviar comandos UDP (`FOTO`, `REPOSO`, `POMODORO`, `ALARMA`, etc.)
- Ver telemetría en vivo (temperatura, humedad, movimiento, etc.)
- Descargar y ver las imágenes capturadas
- Probar el flujo completo de captura → subida → visualización

---

## 🚀 Cómo empezar

### 1. Instalar dependencias

```bash
pip install -r requirements.txt
```

### 2. Configurar el ESP32-CAM

Antes de ejecutar el servidor, asegúrate de que en `Esp32_cam/Esp32_cam.ino` tienes:

- WIFI_SSID y WIFI_PASSWORD configurados correctamente
- CAMERA_UPLOAD_ENDPOINT apuntando a tu PC (por defecto: `http://10.82.166.174:5000/upload`)
- PC_IP configurada correctamente en el firmware

### 3. Subir el firmware al ESP32-CAM

Usa Arduino IDE o PlatformIO para subir el `.ino` al ESP32-CAM.

### 4. Ejecutar el servidor Flask

```bash
python Server_camera.py
```

Deberías ver algo como:

```
Iniciando servidor, esperando fotos del ESP32...
[UDP] Escuchando telemetria en puerto 4210
 * Running on http://0.0.0.0:5000
```

### 5. Abrir la interfaz de pruebas

Abre tu navegador en:

```
http://localhost:5000/
```

---

## 🎮 Botones disponibles

| Botón                | Comando          | Descripción                               |
| -------------------- | ---------------- | ----------------------------------------- |
| **REPOSO**           | `REPOSO`         | Modo reposo, muestra hora continua        |
| **SALUDAR**          | `SALUDAR`        | Envía saludo con audio                    |
| **FOTO (Sin Flash)** | `FOTO 0`         | Captura foto sin flash                    |
| **FOTO (Con Flash)** | `FOTO 1`         | Captura foto con flash                    |
| **POMODORO**         | `POMODORO <min>` | Inicia timer (default: 25 min)            |
| **ALARMA**           | `ALARMA HH:MM`   | Programa alarma (ej: `ALARMA 14:30`)      |
| **HABLAR**           | `HABLAR <audio>` | Reproduce audio (ej: `HABLAR rep_inicio`) |

---

## 📊 Telemetría en vivo

La interfaz muestra en tiempo real:

- **Estado**: Estado actual del ESP (IDLE, REPOSO, POMODORO, etc.)
- **Temperatura**: Sensor DHT11
- **Humedad**: Sensor DHT11
- **Hora**: RTC (si disponible)
- **Movimiento**: PIR sensor
- **Golpe**: MPU6050 detección de impacto
- **WiFi**: Estado de conexión
- **IP ESP**: Dirección IP del ESP32-CAM
- **Última actualización**: Timestamp del último mensaje UDP

---

## 📸 Galería

Las imágenes capturadas se muestran automáticamente en la galería:

1. Se guardan en `uploads/foto_YYYYMMDD_HHMMSS.jpg`
2. Se redimensionan automáticamente a **400x272** (tamaño de pantalla LCD)
3. Clickea cualquier imagen para verla en tamaño completo

---

## 🐛 Troubleshooting

### ESP32-CAM no aparece como Online

- Verifica que el WiFi esté conectado
- Revisa que `PC_IP` en el firmware coincida con tu IP de PC
- Intenta enviar un comando manualmente en la interfaz (puede iniciar la conexión)

### Las imágenes no se cargan

- Verifica el endpoint `/upload` está correcto en el firmware
- Revisa los logs del servidor para errores de procesamiento
- Comprueba el espacio disponible en `uploads/`

### Error en telemetría

- El servidor registra telemetría en `uploads/telemetry.csv`
- Si no ves datos, el ESP32-CAM aún no ha enviado nada
- Espera 5-10 segundos después de conectar WiFi

---

## 📁 Archivos generados

```
uploads/
  ├── foto_YYYYMMDD_HHMMSS.jpg  (imágenes capturadas)
  └── telemetry.csv              (registro de sensores)
```

---

## 🔗 Endpoints HTTP disponibles

| Endpoint             | Método | Descripción                  |
| -------------------- | ------ | ---------------------------- |
| `/`                  | GET    | Interfaz web                 |
| `/command`           | POST   | Enviar comando UDP           |
| `/upload`            | POST   | Subir imagen (usado por ESP) |
| `/uploads/<archivo>` | GET    | Descargar imagen             |
| `/api/telemetry`     | GET    | Último registro en JSON      |
| `/api/gallery`       | GET    | Lista de fotos (JSON)        |

---

## 💡 Ejemplo de uso

1. Abre `http://localhost:5000/`
2. Verifica que el ESP32-CAM esté **Online** (🟢)
3. Haz click en **FOTO (Sin Flash)**
4. Espera 2-3 segundos a que se procese
5. La imagen aparecerá en la **Galería**
6. Puedes descargarlo haciendo click

---

## 📝 Notas

- Todos los comandos se envían por **UDP puerto 4211**
- La telemetría se recibe por **UDP puerto 4210**
- Las imágenes se suben por **HTTP POST** al endpoint `/upload`
- El CSV se actualiza cada vez que recibe telemetría

¡Diviértete probando! 🎉
