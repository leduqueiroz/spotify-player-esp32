#include "toque.h"

#include <SPI.h>
#include <XPT2046_Touchscreen.h>

#include "config.h"

static SPIClass s_spi(VSPI);
static XPT2046_Touchscreen s_ts(TOUCH_CS, TOUCH_IRQ);
static bool s_pressionado = false;
static uint32_t s_desde = 0;

bool toque_ativo(uint32_t& desde) {
  desde = s_desde;
  return s_pressionado;
}

void toque_iniciar() {
  s_spi.begin(TOUCH_CLK, TOUCH_MISO, TOUCH_MOSI, TOUCH_CS);
  s_ts.begin(s_spi);
  s_ts.setRotation(1);
}

// Precisa de 2 leituras seguidas com toque para valer, e de 3 sem toque para soltar.
bool toque_novo(int& x, int& y) {
  static uint32_t ultimaLeitura = 0;
  static uint8_t comToque = 0, semToque = 0;
  static int32_t somaX = 0, somaY = 0;

  uint32_t agora = millis();
  if (agora - ultimaLeitura < 10) return false;
  ultimaLeitura = agora;

  bool tocando = false;
  TS_Point p;
  if (s_ts.touched()) {
    p = s_ts.getPoint();
    tocando = p.z >= TOUCH_Z_MIN;
  }

  if (tocando) {
    semToque = 0;
    if (s_pressionado) return false;
    if (comToque == 0) somaX = somaY = 0;
    somaX += p.x;
    somaY += p.y;
    if (++comToque >= 2) {
      s_pressionado = true;
      s_desde = agora;
      int rx = somaX / comToque, ry = somaY / comToque;
      x = constrain(map(rx, TOUCH_X_MIN, TOUCH_X_MAX, 0, TELA_W - 1), 0, TELA_W - 1);
      y = constrain(map(ry, TOUCH_Y_MIN, TOUCH_Y_MAX, 0, TELA_H - 1), 0, TELA_H - 1);
      return true;
    }
  } else {
    comToque = 0;
    if (s_pressionado && ++semToque >= 3) s_pressionado = false;
  }
  return false;
}
