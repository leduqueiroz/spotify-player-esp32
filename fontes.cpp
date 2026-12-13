#include "fontes.h"

#include "src/fontes/poppins_m11.h"
#include "src/fontes/poppins_m13.h"
#include "src/fontes/poppins_m15.h"
#include "src/fontes/poppins_m20.h"
#include "src/fontes/poppins_m22.h"
#include "src/fontes/poppins_m30.h"
#include "src/fontes/poppins_m40.h"
#include "src/fontes/poppins_r11.h"
#include "src/fontes/poppins_r12.h"
#include "src/fontes/poppins_r13.h"

// Linha de base = topo da caixa + tamanho * 0.92 (ajuste visual de todas as telas).
#define SUBIDA(px) ((int8_t)((px) * 92 / 100))

Fonte F_R11 = {POPPINS_R11, 0, 11, SUBIDA(11), nullptr};
Fonte F_R12 = {POPPINS_R12, 0, 12, SUBIDA(12), nullptr};
Fonte F_R13 = {POPPINS_R13, 0, 13, SUBIDA(13), nullptr};
Fonte F_M11 = {POPPINS_M11, 0, 11, SUBIDA(11), nullptr};
Fonte F_M13 = {POPPINS_M13, 0, 13, SUBIDA(13), nullptr};
Fonte F_M15 = {POPPINS_M15, 0, 15, SUBIDA(15), nullptr};
Fonte F_M20 = {POPPINS_M20, 0, 20, SUBIDA(20), nullptr};
Fonte F_M22 = {POPPINS_M22, 0, 22, SUBIDA(22), nullptr};
Fonte F_M30 = {POPPINS_M30, 0, 30, SUBIDA(30), nullptr};
Fonte F_M40 = {POPPINS_M40, 0, 40, SUBIDA(40), nullptr};

static inline int32_t ler32(const uint8_t* p) {
  return (int32_t)(((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3]);
}

static const int CAB = 24, REG = 28;

static void preparar(Fonte& f) {
  f.n = (uint16_t)ler32(f.dados);
  f.offs = (uint32_t*)malloc(sizeof(uint32_t) * f.n);
  uint32_t off = CAB + REG * f.n;
  for (int i = 0; i < f.n; i++) {
    const uint8_t* r = f.dados + CAB + REG * i;
    f.offs[i] = off;
    off += (uint32_t)ler32(r + 4) * (uint32_t)ler32(r + 8);
  }
}

void fontes_iniciar() {
  Fonte* todas[] = {&F_R11, &F_R12, &F_R13, &F_M11, &F_M13, &F_M15, &F_M20, &F_M22, &F_M30, &F_M40};
  for (Fonte* f : todas) preparar(*f);
}

struct Glifo {
  int w, h, adv, dY, dX;
  const uint8_t* bmp;
};

static bool achar(const Fonte& f, uint32_t cp, Glifo& g) {
  int lo = 0, hi = f.n - 1;
  while (lo <= hi) {
    int mid = (lo + hi) >> 1;
    const uint8_t* r = f.dados + CAB + REG * mid;
    uint32_t c = (uint32_t)ler32(r);
    if (c == cp) {
      g.h = ler32(r + 4);
      g.w = ler32(r + 8);
      g.adv = ler32(r + 12);
      g.dY = ler32(r + 16);
      g.dX = ler32(r + 20);
      g.bmp = f.dados + f.offs[mid];
      return true;
    }
    if (c < cp) lo = mid + 1;
    else hi = mid - 1;
  }
  return false;
}

static bool glifo(const Fonte& f, uint32_t cp, Glifo& g) {
  if (cp == 0xA0) cp = ' ';
  if (achar(f, cp, g)) return true;
  return achar(f, '?', g);
}

uint32_t utf8_proximo(const char*& p) {
  uint8_t c = (uint8_t)*p;
  if (!c) return 0;
  p++;
  if (c < 0x80) return c;
  int extra = (c >= 0xF0) ? 3 : (c >= 0xE0) ? 2 : (c >= 0xC0) ? 1 : 0;
  uint32_t cp = c & (0x3F >> extra);
  for (int i = 0; i < extra; i++) {
    uint8_t d = (uint8_t)*p;
    if ((d & 0xC0) != 0x80) return '?';
    cp = (cp << 6) | (d & 0x3F);
    p++;
  }
  return cp;
}

int texto_largura(const Fonte& f, const char* s) {
  int w = 0;
  Glifo g;
  while (uint32_t cp = utf8_proximo(s)) {
    if (glifo(f, cp, g)) w += g.adv;
  }
  return w;
}

int texto(Canvas& c, const Fonte& f, int x, int y, const char* s, uint16_t cor, uint8_t opac) {
  int base = y + f.subida;
  // Fora da faixa na vertical: só avança o cursor.
  if (base - f.tamanho * 13 / 10 >= c.y1() || base + f.tamanho / 2 < c.y0) return x + texto_largura(f, s);
  Glifo g;
  while (uint32_t cp = utf8_proximo(s)) {
    if (!glifo(f, cp, g)) continue;
    int gx = x + g.dX, gy = base - g.dY;
    int ya = max(gy, c.y0), yb = min(gy + g.h, c.y1());
    int xa = max(gx, c.x0), xb = min(gx + g.w, c.x1());
    for (int yy = ya; yy < yb; yy++) {
      const uint8_t* src = g.bmp + (yy - gy) * g.w + (xa - gx);
      uint16_t* p = c.px(xa, yy);
      for (int xx = xa; xx < xb; xx++, p++, src++) {
        uint8_t a = *src;
        if (!a) continue;
        if (opac != 255) a = (uint8_t)((a * opac + 127) / 255);
        *p = (a == 255) ? cor : mistura565(cor, *p, a);
      }
    }
    x += g.adv;
  }
  return x;
}

int texto_direita(Canvas& c, const Fonte& f, int xDir, int y, const char* s, uint16_t cor, uint8_t opac) {
  return texto(c, f, xDir - texto_largura(f, s), y, s, cor, opac);
}

int texto_centro(Canvas& c, const Fonte& f, int xc, int y, const char* s, uint16_t cor, uint8_t opac) {
  return texto(c, f, xc - texto_largura(f, s) / 2, y, s, cor, opac);
}

void texto_cortar(const Fonte& f, const char* s, int larguraMax, char* out, size_t tam) {
  if (tam == 0) return;
  if (texto_largura(f, s) <= larguraMax) {
    strlcpy(out, s, tam);
    return;
  }
  static const char* RET = "\xE2\x80\xA6";  // …
  int wRet = texto_largura(f, RET);
  int w = 0;
  const char* p = s;
  const char* corte = s;
  Glifo g;
  while (true) {
    const char* antes = p;
    uint32_t cp = utf8_proximo(p);
    if (!cp) break;
    int adv = glifo(f, cp, g) ? g.adv : 0;
    if (w + adv + wRet > larguraMax) {
      corte = antes;
      break;
    }
    w += adv;
    corte = p;
  }
  size_t n = corte - s;
  while (n > 0 && (s[n - 1] == ' ' || s[n - 1] == ',' || s[n - 1] == '.')) n--;  // sem espaço antes do "…"
  if (n + 4 > tam) n = tam - 4;
  memcpy(out, s, n);
  memcpy(out + n, RET, 4);  // inclui o \0
}
