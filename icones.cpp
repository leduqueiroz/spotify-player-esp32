#include "icones.h"

#include <math.h>

// Os ícones de interface são desenhados numa grade de 24 unidades (traço 2),
// escalada para o tamanho pedido.
struct Grade {
  float x, y, k;
  float X(float u) const { return x + u * k; }
  float Y(float v) const { return y + v * k; }
  Seg S(float ax, float ay, float bx, float by) const { return {X(ax), Y(ay), X(bx), Y(by)}; }
  float traco() const { return 2.f * k; }
};

static Grade grade(float x, float y, float lado) { return {x, y, lado / 24.f}; }

void icone_casa(Canvas& c, float x, float y, float lado, uint16_t cor, uint8_t a) {
  Grade g = grade(x, y, lado);
  Seg s[] = {g.S(3, 10, 12, 3),  g.S(12, 3, 21, 10),  g.S(5, 9, 5, 21),   g.S(19, 9, 19, 21),
             g.S(5, 21, 19, 21), g.S(10, 21, 10, 15), g.S(10, 15, 14, 15), g.S(14, 15, 14, 21)};
  forma_tracos(c, s, 8, g.traco(), cor, a);
}

void icone_aleatorio(Canvas& c, float x, float y, float lado, uint16_t cor, uint8_t a) {
  Grade g = grade(x, y, lado);
  Seg s[] = {g.S(16, 3, 21, 3),  g.S(21, 3, 21, 8),  g.S(4, 20, 21, 3),  g.S(21, 16, 21, 21),
             g.S(21, 21, 16, 21), g.S(15, 15, 21, 21), g.S(4, 4, 9, 9)};
  forma_tracos(c, s, 7, g.traco(), cor, a);
}

void icone_lista(Canvas& c, float x, float y, float lado, uint16_t cor, uint8_t a) {
  Grade g = grade(x, y, lado);
  Seg s[] = {g.S(8, 6, 21, 6), g.S(8, 12, 21, 12), g.S(8, 18, 21, 18),
             g.S(3, 6, 3.01f, 6), g.S(3, 12, 3.01f, 12), g.S(3, 18, 3.01f, 18)};
  forma_tracos(c, s, 6, g.traco(), cor, a);
}

void icone_seta_esq(Canvas& c, float x, float y, float lado, uint16_t cor, uint8_t a) {
  Grade g = grade(x, y, lado);
  Seg s[] = {g.S(15, 18, 9, 12), g.S(9, 12, 15, 6)};
  forma_tracos(c, s, 2, g.traco(), cor, a);
}

void icone_seta_dir(Canvas& c, float x, float y, float lado, uint16_t cor, uint8_t a) {
  Grade g = grade(x, y, lado);
  Seg s[] = {g.S(9, 18, 15, 12), g.S(15, 12, 9, 6)};
  forma_tracos(c, s, 2, g.traco(), cor, a);
}

void icone_play(Canvas& c, float x, float y, float lado, uint16_t cor, uint8_t a) {
  Grade g = grade(x, y, lado);
  float p[] = {g.X(6.5f), g.Y(4), g.X(20), g.Y(12), g.X(6.5f), g.Y(20)};
  forma_poligono(c, p, 3, cor, a);
}

void icone_pause(Canvas& c, float x, float y, float lado, uint16_t cor, uint8_t a) {
  Grade g = grade(x, y, lado);
  forma_ret_arred(c, g.X(6), g.Y(4), 4 * g.k, 16 * g.k, 1.2f * g.k, cor, a);
  forma_ret_arred(c, g.X(14), g.Y(4), 4 * g.k, 16 * g.k, 1.2f * g.k, cor, a);
}

void icone_voltar(Canvas& c, float x, float y, float lado, uint16_t cor, uint8_t a) {
  Grade g = grade(x, y, lado);
  float p[] = {g.X(19), g.Y(4.5f), g.X(19), g.Y(19.5f), g.X(8.5f), g.Y(12)};
  forma_poligono(c, p, 3, cor, a);
  forma_linha(c, g.X(5.5f), g.Y(5), g.X(5.5f), g.Y(19), g.traco(), cor, a);
}

void icone_pular(Canvas& c, float x, float y, float lado, uint16_t cor, uint8_t a) {
  Grade g = grade(x, y, lado);
  float p[] = {g.X(5), g.Y(4.5f), g.X(15.5f), g.Y(12), g.X(5), g.Y(19.5f)};
  forma_poligono(c, p, 3, cor, a);
  forma_linha(c, g.X(18.5f), g.Y(5), g.X(18.5f), g.Y(19), g.traco(), cor, a);
}

void botao_play_pause(Canvas& c, float cx, float cy, float d, bool tocando, uint16_t corCirculo, uint16_t corIcone,
                      uint8_t a) {
  forma_disco(c, cx, cy, d * 0.5f, corCirculo, a);
  if (a != 255) corIcone = mistura565(corIcone, corCirculo, a);  // ícone sobre o círculo esmaecido
  float lado = d * 0.46f;
  if (tocando) {
    icone_pause(c, cx - lado / 2, cy - lado / 2, lado, corIcone, a);
  } else {
    icone_play(c, cx - lado / 2 + d * 0.03f, cy - lado / 2, lado, corIcone, a);  // desvio óptico
  }
}

