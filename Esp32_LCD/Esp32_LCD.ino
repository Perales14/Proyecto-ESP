#include <Arduino.h>
#include <Arduino_GFX_Library.h>
#include <SPI.h>
#include <SD.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include "Audio.h"

#include <../Constantes/Struct.h>
#include <../Constantes/BMO_protocol.h>
#include <../Constantes/Name_faces.h>
#include <../Constantes/Name_speak.h>
#include <../Constantes/States.h>

// --- LCD ---
#define TFT_WIDTH 480
#define TFT_HEIGHT 272
#define TFT_ROTATION 0
#define LCD_BL 1

// --- SD ---
#define SD_SCLK 12
#define SD_MISO 13
#define SD_MOSI 11
#define SD_CS 10

// --- AUDIO I2S (NS4168) ---
#define I2S_BCLK 42
#define I2S_LRCK 2
#define I2S_DOUT 41

// --- UART ---
#define UART_RX 18
#define UART_TX 17

// --- WiFi ---
const char *WIFI_SSID = "A1";
const char *WIFI_PASSWORD = "noyc8191";

// --- COLORES ---
#define COLOR_BLACK 0x0000
#define COLOR_WHITE 0xFFFF
#define COLOR_BLUE 0x001F
#define COLOR_GRAY 0x8410

// --- DISPLAY BUS ---
Arduino_DataBus *bus = new Arduino_ESP32QSPI(
	45,
	47,
	21,
	48,
	40,
	39
);

Arduino_GFX *gfx = new Arduino_NV3041A(
	bus,
	GFX_NOT_DEFINED,
	TFT_ROTATION,
	true
);

SPIClass spiSD(HSPI);
Audio audio;

static uint16_t line565[TFT_WIDTH];
static uint8_t bmpRow[(TFT_WIDTH * 3) + 4];

bool sdOK = false;
String serialBuffer = "";

int last_face = -1;
String last_text = "";
String last_audio = "";
String last_image = "";
String last_image_path = "";
int last_brightness = -1;
int last_volume = -1;

uint16_t color565(uint8_t r, uint8_t g, uint8_t b) {
	return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
}

uint16_t read16(File &f) {
	uint16_t v;
	f.read((uint8_t *)&v, 2);
	return v;
}

uint32_t read32(File &f) {
	uint32_t v;
	f.read((uint8_t *)&v, 4);
	return v;
}

int32_t readS32(File &f) {
	return (int32_t)read32(f);
}

void backlightOn() {
	pinMode(LCD_BL, OUTPUT);
	digitalWrite(LCD_BL, HIGH);
}

void setBrightness(int brillo) {
	if (brillo < 0) brillo = 0;
	if (brillo > 100) brillo = 100;
	if (brillo == last_brightness) return;
	last_brightness = brillo;

	int pwm = map(brillo, 0, 100, 0, 255);
	// ledcWrite(0, pwm);
  analogWrite(LCD_BL, pwm);
}

bool initDisplay() {
	backlightOn();
	delay(50);

	if (!gfx->begin()) {
		Serial.println("ERROR: gfx->begin() fallo");
		return false;
	}

	gfx->setRotation(TFT_ROTATION);
	gfx->fillScreen(COLOR_BLACK);
	return true;
}

bool initSDCard() {
	spiSD.begin(SD_SCLK, SD_MISO, SD_MOSI, SD_CS);

	if (!SD.begin(SD_CS, spiSD)) {
		Serial.println("No se pudo montar la microSD");
		return false;
	}

	uint8_t cardType = SD.cardType();
	if (cardType == CARD_NONE) {
		Serial.println("No hay microSD insertada");
		return false;
	}

	return true;
}

bool ensureWiFi() {
	if (WiFi.status() == WL_CONNECTED) {
		return true;
	}

	WiFi.mode(WIFI_STA);
	WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

	unsigned long t0 = millis();
	while (WiFi.status() != WL_CONNECTED && (millis() - t0) < 10000) {
		delay(200);
	}

	return WiFi.status() == WL_CONNECTED;
}

String normalizeSdPath(const String &name) {
	if (name.length() == 0) return name;
	if (name.startsWith("/")) return name;
	return "/" + name;
}

