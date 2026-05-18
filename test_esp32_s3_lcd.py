#!/usr/bin/env python3
"""
Test harness para ESP32-S3 LCD + Audio
Envía comandos JSON por Serial para probar caras, audio, brillo, texto, imágenes
"""

import serial
import json
import sys
import time
from typing import Optional

# --- CONFIGURACIÓN ---
SERIAL_PORT = "COM3"  # Cambiar según tu puerto
SERIAL_BAUD = 115200
TIMEOUT = 2

# --- CONSTANTES (DEBEN COINCIDIR CON ESP32) ---
class Caras:
    REPOSO = 0
    FELIZ = 1
    ATENTO = 2
    DUDOSO = 3
    HABLANDO = 4
    SONOLIENTO = 5
    CONCENTRADO = 6
    ALERTA = 7
    SUDANDO = 8
    TEMBLANDO = 9
    MAREADO = 10
    ENOJADO = 11
    SORPRENDIDO = 12
    FLASH = 13

CARA_NOMBRES = {
    0: "REPOSO",
    1: "FELIZ",
    2: "ATENTO",
    3: "DUDOSO",
    4: "HABLANDO",
    5: "SONOLIENTO",
    6: "CONCENTRADO",
    7: "ALERTA",
    8: "SUDANDO",
    9: "TEMBLANDO",
    10: "MAREADO",
    11: "ENOJADO",
    12: "SORPRENDIDO",
    13: "FLASH",
}

# --- AUDIOS DISPONIBLES (SD o streaming) ---
AUDIOS_DISPONIBLES = {
    "reposo": "/audios/reposo.mp3",
    "hola": "/audios/hola.mp3",
    "alerta": "/audios/alerta.mp3",
    "url_demo": "https://www.soundhelix.com/examples/mp3/SoundHelix-Song-1.mp3",  # Demo URL
}

# --- IMAGENES DISPONIBLES ---
IMAGENES_DISPONIBLES = {
    "demo_local": "/imagenes/demo.bmp",
    "demo_url": "https://upload.wikimedia.org/wikipedia/commons/thumb/e/ec/Mona_Lisa%2C_by_Leonardo_da_Vinci%2C_from_C2RMF_retouched.jpg/600px-Mona_Lisa%2C_by_Leonardo_da_Vinci%2C_from_C2RMF_retouched.jpg",
}


class ComandoBMO:
    """Struct equivalente a ComandoBMO en C++"""
    def __init__(
        self,
        cara: int = Caras.REPOSO,
        texto: str = "",
        brillo: int = 100,
        volumen: int = 50,
        audio_local: str = "",
        audio_stream: str = "",
        imagen_local: str = "",
        imagen_url: str = "",
    ):
        self.cara = cara
        self.texto = texto
        self.brillo = brillo
        self.volumen = volumen
        self.audio_local = audio_local
        self.audio_stream = audio_stream
        self.imagen_local = imagen_local
        self.imagen_url = imagen_url

    def to_json(self) -> str:
        """Convierte a JSON para enviar por Serial"""
        data = {
            "cara": self.cara,
            "texto": self.texto,
            "brillo": self.brillo,
            "volumen": self.volumen,
            "audio_local": self.audio_local,
            "audio_stream": self.audio_stream,
            "imagen_local": self.imagen_local,
            "imagen_url": self.imagen_url,
        }
        return json.dumps(data)

    def __repr__(self) -> str:
        cara_nombre = CARA_NOMBRES.get(self.cara, "DESCONOCIDO")
        return f"ComandoBMO(cara={cara_nombre}, texto='{self.texto}', brillo={self.brillo}, volumen={self.volumen})"


