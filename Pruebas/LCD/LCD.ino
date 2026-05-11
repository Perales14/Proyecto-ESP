#include <Arduino.h>
#include <Arduino_GFX_Library.h>
#include <SPI.h>
#include <SD.h>

#define TFT_WIDTH     480
#define TFT_HEIGHT    272
#define TFT_ROTATION  0
#define LCD_BL        1

#define COLOR_BLACK   0x0000
#define COLOR_WHITE   0xFFFF
#define COLOR_RED     0xF800
#define COLOR_GREEN   0x07E0
#define COLOR_BLUE    0x001F
#define COLOR_YELLOW  0xFFE0
#define COLOR_CYAN    0x07FF
#define COLOR_MAGENTA 0xF81F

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

#define SD_SCLK  12
#define SD_MISO  13
#define SD_MOSI  11
#define SD_CS    10

SPIClass spiSD(HSPI);
bool sdOK = false;

static uint16_t line565[TFT_WIDTH];
static uint8_t bmpRow[(TFT_WIDTH * 3) + 4];

uint16_t color565(uint8_t r, uint8_t g, uint8_t b) {
  return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
}

uint16_t wheel565(uint8_t p) {
  if (p < 85) {
    return color565(255 - p * 3, p * 3, 0);
  } else if (p < 170) {
    p -= 85;
    return color565(0, 255 - p * 3, p * 3);
  } else {
    p -= 170;
    return color565(p * 3, 0, 255 - p * 3);
  }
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

void showBootScreen(const char *line2 = nullptr) {
  gfx->fillScreen(COLOR_BLACK);

  gfx->fillRoundRect(20, 20, 440, 55, 10, color565(20, 120, 255));
  gfx->setTextColor(COLOR_WHITE);
  gfx->setTextSize(2);
  gfx->setCursor(35, 38);
  gfx->println("ESP32-S3 JC4827W543");

  gfx->setCursor(35, 95);
  gfx->println("Display: NV3041A / QSPI");

  gfx->setCursor(35, 125);
  gfx->println("Modulo: XH-S3E N4R8");

  gfx->setCursor(35, 155);
  gfx->println("Resolucion: 480x272");

  if (line2) {
    gfx->setCursor(35, 205);
    gfx->println(line2);
  }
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

  Serial.print("microSD OK, tipo: ");
  if (cardType == CARD_MMC) Serial.println("MMC");
  else if (cardType == CARD_SD) Serial.println("SDSC");
  else if (cardType == CARD_SDHC) Serial.println("SDHC");
  else Serial.println("UNKNOWN");

  uint64_t cardSizeMB = SD.cardSize() / (1024ULL * 1024ULL);
  Serial.print("Capacidad: ");
  Serial.print((unsigned long)cardSizeMB);
  Serial.println(" MB");

  return true;
}

bool drawBmp24(const char *path) {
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

  if (width != TFT_WIDTH || height != TFT_HEIGHT) {
    Serial.print(path);
    Serial.println(": debe ser exactamente 480x272");
    f.close();
    return false;
  }

  uint32_t rowSize = ((width * 3) + 3) & ~3;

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

    gfx->draw16bitRGBBitmap(0, row, line565, width, 1);

    if ((row & 15) == 0) {
      yield();
    }
  }

  f.close();
  return true;
}

bool playFrameSequence(const char *folder, uint16_t frameDelayMs) {
  char path[48];
  bool foundAny = false;

  for (uint16_t i = 1; ; i++) {
    snprintf(path, sizeof(path), "%s/%04u.bmp", folder, i);

    if (!SD.exists(path)) {
      return foundAny;
    }

    foundAny = true;

    uint32_t t0 = millis();
    bool ok = drawBmp24(path);
    if (!ok) {
      Serial.print("Error dibujando ");
      Serial.println(path);
      delay(800);
      return foundAny;
    }

    uint32_t elapsed = millis() - t0;
    if (elapsed < frameDelayMs) {
      delay(frameDelayMs - elapsed);
    }
  }
}

void demoAnimation() {
  static uint32_t frame = 0;

  gfx->fillScreen(COLOR_BLACK);

  const int bars = 12;
  const int bw = TFT_WIDTH / bars;

  for (int i = 0; i < bars; i++) {
    uint8_t phase = (frame * 4 + i * 18) & 0xFF;
    gfx->fillRect(i * bw, 0, bw, TFT_HEIGHT, wheel565(phase));
  }

  gfx->fillRoundRect(20, 88, 440, 96, 16, COLOR_BLACK);
  gfx->drawRoundRect(20, 88, 440, 96, 16, COLOR_WHITE);

  gfx->setTextColor(COLOR_WHITE);
  gfx->setTextSize(2);
  gfx->setCursor(38, 112);
  gfx->println("Pantalla inicializada");

  gfx->setCursor(38, 142);
  if (sdOK) {
    gfx->println("microSD OK, pero no hay /frames/0001.bmp");
  } else {
    gfx->println("Sin microSD: mostrando demo");
  }

  int x = (frame * 6) % (TFT_WIDTH + 80) - 40;
  int y = 205 + ((frame / 2) % 28);
  gfx->fillRoundRect(x, y, 80, 32, 8, COLOR_WHITE);

  frame++;
  delay(33);
}

void setup() {
  Serial.begin(115200);
  delay(300);

  if (!initDisplay()) {
    while (true) {
      delay(1000);
    }
  }

  showBootScreen("Iniciando...");
  delay(800);

  sdOK = initSDCard();

  if (sdOK) {
    showBootScreen("microSD detectada");
  } else {
    showBootScreen("Sin microSD - modo demo");
  }

  delay(1200);
}

void loop() {
  if (sdOK) {
    bool played = playFrameSequence("/frames", 100);
    if (!played) {
      demoAnimation();
    }
  } else {
    demoAnimation();
  }
}