bool drawBmp24Flexible(const char *path) {
	File f = SD.open(path, FILE_READ);
	if (!f) {
		Serial.print("No se pudo abrir ");
		Serial.println(path);
		return false;
	}

	if (read16(f) != 0x4D42) {
		Serial.print(path);
		Serial.println(" no es BMP valido");
		f.close();
		return false;
	}

	(void)read32(f);
	(void)read32(f);
	uint32_t dataOffset = read32(f);

	uint32_t dibSize = read32(f);
	if (dibSize < 40) {
		Serial.print(path);
		Serial.println(": DIB header no soportado");
		f.close();
		return false;
	}

	int32_t width = readS32(f);
	int32_t heightSigned = readS32(f);
	uint16_t planes = read16(f);
	uint16_t bpp = read16(f);
	uint32_t compression = read32(f);

	if (planes != 1 || bpp != 24 || compression != 0) {
		Serial.print(path);
		Serial.println(": usa BMP 24-bit sin compresion");
		f.close();
		return false;
	}

	bool topDown = false;
	int32_t height = heightSigned;
	if (heightSigned < 0) {
		topDown = true;
		height = -heightSigned;
	}

	if (width > TFT_WIDTH || height > TFT_HEIGHT) {
		Serial.print(path);
		Serial.println(": excede resolucion maxima");
		f.close();
		return false;
	}

	uint32_t rowSize = ((width * 3) + 3) & ~3;
	int xOffset = (TFT_WIDTH - width) / 2;
	int yOffset = (TFT_HEIGHT - height) / 2;

	gfx->fillScreen(COLOR_BLACK);

	for (int row = 0; row < height; row++) {
		uint32_t bmpRowIndex = topDown ? row : (height - 1 - row);
		uint32_t pos = dataOffset + (bmpRowIndex * rowSize);

		if (!f.seek(pos)) {
			Serial.print(path);
			Serial.print(": seek fallo en fila ");
			Serial.println(row);
			f.close();
			return false;
		}

		size_t n = f.read(bmpRow, rowSize);
		if (n != rowSize) {
			Serial.print(path);
			Serial.print(": lectura incompleta en fila ");
			Serial.println(row);
			f.close();
			return false;
		}

		for (int x = 0; x < width; x++) {
			uint8_t b = bmpRow[x * 3 + 0];
			uint8_t g = bmpRow[x * 3 + 1];
			uint8_t r = bmpRow[x * 3 + 2];
			line565[x] = color565(r, g, b);
		}

		gfx->draw16bitRGBBitmap(xOffset, yOffset + row, line565, width, 1);
		if ((row & 15) == 0) {
			yield();
		}
	}

	f.close();
	return true;
}

void drawFaceText(const char *label) {
	gfx->fillScreen(COLOR_BLACK);
	gfx->setTextColor(COLOR_WHITE);
	gfx->setTextSize(3);
	gfx->setCursor(20, 30);
	gfx->println("Cara:");
	gfx->setTextSize(2);
	gfx->setCursor(20, 80);
	gfx->println(label);
}

const char *faceToPath(int faceId) {
	switch (faceId) {
		case REPOSO:        return "/faces/reposo.bmp";
		case FELIZ:         return "/faces/feliz.bmp";
		case ATENTO:        return "/faces/atento.bmp";
		case DUDOSO:        return "/faces/dudoso.bmp";
		case HABLANDO:      return "/faces/hablando.bmp";
		case SONOLIENTO:    return "/faces/sonoliento.bmp";
		case CONCENTRADO:   return "/faces/concentrado.bmp";
		case ALERTA:        return "/faces/alerta.bmp";
		case SUDANDO:       return "/faces/sudando.bmp";
		case TEMBLANDO:     return "/faces/temblando.bmp";
		case MAREADO:       return "/faces/mareado.bmp";
		case ENOJADO:       return "/faces/enojado.bmp";
		case SORPRENDIDO:   return "/faces/sorprendido.bmp";
		case FLASH:         return "/faces/flash.bmp";
		default: return "";
	}
}

void drawFace(int faceId) {
	if (faceId == last_face) return;
	last_face = faceId;

	if (sdOK) {
		const char *path = faceToPath(faceId);
		if (path[0] != '\0' && SD.exists(path)) {
			if (drawBmp24Flexible(path)) return;
		}
	}

	// Fallback a texto
	switch (faceId) {
		case REPOSO: drawFaceText("REPOSO"); break;
		case FELIZ: drawFaceText("FELIZ"); break;
		case ATENTO: drawFaceText("ATENTO"); break;
		case DUDOSO: drawFaceText("DUDOSO"); break;
		case HABLANDO: drawFaceText("HABLANDO"); break;
		case SONOLIENTO: drawFaceText("SONOLIENTO"); break;
		case CONCENTRADO: drawFaceText("CONCENTRADO"); break;
		case ALERTA: drawFaceText("ALERTA"); break;
		case SUDANDO: drawFaceText("SUDANDO"); break;
		case TEMBLANDO: drawFaceText("TEMBLANDO"); break;
		case MAREADO: drawFaceText("MAREADO"); break;
		case ENOJADO: drawFaceText("ENOJADO"); break;
		case SORPRENDIDO: drawFaceText("SORPRENDIDO"); break;
		case FLASH: drawFaceText("FLASH"); break;
		default: drawFaceText("DESCONOCIDO"); break;
	}
}

