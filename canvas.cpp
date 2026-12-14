#include "canvas.h"

TFT_eSPI tft;

static uint16_t s_faixa[TELA_W * FAIXA_H];
static bool s_realceAtivo = false;
static Rect s_realce;

void tela_iniciar() {
  tft.init();
  tft.setRotation(1);
  tft.invertDisplay(true);  // este painel da CYD vem com as cores invertidas
  tft.setSwapBytes(true);  // a faixa guarda RGB565 nativo; a troca de bytes é feita no envio
  tft.fillScreen(TFT_BLACK);
}

void realce_definir(const Rect& r) {
  s_realce = r;
  s_realceAtivo = true;
}

void realce_limpar() { s_realceAtivo = false; }

void render_regiao(int x, int y, int w, int h, FuncDesenho f) {
  if (x < 0) { w += x; x = 0; }
  if (y < 0) { h += y; y = 0; }
  if (x + w > TELA_W) w = TELA_W - x;
  if (y + h > TELA_H) h = TELA_H - y;
  if (w <= 0 || h <= 0) return;
  int alturaFaixa = (TELA_W * FAIXA_H) / w;  // regiões estreitas usam faixas mais altas
  if (alturaFaixa > h) alturaFaixa = h;
  for (int yy = y; yy < y + h; yy += alturaFaixa) {
    Canvas c;
    c.buf = s_faixa;
    c.x0 = x;
    c.y0 = yy;
    c.w = w;
    c.h = (yy + alturaFaixa > y + h) ? (y + h - yy) : alturaFaixa;
    f(c);
    if (s_realceAtivo) escurecer(c, s_realce.x, s_realce.y, s_realce.w, s_realce.h, TOQUE_ESCURECE_ALFA);
    tft.pushImage(c.x0, c.y0, c.w, c.h, c.buf);
  }
}

void render_tela(FuncDesenho f) { render_regiao(0, 0, TELA_W, TELA_H, f); }

void ret_preencher(Canvas& c, int x, int y, int w, int h, uint16_t cor, uint8_t a) {
  int xa = max(x, c.x0), ya = max(y, c.y0);
  int xb = min(x + w, c.x1()), yb = min(y + h, c.y1());
  if (xa >= xb || ya >= yb || a == 0) return;
  for (int yy = ya; yy < yb; yy++) {
    uint16_t* p = c.px(xa, yy);
    if (a == 255) {
      for (int xx = xa; xx < xb; xx++) *p++ = cor;
    } else {
      for (int xx = xa; xx < xb; xx++, p++) *p = mistura565(cor, *p, a);
    }
  }
}

void escurecer(Canvas& c, int x, int y, int w, int h, uint8_t a) { ret_preencher(c, x, y, w, h, COR_PRETO, a); }

void forma_disco(Canvas& c, float cx, float cy, float r, uint16_t cor, uint8_t a) {
  sdf_pintar(c, cx - r, cy - r, cx + r, cy + r, cor, a, [=](float px, float py) { return sd_disco(px, py, cx, cy, r); });
}

void forma_anel(Canvas& c, float cx, float cy, float r, float esp, uint16_t cor, uint8_t a) {
  float m = r + esp;
  float he = esp * 0.5f;
  sdf_pintar(c, cx - m, cy - m, cx + m, cy + m, cor, a,
             [=](float px, float py) { return fabsf(sd_disco(px, py, cx, cy, r)) - he; });
}

void forma_linha(Canvas& c, float ax, float ay, float bx, float by, float esp, uint16_t cor, uint8_t a) {
  Seg s = {ax, ay, bx, by};
  forma_tracos(c, &s, 1, esp, cor, a);
}

void forma_tracos(Canvas& c, const Seg* s, int n, float esp, uint16_t cor, uint8_t a) {
  if (n <= 0) return;
  float he = esp * 0.5f;
  float bx0 = 1e9f, by0 = 1e9f, bx1 = -1e9f, by1 = -1e9f;
  for (int i = 0; i < n; i++) {
    bx0 = fminf(bx0, fminf(s[i].ax, s[i].bx));
    bx1 = fmaxf(bx1, fmaxf(s[i].ax, s[i].bx));
    by0 = fminf(by0, fminf(s[i].ay, s[i].by));
    by1 = fmaxf(by1, fmaxf(s[i].ay, s[i].by));
  }
  sdf_pintar(c, bx0 - he, by0 - he, bx1 + he, by1 + he, cor, a, [=](float px, float py) {
    float d = 1e9f;
    for (int i = 0; i < n; i++) d = fminf(d, sd_segmento(px, py, s[i].ax, s[i].ay, s[i].bx, s[i].by));
    return d - he;
  });
}