// ---------------------------------------------------------------------------
// Clima

static const float PI2 = 6.2831853f;

// Nuvem com centro (ox, oy) e escala s: três círculos sobre uma base arredondada.
static inline float sd_nuvem(float px, float py, float ox, float oy, float s) {
  float u = (px - ox) / s, v = (py - oy) / s;
  float d = sd_disco(u, v, -7, 2, 7);
  d = fminf(d, sd_disco(u, v, 1, -3, 9));
  d = fminf(d, sd_disco(u, v, 9, 3, 6));
  d = fminf(d, sd_ret_arred(u, v, 1, 5.5f, 13.5f, 3.5f, 3.5f));
  return d * s;
}

void icone_clima(Canvas& c, Clima tipo, float cx, float cy, uint16_t cor, uint32_t ms) {
  const float bx0 = cx - 26, by0 = cy - 26, bx1 = cx + 26, by1 = cy + 26;
  const float t = ms / 1000.f;

  switch (tipo) {
    case Clima::Calor: {  // sol: círculo r=8 e 8 raios, uma volta a cada 16 s
      float rot = fmodf(t / 16.f, 1.f) * PI2;
      Seg raios[8];
      for (int i = 0; i < 8; i++) {
        float ang = rot + i * PI2 / 8;
        float ca = cosf(ang), sa = sinf(ang);
        raios[i] = {cx + ca * 13.f, cy + sa * 13.f, cx + ca * 18.f, cy + sa * 18.f};
      }
      sdf_pintar(c, bx0, by0, bx1, by1, cor, 255, [&](float px, float py) {
        float d = fabsf(sd_disco(px, py, cx, cy, 8)) - 1.f;
        for (int i = 0; i < 8; i++) d = fminf(d, sd_segmento(px, py, raios[i].ax, raios[i].ay, raios[i].bx, raios[i].by) - 1.f);
        return d;
      });
      break;
    }
    case Clima::Frio: {  // floco: 3 linhas cruzadas com pontas em V, girando devagar
      float rot = fmodf(t / 24.f, 1.f) * PI2;
      Seg s[15];
      int n = 0;
      for (int i = 0; i < 3; i++) {
        float ang = rot + i * PI2 / 6;
        float ux = cosf(ang), uy = sinf(ang);
        s[n++] = {cx - ux * 17, cy - uy * 17, cx + ux * 17, cy + uy * 17};
        for (int sinal = -1; sinal <= 1; sinal += 2) {
          float ax = ux * sinal, ay = uy * sinal;  // braço
          float vx = -ay, vy = ax;  // perpendicular
          float px0 = cx + ax * 10, py0 = cy + ay * 10;
          s[n++] = {px0, py0, cx + ax * 14 + vx * 4, cy + ay * 14 + vy * 4};
          s[n++] = {px0, py0, cx + ax * 14 - vx * 4, cy + ay * 14 - vy * 4};
        }
      }
      forma_tracos(c, s, n, 2.f, cor);
      break;
    }
    case Clima::Noite: {  // lua crescente e 2 estrelinhas piscando
      float lx = cx - 3, ly = cy + 2;
      sdf_pintar(c, bx0, by0, bx1, by1, cor, 255, [&](float px, float py) {
        float d = fmaxf(sd_disco(px, py, lx, ly, 13), -sd_disco(px, py, lx + 7, ly - 6, 11));
        return fabsf(d) - 1.f;
      });
      const float est[2][3] = {{cx + 13, cy - 14, 3.5f}, {cx + 17, cy + 4, 2.5f}};
      for (int i = 0; i < 2; i++) {
        float brilho = 0.3f + 0.7f * (0.5f + 0.5f * sinf(t * PI2 / 1.6f + i * 2.1f));
        Seg s[] = {{est[i][0] - est[i][2], est[i][1], est[i][0] + est[i][2], est[i][1]},
                   {est[i][0], est[i][1] - est[i][2], est[i][0], est[i][1] + est[i][2]}};
        forma_tracos(c, s, 2, 1.6f, cor, (uint8_t)(255 * brilho));
      }
      break;
    }
    case Clima::Nublado: {  // nuvem da frente e uma menor atrás, balançando ±2 px
      float dx = 2.f * sinf(t * PI2 / 4.f);
      float fx = cx - 3 + dx, fy = cy + 5;
      float tx = cx + 9 - dx, ty = cy - 8;
      sdf_pintar(c, bx0, by0, bx1, by1, cor, 255, [&](float px, float py) {
        float dF = sd_nuvem(px, py, fx, fy, 1.f);
        float dT = sd_nuvem(px, py, tx, ty, 0.62f);
        float frente = fabsf(dF) - 1.f;
        float tras = fmaxf(fabsf(dT) - 1.f, 2.5f - dF);  // escondida atrás da nuvem da frente
        return fminf(frente, tras);
      });
      break;
    }
    case Clima::Chuva: {  // nuvem e 3 gotas caindo em sequência
      float ny = cy - 7;
      sdf_pintar(c, bx0, by0, bx1, by1, cor, 255,
                 [&](float px, float py) { return fabsf(sd_nuvem(px, py, cx, ny, 0.9f)) - 1.f; });
      for (int i = 0; i < 3; i++) {
        float fase = fmodf(t / 1.2f + i / 3.f, 1.f);
        float gx = cx - 8 + i * 8, gy = cy + 6 + fase * 12;
        uint8_t a = (uint8_t)(255 * sinf(fase * 3.14159f));
        forma_linha(c, gx, gy, gx - 1.5f, gy + 5, 2.f, cor, a);
      }
      break;
    }
    case Clima::Garoa: {  // nuvem e 4 pinguinhos curtos caindo devagar
      float ny = cy - 7;
      sdf_pintar(c, bx0, by0, bx1, by1, cor, 255,
                 [&](float px, float py) { return fabsf(sd_nuvem(px, py, cx, ny, 0.9f)) - 1.f; });
      for (int i = 0; i < 4; i++) {
        float fase = fmodf(t / 2.f + i * 0.37f, 1.f);
        float gx = cx - 9 + i * 6, gy = cy + 6 + fase * 12;
        uint8_t a = (uint8_t)(200 * sinf(fase * 3.14159f));
        forma_linha(c, gx, gy, gx - 0.5f, gy + 2, 1.6f, cor, a);
      }
      break;
    }
    case Clima::Parcial: {  // sol girando atrás de uma nuvem que balança
      float rot = fmodf(t / 16.f, 1.f) * PI2;
      float sx = cx + 7, sy = cy - 7;
      Seg raios[8];
      for (int i = 0; i < 8; i++) {
        float ang = rot + i * PI2 / 8;
        float ca = cosf(ang), sa = sinf(ang);
        raios[i] = {sx + ca * 11.f, sy + sa * 11.f, sx + ca * 15.f, sy + sa * 15.f};
      }
      float dx = 1.5f * sinf(t * PI2 / 4.f);
      float fx = cx - 4 + dx, fy = cy + 6;
      sdf_pintar(c, bx0, by0, bx1, by1, cor, 255, [&](float px, float py) {
        float dF = sd_nuvem(px, py, fx, fy, 0.9f);
        float dS = fabsf(sd_disco(px, py, sx, sy, 7)) - 1.f;
        for (int i = 0; i < 8; i++) dS = fminf(dS, sd_segmento(px, py, raios[i].ax, raios[i].ay, raios[i].bx, raios[i].by) - 1.f);
        return fminf(fabsf(dF) - 1.f, fmaxf(dS, 2.5f - dF));  // sol escondido atrás da nuvem
      });
      break;
    }
    case Clima::VemChuva: {  // nuvem balançando e uma gota só, caindo devagar a cada 2,5 s
      float dx = 1.5f * sinf(t * PI2 / 4.f);
      float ny = cy - 7;
      sdf_pintar(c, bx0, by0, bx1, by1, cor, 255,
                 [&](float px, float py) { return fabsf(sd_nuvem(px, py, cx + dx, ny, 0.9f)) - 1.f; });
      float fase = fmodf(t / 2.5f, 1.f);
      if (fase < 0.6f) {
        float f = fase / 0.6f;
        float gx = cx + 2, gy = cy + 6 + f * 12;
        uint8_t a = (uint8_t)(255 * sinf(f * 3.14159f));
        forma_linha(c, gx, gy, gx - 1.5f, gy + 5, 2.f, cor, a);
      }
      break;
    }
    case Clima::Tempestade: {  // nuvem e raio piscando a cada ~3 s
      float ny = cy - 7;
      sdf_pintar(c, bx0, by0, bx1, by1, cor, 255,
                 [&](float px, float py) { return fabsf(sd_nuvem(px, py, cx, ny, 0.9f)) - 1.f; });
      uint32_t f = ms % 3000;
      uint8_t a = (f < 110 || (f > 190 && f < 300)) ? 255 : 70;
      Seg s[] = {{cx + 3, cy + 4, cx - 4, cy + 13}, {cx - 4, cy + 13, cx + 3, cy + 13}, {cx + 3, cy + 13, cx - 3, cy + 22}};
      forma_tracos(c, s, 3, 2.f, cor, a);
      break;
    }
    case Clima::Neblina: {  // 4 linhas horizontais deslizando ±3 px
      const float ini[4] = {-17, -13, -17, -11}, fim[4] = {13, 17, 15, 17};
      Seg s[4];
      for (int i = 0; i < 4; i++) {
        float d = 3.f * sinf(t * PI2 / 3.5f + i * 1.3f);
        float y = cy - 12 + i * 8;
        s[i] = {cx + ini[i] + d, y, cx + fim[i] + d, y};
      }
      forma_tracos(c, s, 4, 2.f, cor);
      break;
    }
  }
}