void drawTextOverlay(const String &text) {
	if (text == last_text) return;
	last_text = text;

	gfx->fillRect(0, TFT_HEIGHT - 40, TFT_WIDTH, 40, COLOR_BLACK);
	gfx->setTextColor(COLOR_WHITE);
	gfx->setTextSize(2);
	gfx->setCursor(10, TFT_HEIGHT - 30);
	gfx->println(text);
}

bool downloadUrlToFile(const String &url, const String &path) {
	if (!sdOK) return false;
	if (!ensureWiFi()) return false;

	HTTPClient http;
	http.begin(url);
	int httpCode = http.GET();
	if (httpCode != 200) {
		http.end();
		return false;
	}

	File f = SD.open(path, FILE_WRITE);
	if (!f) {
		http.end();
		return false;
	}

	WiFiClient *stream = http.getStreamPtr();
	uint8_t buffer[512];
	int len = http.getSize();
	while (http.connected() && (len > 0 || len == -1)) {
		size_t size = stream->available();
		if (size) {
			int c = stream->readBytes(buffer, ((size > sizeof(buffer)) ? sizeof(buffer) : size));
			f.write(buffer, c);
			if (len > 0) len -= c;
		}
		delay(1);
	}

	f.close();
	http.end();
	return true;
}

void playAudio(const String &audioSrc) {
	if (audioSrc.length() == 0) return;
	if (audioSrc == last_audio) return;

	last_audio = audioSrc;
	if (audioSrc.startsWith("http://") || audioSrc.startsWith("https://")) {
		if (!ensureWiFi()) return;
		audio.connecttohost(audioSrc.c_str());
	} else {
		if (!sdOK) return;
		String path = normalizeSdPath(audioSrc);
		audio.connecttoFS(SD, path.c_str());
	}
}

void showImageLocal(const String &path) {
	if (!sdOK) return;
	if (path == last_image_path) return;
	last_image_path = path;
	drawBmp24Flexible(path.c_str());
}

void showImageFromUrl(const String &url) {
	if (url == last_image) return;
	last_image = url;
	String cachePath = "/net.jpg";
	if (downloadUrlToFile(url, cachePath)) {
		last_image_path = cachePath;
		drawBmp24Flexible(cachePath.c_str());
	}
}

void handleComando(const ComandoBMO &cmd) {
	// brillo y volumen
	setBrightness(cmd.brillo);

	int vol = map(cmd.volumen, 0, 100, 0, 21);
	if (vol != last_volume) {
		last_volume = vol;
		audio.setVolume(vol);
	}

	// imagen
	if (cmd.imagen_url.length() > 0) {
		showImageFromUrl(cmd.imagen_url);
	} else if (cmd.imagen_local.length() > 0) {
		showImageLocal(normalizeSdPath(cmd.imagen_local));
	} else {
		drawFace(cmd.cara);
	}

	// texto
	if (cmd.texto.length() > 0) {
		drawTextOverlay(cmd.texto);
	}

	// audio
	if (cmd.audio_stream.length() > 0) {
		playAudio(cmd.audio_stream);
	} else if (cmd.audio_local.length() > 0) {
		playAudio(cmd.audio_local);
	}
}

void readSerialCommands() {
	while (Serial1.available() > 0) {
		char c = (char)Serial1.read();
		if (c == '\n') {
			String line = serialBuffer;
			serialBuffer = "";
			line.trim();
			if (line.length() > 0) {
				ComandoBMO cmd;
				if (cargarComandoDesdeJson(line, cmd)) {
					handleComando(cmd);
				} else {
					Serial.println("JSON invalido en Serial1");
				}
			}
		} else if (c != '\r') {
			serialBuffer += c;
			if (serialBuffer.length() > 1024) {
				serialBuffer = "";
			}
		}
	}
}

void setup() {
	Serial.begin(115200);
	Serial1.begin(115200, SERIAL_8N1, UART_RX, UART_TX);

	// ledcSetup(0, 5000, 8);
	// ledcAttach(LCD_BL, 0, );
  // ledcAttach(LCD_BL, 5000, 8);
  pinMode(LCD_BL,OUTPUT);
	setBrightness(100);

	if (!initDisplay()) {
		while (true) { delay(1000); }
	}

	sdOK = initSDCard();

	audio.setPinout(I2S_BCLK, I2S_LRCK, I2S_DOUT);
	audio.setVolume(19);

	gfx->fillScreen(COLOR_BLACK);
	gfx->setTextColor(COLOR_WHITE);
	gfx->setTextSize(2);
	gfx->setCursor(10, 10);
	gfx->println("ESP32-S3 listo");
}

void loop() {
	readSerialCommands();
	audio.loop();
}