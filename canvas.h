// Desenho em faixas: cada região da tela é montada numa faixa de RAM
// (no máximo 320 x FAIXA_H pixels) e enviada à tela. Formas com antialias
// calculado por distância (SDF), misturadas com o que já está na faixa.
#pragma once
#include <Arduino.h>
#include <TFT_eSPI.h>
#include <math.h>
#include "config.h"

extern TFT_eSPI tft;

struct Canvas {
  uint16_t* buf;
  int x0, y0, w, h;  // retângulo da tela coberto pela faixa
  inline int x1() const { return x0 + w; }
  inline int y1() const { return y0 + h; }
  inline uint16_t* px(int x, int y) { return buf + (y - y0) * w + (x - x0); }
};

struct Rect {
  int16_t x, y, w, h;
  bool contem(int px, int py) const { return px >= x && px < x + w && py >= y && py < y + h; }
};

typedef void (*FuncDesenho)(Canvas&);

static inline uint16_t mistura565(uint16_t fg, uint16_t bg, uint8_t a) {
  uint32_t rb = bg & 0xF81F;
  rb += ((fg & 0xF81F) - rb) * (a >> 2) >> 6;
  uint32_t g = bg & 0x07E0;
  g += ((fg & 0x07E0) - g) * a >> 8;
  return (rb & 0xF81F) | (g & 0x07E0);
}

static inline void ponto(Canvas& c, int x, int y, uint16_t cor, uint8_t a) {
  if (a == 0 || x < c.x0 || x >= c.x1() || y < c.y0 || y >= c.y1()) return;
  uint16_t* p = c.px(x, y);
  *p = (a == 255) ? cor : mistura565(cor, *p, a);
}

void tela_iniciar();
void render_regiao(int x, int y, int w, int h, FuncDesenho f);
void render_tela(FuncDesenho f);

// Realce de toque: camada preta sobre a área tocada.
void realce_definir(const Rect& r);
void realce_limpar();

void ret_preencher(Canvas& c, int x, int y, int w, int h, uint16_t cor, uint8_t a = 255);
void escurecer(Canvas& c, int x, int y, int w, int h, uint8_t a);

// ---------- Formas por distância ----------
// dist(px, py) < 0 dentro da forma; a cobertura do pixel vem de 0.5 - dist.
template <typename F>
void sdf_pintar(Canvas& c, float bx0, float by0, float bx1, float by1, uint16_t cor, uint8_t opac, F dist) {
  int ix0 = (int)floorf(bx0) - 1, iy0 = (int)floorf(by0) - 1;
  int ix1 = (int)ceilf(bx1) + 1, iy1 = (int)ceilf(by1) + 1;
  if (ix0 < c.x0) ix0 = c.x0;
  if (iy0 < c.y0) iy0 = c.y0;
  if (ix1 > c.x1()) ix1 = c.x1();
  if (iy1 > c.y1()) iy1 = c.y1();
  if (opac == 0) return;
  for (int y = iy0; y < iy1; y++) {
    float fy = y + 0.5f;
    uint16_t* p = c.px(ix0, y);
    for (int x = ix0; x < ix1; x++, p++) {
      float cov = 0.5f - dist(x + 0.5f, fy);
      if (cov <= 0.f) continue;
      uint8_t a = cov >= 1.f ? opac : (uint8_t)(cov * opac);
      if (a) *p = (a == 255) ? cor : mistura565(cor, *p, a);
    }
  }
}

static inline float sd_segmento(float px, float py, float ax, float ay, float bx, float by) {
  float pax = px - ax, pay = py - ay, bax = bx - ax, bay = by - ay;
  float l = bax * bax + bay * bay;
  float h = l > 0.f ? (pax * bax + pay * bay) / l : 0.f;
  h = h < 0.f ? 0.f : (h > 1.f ? 1.f : h);
  float dx = pax - bax * h, dy = pay - bay * h;
  return sqrtf(dx * dx + dy * dy);
}

static inline float sd_disco(float px, float py, float cx, float cy, float r) {
  float dx = px - cx, dy = py - cy;
  return sqrtf(dx * dx + dy * dy) - r;
}

// Retângulo arredondado com centro (cx, cy) e meias medidas hw, hh.
static inline float sd_ret_arred(float px, float py, float cx, float cy, float hw, float hh, float r) {
  float qx = fabsf(px - cx) - hw + r, qy = fabsf(py - cy) - hh + r;
  float ox = qx > 0.f ? qx : 0.f, oy = qy > 0.f ? qy : 0.f;
  return sqrtf(ox * ox + oy * oy) + fminf(fmaxf(qx, qy), 0.f) - r;
}

struct Seg {
  float ax, ay, bx, by;
};

void forma_disco(Canvas& c, float cx, float cy, float r, uint16_t cor, uint8_t a = 255);
void forma_anel(Canvas& c, float cx, float cy, float r, float esp, uint16_t cor, uint8_t a = 255);
void forma_linha(Canvas& c, float ax, float ay, float bx, float by, float esp, uint16_t cor, uint8_t a = 255);
void forma_tracos(Canvas& c, const Seg* s, int n, float esp, uint16_t cor, uint8_t a = 255);
void forma_ret_arred(Canvas& c, float x, float y, float w, float h, float r, uint16_t cor, uint8_t a = 255);
void forma_poligono(Canvas& c, const float* pts, int n, uint16_t cor, uint8_t a = 255);  // convexo

// Imagem RGB565 quadrada com cantos arredondados (antialias nos cantos).
void imagem_arred(Canvas& c, const uint16_t* img, int x, int y, int lado, float raio, uint8_t a = 255);
// Só a linha yy da imagem (linha = os "lado" pixels dessa linha).
void imagem_arred_linha(Canvas& c, const uint16_t* linha, int x, int y, int lado, float raio, int yy, uint8_t a = 255);

// Linha horizontal de 1 px (ou mais) com opacidade.
static inline void linha_h(Canvas& c, int x, int y, int w, int esp, uint16_t cor, uint8_t a) {
  ret_preencher(c, x, y, w, esp, cor, a);
}
