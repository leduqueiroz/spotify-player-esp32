// Teste de tela e touch da ESP32-2432S028 (CYD).
//
// O que conferir:
//  - Quatro barras da esquerda para a direita: VERMELHO, VERDE, AZUL, BRANCO.
//    * Vermelho e azul trocados -> adicione  #define TFT_RGB_ORDER TFT_BGR  no User_Setup.h
//    * Cores em negativo         -> descomente  tft.invertDisplay(true)  no setup()
//    * Tela toda branca ou preta -> troque ILI9341_2_DRIVER por ILI9341_DRIVER,
//                                   e se nao resolver, por ST7789_DRIVER
//  - Cada toque desenha um ponto amarelo. Se o ponto nao cair embaixo do dedo,
//    toque nos quatro cantos, anote os valores brutos (raw) e ajuste
//    TOUCH_X_MIN/MAX e TOUCH_Y_MIN/MAX abaixo.

#include <SPI.h>
#include <TFT_eSPI.h>
#include <XPT2046_Touchscreen.h>

// Pinos do touch (barramento separado, VSPI)
#define XPT2046_IRQ  36
#define XPT2046_MOSI 32
#define XPT2046_MISO 39
#define XPT2046_CLK  25
#define XPT2046_CS   33

// Calibracao inicial (valores brutos -> pixels)
#define TOUCH_X_MIN 200
#define TOUCH_X_MAX 3700
#define TOUCH_Y_MIN 240
#define TOUCH_Y_MAX 3800

static const int SCREEN_W = 320;
static const int SCREEN_H = 240;
static const int LABEL_H = 24;   // faixa dos nomes em cima
static const int INFO_H = 24;    // faixa de informacao do toque embaixo

TFT_eSPI tft;
SPIClass touchSPI(VSPI);
XPT2046_Touchscreen ts(XPT2046_CS, XPT2046_IRQ);

static void drawBars() {
  const uint16_t colors[4] = {TFT_RED, TFT_GREEN, TFT_BLUE, TFT_WHITE};
  const char *names[4] = {"VERMELHO", "VERDE", "AZUL", "BRANCO"};

  tft.fillScreen(TFT_BLACK);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  for (int i = 0; i < 4; i++) {
    int x = i * 80;
    tft.fillRect(x, LABEL_H, 80, SCREEN_H - LABEL_H - INFO_H, colors[i]);
    tft.drawString(names[i], x + 40, LABEL_H / 2, 2);
  }
  tft.setTextDatum(ML_DATUM);
  tft.drawString("Toque na tela", 6, SCREEN_H - INFO_H / 2, 2);
}

static void showTouchInfo(int x, int y, const TS_Point &p) {
  char buf[64];
  snprintf(buf, sizeof(buf), "x=%3d y=%3d  raw x=%4d y=%4d z=%4d", x, y, p.x, p.y, p.z);
  tft.fillRect(0, SCREEN_H - INFO_H, SCREEN_W, INFO_H, TFT_BLACK);
  tft.setTextDatum(ML_DATUM);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.drawString(buf, 6, SCREEN_H - INFO_H / 2, 2);
  Serial.println(buf);
}

void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println();
  Serial.println("cyd_teste: iniciando");

  tft.init();
  tft.setRotation(1);   // deitada, 320x240
  // tft.invertDisplay(true);   // descomente se as cores aparecerem em negativo

  pinMode(TFT_BL, OUTPUT);
  digitalWrite(TFT_BL, TFT_BACKLIGHT_ON);

  touchSPI.begin(XPT2046_CLK, XPT2046_MISO, XPT2046_MOSI, XPT2046_CS);
  ts.begin(touchSPI);
  ts.setRotation(1);

  drawBars();
  Serial.printf("Tela %dx%d. Heap livre: %u, maior bloco: %u\n",
                tft.width(), tft.height(), ESP.getFreeHeap(), ESP.getMaxAllocHeap());
  Serial.println("Ordem esperada: VERMELHO, VERDE, AZUL, BRANCO. Toque na tela.");
}

void loop() {
  static uint32_t lastTouch = 0;
  if (ts.tirqTouched() && ts.touched()) {
    uint32_t now = millis();
    if (now - lastTouch >= 60) {   // debounce simples
      lastTouch = now;
      TS_Point p = ts.getPoint();
      int x = constrain(map(p.x, TOUCH_X_MIN, TOUCH_X_MAX, 0, SCREEN_W - 1), 0, SCREEN_W - 1);
      int y = constrain(map(p.y, TOUCH_Y_MIN, TOUCH_Y_MAX, 0, SCREEN_H - 1), 0, SCREEN_H - 1);
      tft.fillCircle(x, y, 4, TFT_YELLOW);
      showTouchInfo(x, y, p);
    }
  }
}
