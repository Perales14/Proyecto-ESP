from flask import Flask, request, send_from_directory
from datetime import datetime
import socket
import threading
from pathlib import Path
from PIL import Image
import io
import json
import csv

app = Flask(__name__)
UPLOAD_DIR = Path(__file__).with_name("uploads")
UPLOAD_DIR.mkdir(exist_ok=True)
TELEMETRY_CSV = UPLOAD_DIR / 'telemetry.csv'

PC_UDP_LISTEN_PORT = 4210
ESP_UDP_COMMAND_PORT = 4211
last_esp_ip = None
last_telemetry = {}


def enviar_comando_esp(comando: str):
    global last_esp_ip
    if not last_esp_ip:
        print("[UDP] Todavia no se conoce la IP del ESP32.")
        return False

    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
      sock.sendto(comando.encode("utf-8"), (last_esp_ip, ESP_UDP_COMMAND_PORT))
    print(f"[UDP] Comando enviado a {last_esp_ip}:{ESP_UDP_COMMAND_PORT} -> {comando}")
    return True


def escuchar_telemetria():
    global last_esp_ip
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        sock.bind(("0.0.0.0", PC_UDP_LISTEN_PORT))
        print(f"[UDP] Escuchando telemetria en puerto {PC_UDP_LISTEN_PORT}")
        while True:
            data, addr = sock.recvfrom(2048)
            mensaje = data.decode("utf-8", errors="replace").strip()
            if not mensaje:
                continue

            last_esp_ip = addr[0]
            print(f"[UDP] {addr[0]}:{addr[1]} -> {mensaje}")

            # Parsear mensaje plano del ESP a diccionario
            try:
                parsed = parse_telemetria_plana(mensaje)
                parsed['ip'] = addr[0]
                parsed['port'] = addr[1]
                parsed['received_at'] = datetime.now().isoformat()
                # Guardar en CSV
                append_telemetria_csv(parsed)
                # Guardar último registro en memoria
                global last_telemetry
                last_telemetry = parsed
                print(f"✓ {json.dumps(parsed)}")
            except Exception as e:
                print(f"Error parseando telemetria: {e}")


@app.route("/command", methods=["POST"])
def command():
    contenido = request.get_data(as_text=True).strip() or request.form.get("command", "").strip()
    if not contenido:
        return "Sin comando", 400

    if enviar_comando_esp(contenido):
        return "Enviado", 200
    return "ESP sin IP conocida", 409


def parse_telemetria_plana(mensaje: str) -> dict:
    # Formato esperado: SENSORES|estado=Idle|temp=10|hum=15|hora=14|min=30|...
    out = {}
    parts = mensaje.split('|')
    if len(parts) == 0:
        return out
    # primera parte puede ser etiqueta
    if parts[0].upper().startswith('SENSORES'):
        parts = parts[1:]

    for token in parts:
        if '=' in token:
            k, v = token.split('=', 1)
            k = k.strip()
            v = v.strip()
            # intentar convertir numericos
            if v.isdigit():
                out[k] = int(v)
            else:
                try:
                    out[k] = float(v)
                except:
                    out[k] = v
        else:
            # token sin '=' lo dejamos como bandera
            out[token] = True
    return out


def append_telemetria_csv(record: dict):
    # Asegura archivo CSV con cabeceras
    fieldnames = list(record.keys())
    write_header = False
    if not TELEMETRY_CSV.exists():
        write_header = True

    # Si el archivo existe, leer cabecera existente y alinear campos
    if TELEMETRY_CSV.exists():
        with open(TELEMETRY_CSV, 'r', newline='', encoding='utf-8') as f:
            reader = csv.reader(f)
            try:
                header = next(reader)
            except StopIteration:
                header = []
        # unir campos sin duplicar y mantener orden
        for k in fieldnames:
            if k not in header:
                header.append(k)
        fieldnames = header
    # Escribir (append) la fila
    with open(TELEMETRY_CSV, 'a', newline='', encoding='utf-8') as f:
        writer = csv.DictWriter(f, fieldnames=fieldnames)
        if write_header:
            writer.writeheader()
        # Asegurar que todas las keys estén presentes
        row = {k: record.get(k, '') for k in fieldnames}
        writer.writerow(row)

# El endpoint '/upload' coincide con el link que pusimos en el ESP32
@app.route('/upload', methods=['POST'])
def recibir_foto():
    # El ESP32 nos manda los bytes crudos de la imagen en el cuerpo del request
    image_data = request.data 
    
    if image_data:
        # Generamos un nombre basado en la hora para que no se sobreescriban
        timestamp = datetime.now().strftime("%Y%m%d_%H%M%S")
        filename = f'foto_{timestamp}.jpg'

        # Redimensionar la imagen en Python a 400x272, preservando aspecto y centrando
        try:
            img = Image.open(io.BytesIO(image_data)).convert('RGB')
            target_w, target_h = 400, 272
            # escalar manteniendo aspecto
            img.thumbnail((target_w, target_h), Image.LANCZOS)
            # pegar en fondo negro del tamaño objetivo
            canvas = Image.new('RGB', (target_w, target_h), (0, 0, 0))
            x = (target_w - img.width) // 2
            y = (target_h - img.height) // 2
            canvas.paste(img, (x, y))

            file_path = UPLOAD_DIR / filename
            canvas.save(str(file_path), format='JPEG', quality=85)
            print(f"[{datetime.now()}] Foto recibida, redimensionada y guardada como {filename} ({target_w}x{target_h})")
            url_publica = request.host_url.rstrip('/') + f'/uploads/{filename}'
            return url_publica, 200
        except Exception as e:
            print(f"Error procesando imagen: {e}")
            return 'Error procesando imagen', 500
    else:
        print("Petición recibida, pero sin datos de imagen.")
        return 'Sin datos', 400


@app.route('/uploads/<path:filename>', methods=['GET'])
def servir_upload(filename):
    return send_from_directory(UPLOAD_DIR, filename)


@app.route('/', methods=['GET'])
def index():
    # Servir la interfaz de pruebas
    ui_file = Path(__file__).with_name('test_ui.html')
    if ui_file.exists():
        return send_from_directory(ui_file.parent, 'test_ui.html')
    return "test_ui.html no encontrado", 404


@app.route('/api/telemetry', methods=['GET'])
def api_telemetry():
    if not last_telemetry:
        return json.dumps({
            'estado': 'UNKNOWN',
            'temp': 0,
            'hum': 0,
            'hora': 0,
            'min': 0,
            'mov': False,
            'golpe': False,
            'wifi': False,
            'ip': 'N/A',
            'received_at': datetime.now().isoformat()
        }), 200, {'Content-Type': 'application/json'}
    return json.dumps(last_telemetry), 200, {'Content-Type': 'application/json'}


@app.route('/api/gallery', methods=['GET'])
def api_gallery():
    files = []
    if UPLOAD_DIR.exists():
        files = sorted([f.name for f in UPLOAD_DIR.glob('foto_*.jpg')], reverse=True)
    return json.dumps(files), 200, {'Content-Type': 'application/json'}

if __name__ == '__main__':
    # host='0.0.0.0' expone el servidor a tu red local (esencial para que el ESP32 lo vea)
    # port=5000 es el puerto que definimos en la URL del ESP32
    print("Iniciando servidor, esperando fotos del ESP32...")
    threading.Thread(target=escuchar_telemetria, daemon=True).start()
    app.run(host='0.0.0.0', port=5000)