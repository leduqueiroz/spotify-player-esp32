// Tela 1: clima, com fundo em degradê animado. Estado inicial (nada tocando)
// e estado de descanso (há música carregada).
#include <math.h>

#include "capas.h"
#include "clima.h"
#include "estado.h"
#include "fontes.h"
#include "icones.h"
#include "rede.h"
#include "ui.h"

// ---------- Retrato do estado, tirado com a trava e usado sem ela ----------
static struct {
  bool wifi, hora;
  bool pronto;
  bool climaValido;
  Clima tipo;
  bool soSol;
  int chuvaEm;  // minutos para a chuva prevista; -1 = nenhuma
  int chuvaChance;
  int chuvaKm;
  int temperatura;
  bool descanso;
  bool tocando;
  bool ocupado;
  char musica[100];
  char artista[64];
  uint32_t progresso, duracao;
} s;

static const Frase* s_frase = nullptr;
static Clima s_tipoFrase;
static bool s_soSolFrase;
static bool s_horaSolFrase;
static bool s_diaFrase;
static uint16_t s_tinta, s_base;
static uint32_t s_quadro = 0, s_ultimo = 0;

static void retratar() {
  uint32_t agora = millis();
  char capa[200] = "";
  {
    Trava t;
    s.pronto = g_estado.rede.pronto;
    s.wifi = g_estado.rede.wifi;
    s.hora = g_estado.rede.hora;
    const ClimaEstado& c = g_estado.clima;
    s.climaValido = c.valido;
    // Reclassifica com a hora atual: dia e noite seguem o relógio (6h-19h), não o pôr do sol.
    bool soSol = false;
    s.chuvaEm = clima_chuva_em_min(c, agora);
    s.chuvaChance = c.chuvaChance;
    s.chuvaKm = c.chuvaKm;
    s.tipo = c.valido ? clima_classificar(c.codigo, c.temperatura, clima_eh_dia(c.dia), s.chuvaEm >= 0, soSol)
                      : Clima::Nublado;
    s.soSol = soSol;
    s.temperatura = (int)lroundf(c.temperatura);
    const PlayerEstado& p = g_estado.player;
    s.descanso = player_tem_musica(p, agora);
    s.tocando = p.tocando;
    s.ocupado = player_ocupado(p, agora);
    strlcpy(s.musica, p.faixa.nome, sizeof(s.musica));
    strlcpy(s.artista, p.faixa.artista, sizeof(s.artista));
    s.progresso = player_progresso(p, agora);
    s.duracao = p.faixa.duracaoMs;
    if (s.descanso) strlcpy(capa, p.faixa.capa300, sizeof(capa));
  }
  g_estado.pollRapido = s.descanso;
  if (s.descanso) capas_pedir(CAPA_DESCANSO, capa);
  // Sorteia de novo se o clima mudou com a tela aberta ou se entrou/saiu o horário das frases de sol
  // (também cobre o boot: a frase sorteada antes do relógio não fala de sol e é trocada quando ele chega).
  bool horaSol = clima_hora_de_sol(), diaFrase = clima_eh_dia(true);
  if (!s_frase || s_tipoFrase != s.tipo || s_soSolFrase != s.soSol || s_horaSolFrase != horaSol ||
      s_diaFrase != diaFrase) {
    s_frase = &clima_sortear_frase(s.tipo, s.soSol);
    s_tipoFrase = s.tipo;
    s_soSolFrase = s.soSol;
    s_horaSolFrase = horaSol;
    s_diaFrase = diaFrase;
  }
  const Paleta& pal = clima_paleta(s.tipo);
  s_tinta = pal.textoBranco ? COR_BRANCO : COR_TINTA;
  s_base = rgb565(pal.base);
}

// ---------- Fundo: cor base + 3 manchas radiais que se deslocam, com grão ----------
#define GRADE 16
#define GX (TELA_W / GRADE + 1)  // 21
#define GY (TELA_H / GRADE + 1)  // 16
static int32_t s_g[GY][GX][3];  // cor em cada nó da grade, 8.8 bits

static void fundo_preparar(uint32_t ms) {
  const Paleta& pal = clima_paleta(s.tipo);
  float fase = (ms % 9000) / 9000.f * 6.2831853f;  // ciclo de ~9 s
  const float bx[3] = {0.25f * TELA_W, 0.80f * TELA_W, 0.65f * TELA_W};
  const float by[3] = {0.30f * TELA_H, 0.25f * TELA_H, 0.80f * TELA_H};
  float cx[3], cy[3], cr[3], cg[3], cb[3];
  for (int i = 0; i < 3; i++) {
    cx[i] = bx[i] + 22.f * sinf(fase + i * 2.1f);
    cy[i] = by[i] + 14.f * cosf(fase * (i == 1 ? -1 : 1) + i * 2.1f);
    cr[i] = (pal.mancha[i] >> 16) & 0xFF;
    cg[i] = (pal.mancha[i] >> 8) & 0xFF;
    cb[i] = pal.mancha[i] & 0xFF;
  }
  const float R = 0.45f * TELA_W;
  const float invR2 = 1.f / (R * R);
  float r0 = (pal.base >> 16) & 0xFF, g0 = (pal.base >> 8) & 0xFF, b0 = pal.base & 0xFF;
  for (int j = 0; j < GY; j++) {
    for (int i = 0; i < GX; i++) {
      float x = i * GRADE, y = j * GRADE, r = r0, g = g0, b = b0;
      for (int k = 0; k < 3; k++) {
        float dx = x - cx[k], dy = y - cy[k];
        float d2 = (dx * dx + dy * dy) * invR2;
        if (d2 >= 1.f) continue;
        float w = (1.f - d2) * (1.f - d2);  // desfoca até transparente
        r += (cr[k] - r) * w;
        g += (cg[k] - g) * w;
        b += (cb[k] - b) * w;
      }
      s_g[j][i][0] = (int32_t)(r * 256);
      s_g[j][i][1] = (int32_t)(g * 256);
      s_g[j][i][2] = (int32_t)(b * 256);
    }
  }
}