void forma_ret_arred(Canvas& c, float x, float y, float w, float h, float r, uint16_t cor, uint8_t a) {
  float cx = x + w * 0.5f, cy = y + h * 0.5f, hw = w * 0.5f, hh = h * 0.5f;
  if (r > hw) r = hw;
  if (r > hh) r = hh;
  sdf_pintar(c, x, y, x + w, y + h, cor, a,
             [=](float px, float py) { return sd_ret_arred(px, py, cx, cy, hw, hh, r); });
}

void forma_poligono(Canvas& c, const float* pts, int n, uint16_t cor, uint8_t a) {
  if (n < 3 || n > 8) return;
  float nx[8], ny[8], nd[8];
  float bx0 = 1e9f, by0 = 1e9f, bx1 = -1e9f, by1 = -1e9f, mx = 0, my = 0;
  for (int i = 0; i < n; i++) {
    bx0 = fminf(bx0, pts[2 * i]);
    bx1 = fmaxf(bx1, pts[2 * i]);
    by0 = fminf(by0, pts[2 * i + 1]);
    by1 = fmaxf(by1, pts[2 * i + 1]);
    mx += pts[2 * i];
    my += pts[2 * i + 1];
  }
  mx /= n;
  my /= n;
  for (int i = 0; i < n; i++) {
    float ax = pts[2 * i], ay = pts[2 * i + 1];
    float bx = pts[2 * ((i + 1) % n)], by = pts[2 * ((i + 1) % n) + 1];
    float ex = bx - ax, ey = by - ay, l = sqrtf(ex * ex + ey * ey);
    float qx = ey / l, qy = -ex / l;
    if (qx * (mx - ax) + qy * (my - ay) > 0) { qx = -qx; qy = -qy; }  // normal para fora
    nx[i] = qx;
    ny[i] = qy;
    nd[i] = qx * ax + qy * ay;
  }
  sdf_pintar(c, bx0, by0, bx1, by1, cor, a, [&](float px, float py) {
    float d = -1e9f;
    for (int i = 0; i < n; i++) d = fmaxf(d, nx[i] * px + ny[i] * py - nd[i]);
    return d;
  });
}

void imagem_arred_linha(Canvas& c, const uint16_t* linha, int x, int y, int lado, float raio, int yy, uint8_t a) {
  if (yy < c.y0 || yy >= c.y1() || yy < y || yy >= y + lado) return;
  int xa = max(x, c.x0), xb = min(x + lado, c.x1());
  if (xa >= xb) return;
  float r = raio, fy = yy + 0.5f;
  const uint16_t* src = linha + (xa - x);
  uint16_t* p = c.px(xa, yy);
  bool linhaCanto = (yy < y + r) || (yy >= y + lado - r);
  for (int xx = xa; xx < xb; xx++, p++, src++) {
    uint8_t al = a;
    if (linhaCanto && ((xx < x + r) || (xx >= x + lado - r))) {
      float fx = xx + 0.5f;
      float ccx = fx < x + r ? x + r : x + lado - r;
      float ccy = fy < y + r ? y + r : y + lado - r;
      float cov = 0.5f - sd_disco(fx, fy, ccx, ccy, r);
      if (cov <= 0.f) continue;
      if (cov < 1.f) al = (uint8_t)(cov * a);
    }
    *p = (al == 255) ? *src : mistura565(*src, *p, al);
  }
}

void imagem_arred(Canvas& c, const uint16_t* img, int x, int y, int lado, float raio, uint8_t a) {
  int ya = max(y, c.y0), yb = min(y + lado, c.y1());
  for (int yy = ya; yy < yb; yy++) imagem_arred_linha(c, img + (yy - y) * lado, x, y, lado, raio, yy, a);
}
