from flask import Flask, request
from datetime import datetime

app = Flask(__name__)

# El endpoint '/upload' coincide con el link que pusimos en el ESP32
@app.route('/upload', methods=['POST'])
def recibir_foto():
    # El ESP32 nos manda los bytes crudos de la imagen en el cuerpo del request
    image_data = request.data 
    
    if image_data:
        # Generamos un nombre basado en la hora para que no se sobreescriban
        # Si prefieres que siempre sea foto.jpg, simplemente cámbialo abajo.
        timestamp = datetime.now().strftime("%Y%m%d_%H%M%S")
        filename = f'foto_{timestamp}.jpg' 
        
        with open(filename, 'wb') as f:
            f.write(image_data)
            
        print(f"[{datetime.now()}] ¡Foto recibida y guardada como {filename}!")
        return 'Exito', 200
    else:
        print("Petición recibida, pero sin datos de imagen.")
        return 'Sin datos', 400

if __name__ == '__main__':
    # host='0.0.0.0' expone el servidor a tu red local (esencial para que el ESP32 lo vea)
    # port=5000 es el puerto que definimos en la URL del ESP32
    print("Iniciando servidor, esperando fotos del ESP32...")
    app.run(host='0.0.0.0', port=5000)