static inline uint32_t mistura_hash(uint32_t x, uint32_t y) {
  uint32_t h = x * 0x9E3779B1u ^ y * 0x85EBCA77u;
  h ^= h >> 15;
  h *= 0x2C1B3C6Du;
  h ^= h >> 12;
  return h;
}

static void fundo(Canvas& c) {
  for (int y = c.y0; y < c.y1(); y++) {
    int j = y / GRADE, fy = y % GRADE;
    uint16_t* p = c.px(c.x0, y);
    for (int x = c.x0; x < c.x1(); x++, p++) {
      int i = x / GRADE, fx = x % GRADE;
      int v[3];
      for (int k = 0; k < 3; k++) {
        int32_t a = s_g[j][i][k] * (GRADE - fx) + s_g[j][i + 1][k] * fx;
        int32_t b = s_g[j + 1][i][k] * (GRADE - fx) + s_g[j + 1][i + 1][k] * fx;
        v[k] = (a * (GRADE - fy) + b * fy) >> 16;  // /16 /16 /256
      }
      uint32_t h = mistura_hash(x, y);  // grão fixo de ±6 por canal
      int r = v[0] + (int)((h & 0xFF) % 13) - 6;
      int g = v[1] + (int)(((h >> 8) & 0xFF) % 13) - 6;
      int b = v[2] + (int)(((h >> 16) & 0xFF) % 13) - 6;
      r = r < 0 ? 0 : (r > 255 ? 255 : r);
      g = g < 0 ? 0 : (g > 255 ? 255 : g);
      b = b < 0 ? 0 : (b > 255 ? 255 : b);
      *p = (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
    }
  }
}

// ---------- Desenho ----------
static void hhmm(char* out, size_t n) {
  int h, m;
  if (relogio(h, m)) snprintf(out, n, "%02d:%02d", h, m);
  else strlcpy(out, "--:--", n);
}

// Antes do primeiro clima: tela neutra, sem frase (a frase depende do clima de verdade).
// Legenda da frase. Com chuva prevista, a estimativa entra no lugar do texto fixo.
static const char* legenda() {
  static char buf[64];
  if (s.tipo != Clima::VemChuva || s.chuvaEm < 0) return s_frase->legenda;
  if (s.chuvaKm >= 0) {  // pelo radar
    if (s.chuvaKm <= 2) snprintf(buf, sizeof(buf), "Tem chuva aqui do lado.");
    else snprintf(buf, sizeof(buf), "Tem chuva a uns %d km daqui.", s.chuvaKm);
    return buf;
  }
  int min = (s.chuvaEm + 2) / 5 * 5;  // de 5 em 5 min
  if (min < 5) snprintf(buf, sizeof(buf), "Chuva a qualquer momento, %d%% de chance.", s.chuvaChance);
  else snprintf(buf, sizeof(buf), "Chuva em uns %d min, %d%% de chance.", min, s.chuvaChance);
  return buf;
}

static void desenhar_conectando(Canvas& c) {
  ret_preencher(c, c.x0, c.y0, c.w, c.h, COR_TINTA);
  texto_centro(c, F_M15, 160, 100, "Conectando\xE2\x80\xA6", COR_BRANCO);
  const char* etapa = !s.wifi ? "Wi-Fi" : (!s.hora ? "Acertando o rel\xC3\xB3gio" : "Buscando o clima");
  texto_centro(c, F_R11, 160, 126, etapa, COR_BRANCO, OP(50));
}

static void desenhar(Canvas& c) {
  if (!s.climaValido) {
    desenhar_conectando(c);
    return;
  }
  fundo(c);
  const uint16_t t = s_tinta;
  const Paleta& pal = clima_paleta(s.tipo);
  const uint16_t corCirculo = pal.textoBranco ? COR_BRANCO : COR_TINTA;

  icone_clima(c, s.tipo, 280, 34, t, millis());
  char temp[12];
  if (s.climaValido) snprintf(temp, sizeof(temp), "%d\xC2\xB0", s.temperatura);
  else strlcpy(temp, "--\xC2\xB0", sizeof(temp));
  texto_centro(c, F_M20, 280, 60, temp, t);

  char hora[8];
  hhmm(hora, sizeof(hora));

  if (!s.descanso) {
    texto(c, F_M30, 16, 18, s_frase->l1, t);
    texto(c, F_M30, 16, 51, s_frase->l2, t);
    texto(c, F_R11, 16, 94, legenda(), t, OP(65));
    linha_h(c, 16, 160, 289, 1, t, OP(35));
    botao_play_pause(c, 40, 200, 48, false, corCirculo, s_base);
    ret_preencher(c, 74, 184, 1, 31, t, OP(35));
    if (s.pronto) {
      texto(c, F_R11, 82, 184, "Toque pra", t);
      texto(c, F_R11, 82, 199, "come\xC3\xA7" "ar", t);
    } else {
      texto(c, F_R11, 82, 191, "Conectando\xE2\x80\xA6", t, OP(65));
    }
    texto_direita(c, F_M40, 306, 178, hora, t);
    return;
  }

  texto(c, F_M30, 16, 14, s_frase->l1, t);
  texto(c, F_M30, 16, 47, s_frase->l2, t);
  texto(c, F_R11, 16, 88, legenda(), t, OP(65));
  linha_h(c, 16, 116, 289, 1, t, OP(35));

  if (!capas_desenhar(c, CAPA_DESCANSO, 16, 126, 7)) forma_ret_arred(c, 16, 126, 44, 44, 7, t, OP(15));

  char tempo[24], a[8], b[8];
  fmt_tempo(s.progresso, a, sizeof(a));
  fmt_tempo(s.duracao, b, sizeof(b));
  snprintf(tempo, sizeof(tempo), "%s / %s", a, b);
  int wTempo = texto_largura(F_R11, tempo);

  char buf[104];
  texto_cortar(F_M15, s.musica, 150, buf, sizeof(buf));
  texto(c, F_M15, 70, 127, buf, t);
  texto_cortar(F_R11, s.artista, min(150, 304 - wTempo - 8 - 70), buf, sizeof(buf));
  texto(c, F_R11, 70, 149, buf, t, OP(65));
  texto_direita(c, F_R11, 304, 150, tempo, t, OP(65));

  linha_h(c, 16, 182, 288, 1, t, OP(25));
  int w = s.duracao ? (int)((uint64_t)288 * min(s.progresso, s.duracao) / s.duracao) : 0;
  ret_preencher(c, 16, 181, w, 3, t);

  uint8_t ctl = s.ocupado ? OP(30) : 255;  // travados até o Spotify confirmar
  // Controles à esquerda e hora grande à direita, como na tela inicial.
  icone_voltar(c, 30 - 13, 213 - 13, 26, t, ctl);
  botao_play_pause(c, 92, 212, 40, s.tocando, corCirculo, s_base, ctl);
  icone_pular(c, 154 - 13, 213 - 13, 26, t, ctl);
  texto_direita(c, F_M40, 306, 190, hora, t);
}

// ---------- Tela ----------
enum { A_INICIO, A_PLAYER, A_VOLTAR, A_TOCAR, A_PULAR };

static void entrar() {
  s_frase = nullptr;  // sorteia uma frase a cada vez que a tela aparece
  retratar();
  fundo_preparar(millis());
  s_quadro = 0;
  s_ultimo = millis();
}

static void tick(uint32_t agora) {
  if (agora - s_ultimo < 100) return;  // 10 quadros/s para o ícone
  s_ultimo = agora;
  if (++s_quadro % 2 == 0) {  // fundo e resto a 5 quadros/s
    uint32_t t0 = millis();
    retratar();
    fundo_preparar(agora);
    render_tela(desenhar);
    ui_registrar_quadro(millis() - t0);
  } else {
    render_regiao(254, 8, 52, 52, desenhar);
  }
}

static bool toque(int x, int y, Rect& area, int& acao) {
  if (!s.descanso) {
    area = {0, 0, TELA_W, TELA_H};
    acao = A_INICIO;
    return true;
  }
  static const struct {
    Rect r;
    int a;
  } ZONAS[] = {{{0, 0, 320, 118}, A_INICIO},   {{0, 118, 320, 68}, A_PLAYER}, {{0, 186, 61, 54}, A_VOLTAR},
               {{61, 186, 62, 54}, A_TOCAR},  {{123, 186, 62, 54}, A_PULAR}, {{185, 186, 135, 54}, A_PLAYER}};
  for (auto& z : ZONAS) {
    if (z.r.contem(x, y)) {
      if (s.ocupado && z.a >= A_VOLTAR) return false;  // controles travados
      area = z.r;
      acao = z.a;
      return true;
    }
  }
  return false;
}

static void executar(int acao) {
  switch (acao) {
    case A_INICIO: ui_ir(Tela::Inicio); break;
    case A_PLAYER: ui_ir(Tela::Player); break;
    case A_VOLTAR: acao_anterior(); break;
    case A_TOCAR: acao_tocar_pausar(); break;
    case A_PULAR: acao_proxima(); break;
  }
  if (acao >= A_VOLTAR) retratar();
}

const TelaFuncs TELA_CLIMA = {entrar, tick, desenhar, toque, executar};