class EspeaS3Tester:
    def __init__(self, port: str = SERIAL_PORT, baud: int = SERIAL_BAUD):
        self.port = port
        self.baud = baud
        self.ser: Optional[serial.Serial] = None

    def conectar(self) -> bool:
        """Conecta al puerto serial"""
        try:
            self.ser = serial.Serial(self.port, self.baud, timeout=TIMEOUT)
            time.sleep(1)  # Esperar a que el ESP32 se reinicie
            print(f"✓ Conectado a {self.port} @ {self.baud} baud")
            return True
        except Exception as e:
            print(f"✗ Error al conectar: {e}")
            return False

    def desconectar(self):
        """Cierra el puerto serial"""
        if self.ser:
            self.ser.close()
            print("Desconectado")

    def enviar_comando(self, cmd: ComandoBMO) -> bool:
        """Envía un comando JSON por serial"""
        if not self.ser or not self.ser.is_open:
            print("✗ Puerto serial no abierto")
            return False

        json_str = cmd.to_json()
        print(f"→ Enviando: {cmd}")
        print(f"  JSON: {json_str}")

        try:
            self.ser.write((json_str + "\n").encode("utf-8"))
            self.ser.flush()
            return True
        except Exception as e:
            print(f"✗ Error al enviar: {e}")
            return False

    def leer_respuestas(self, timeout: float = 2.0):
        """Lee líneas de respuesta del ESP32"""
        if not self.ser or not self.ser.is_open:
            return

        t0 = time.time()
        while time.time() - t0 < timeout:
            if self.ser.in_waiting > 0:
                try:
                    line = self.ser.readline().decode("utf-8").strip()
                    if line:
                        print(f"← {line}")
                except:
                    pass
            time.sleep(0.05)

    def menu_caras(self) -> int:
        """Menú interactivo de caras"""
        print("\n=== CARAS DISPONIBLES ===")
        for num, nombre in CARA_NOMBRES.items():
            print(f"  {num:2d}. {nombre}")
        print(f"  99. Volver")

        try:
            choice = int(input("\nSelecciona cara: "))
            if choice == 99:
                return -1
            if choice in CARA_NOMBRES:
                return choice
        except ValueError:
            pass

        print("✗ Opción inválida")
        return -1

    def menu_audios(self) -> str:
        """Menú de audios"""
        print("\n=== AUDIOS DISPONIBLES ===")
        for i, (nombre, path) in enumerate(AUDIOS_DISPONIBLES.items(), 1):
            print(f"  {i}. {nombre:15s} -> {path}")
        print(f"  0. Ninguno")

        try:
            choice = int(input("\nSelecciona audio: "))
            if choice == 0:
                return ""
            items = list(AUDIOS_DISPONIBLES.values())
            if 1 <= choice <= len(items):
                return items[choice - 1]
        except ValueError:
            pass

        print("✗ Opción inválida")
        return ""

    def menu_imagenes(self) -> tuple[str, str]:
        """Menú de imágenes (local o URL)"""
        print("\n=== IMÁGENES DISPONIBLES ===")
        for i, (nombre, path) in enumerate(IMAGENES_DISPONIBLES.items(), 1):
            tipo = "URL" if path.startswith("http") else "Local"
            print(f"  {i}. {nombre:15s} ({tipo})")
        print(f"  0. Ninguno")

        try:
            choice = int(input("\nSelecciona imagen: "))
            if choice == 0:
                return ("", "")
            items = list(IMAGENES_DISPONIBLES.values())
            if 1 <= choice <= len(items):
                path = items[choice - 1]
                if path.startswith("http"):
                    return ("", path)
                else:
                    return (path, "")
        except ValueError:
            pass

        print("✗ Opción inválida")
        return ("", "")

    def menu_principal(self):
        """Menú principal interactivo"""
        while True:
            print("\n" + "=" * 50)
            print("ESP32-S3 LCD + Audio Test Tool")
            print("=" * 50)
            print("  1. Enviar cara con valores por defecto")
            print("  2. Enviar cara + audio")
            print("  3. Enviar cara + imagen")
            print("  4. Enviar cara + audio + imagen")
            print("  5. Prueba rápida (todas las caras)")
            print("  6. Test de brillo (0-100)")
            print("  7. Test de volumen (0-100)")
            print("  8. Test de texto personalizado")
            print("  9. Salir")

            try:
                choice = input("\nOpción: ").strip()

                if choice == "1":
                    cara = self.menu_caras()
                    if cara >= 0:
                        cmd = ComandoBMO(cara=cara)
                        self.enviar_comando(cmd)
                        self.leer_respuestas()

                elif choice == "2":
                    cara = self.menu_caras()
                    if cara >= 0:
                        audio_local = self.menu_audios()
                        cmd = ComandoBMO(cara=cara, audio_local=audio_local)
                        self.enviar_comando(cmd)
                        self.leer_respuestas()

                elif choice == "3":
                    cara = self.menu_caras()
                    if cara >= 0:
                        img_local, img_url = self.menu_imagenes()
                        cmd = ComandoBMO(
                            cara=cara, imagen_local=img_local, imagen_url=img_url
                        )
                        self.enviar_comando(cmd)
                        self.leer_respuestas()

                elif choice == "4":
                    cara = self.menu_caras()
                    if cara >= 0:
                        audio_local = self.menu_audios()
                        img_local, img_url = self.menu_imagenes()
                        cmd = ComandoBMO(
                            cara=cara,
                            audio_local=audio_local,
                            imagen_local=img_local,
                            imagen_url=img_url,
                        )
                        self.enviar_comando(cmd)
                        self.leer_respuestas()

                elif choice == "5":
                    print("\n⏱ Prueba rápida de todas las caras...")
                    for cara_id, cara_nombre in CARA_NOMBRES.items():
                        cmd = ComandoBMO(cara=cara_id, texto=cara_nombre)
                        self.enviar_comando(cmd)
                        time.sleep(0.5)

                elif choice == "6":
                    try:
                        brillo = int(input("Brillo (0-100): "))
                        if 0 <= brillo <= 100:
                            cmd = ComandoBMO(brillo=brillo, texto=f"Brillo: {brillo}%")
                            self.enviar_comando(cmd)
                            self.leer_respuestas()
                    except ValueError:
                        print("✗ Número inválido")

                elif choice == "7":
                    try:
                        volumen = int(input("Volumen (0-100): "))
                        if 0 <= volumen <= 100:
                            cmd = ComandoBMO(
                                volumen=volumen, texto=f"Volumen: {volumen}%"
                            )
                            self.enviar_comando(cmd)
                            self.leer_respuestas()
                    except ValueError:
                        print("✗ Número inválido")

                elif choice == "8":
                    texto = input("Texto a mostrar: ").strip()
                    if texto:
                        cmd = ComandoBMO(cara=Caras.HABLANDO, texto=texto)
                        self.enviar_comando(cmd)
                        self.leer_respuestas()

                elif choice == "9":
                    print("Saliendo...")
                    break

                else:
                    print("✗ Opción inválida")

            except KeyboardInterrupt:
                print("\n✗ Cancelado por el usuario")
                break
            except Exception as e:
                print(f"✗ Error: {e}")


def main():
    if len(sys.argv) > 1:
        port = sys.argv[1]
    else:
        port = SERIAL_PORT

    tester = EspeaS3Tester(port=port)

    if not tester.conectar():
        return 1

    try:
        tester.menu_principal()
    finally:
        tester.desconectar()

    return 0


if __name__ == "__main__":
    sys.exit(main())
