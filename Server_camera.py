from flask import Flask, request, send_from_directory
from datetime import datetime
import socket
import threading
from pathlib import Path
from PIL import Image
import io

app = Flask(__name__)
UPLOAD_DIR = Path(__file__).with_name("uploads")
UPLOAD_DIR.mkdir(exist_ok=True)

PC_UDP_LISTEN_PORT = 4210
ESP_UDP_COMMAND_PORT = 4211
last_esp_ip = None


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


@app.route("/command", methods=["POST"])
def command():
    contenido = request.get_data(as_text=True).strip() or request.form.get("command", "").strip()
    if not contenido:
        return "Sin comando", 400

    if enviar_comando_esp(contenido):
        return "Enviado", 200
    return "ESP sin IP conocida", 409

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

if __name__ == '__main__':
    # host='0.0.0.0' expone el servidor a tu red local (esencial para que el ESP32 lo vea)
    # port=5000 es el puerto que definimos en la URL del ESP32
    print("Iniciando servidor, esperando fotos del ESP32...")
    threading.Thread(target=escuchar_telemetria, daemon=True).start()
    app.run(host='0.0.0.0', port=5000)