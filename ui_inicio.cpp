// Tela 2: Início. Abas Playlists/Álbuns, grade 2 x 4 de capas, até 3 páginas.
#include <math.h>

#include "capas.h"
#include "estado.h"
#include "fontes.h"
#include "icones.h"
#include "ui.h"

static const int COL_X[4] = {14, 90, 166, 242};
static const int LIN_Y[2] = {50, 142};
static const int TOQ_X[4] = {6, 84, 160, 236}, TOQ_W[4] = {78, 76, 76, 78};
static const int TOQ_Y[2] = {44, 136}, TOQ_H[2] = {92, 98};

static int s_aba = 0;  // 0 = playlists, 1 = álbuns
static int s_pagina = 0;

static struct {
  bool carregada;
  int total;
  int n;  // itens nesta página
  char uri[8][64];
  char nome[8][64];
  char capa[8][200];
  char contexto[64];
  bool tocando;
  uint32_t versaoBib, versaoPlayer;
} s;

static uint32_t s_geracao[8];
static uint32_t s_ultimaAnim = 0, s_ultimaVerif = 0;

static int paginas() { return s.total ? (s.total + 7) / 8 : 1; }

static void retratar() {
  char capas[8][200];
  {
    Trava t;
    const Biblioteca& b = g_estado.bib;
    s.carregada = b.carregada;
    const ItemBib* v = s_aba == 0 ? b.playlists : b.albuns;
    s.total = s_aba == 0 ? b.nPlaylists : b.nAlbuns;
    if (s_pagina >= paginas()) s_pagina = paginas() - 1;
    s.n = 0;
    for (int i = 0; i < 8; i++) {
      int k = s_pagina * 8 + i;
      if (k >= s.total) break;
      strlcpy(s.uri[i], v[k].uri, 64);
      strlcpy(s.nome[i], v[k].nome, 64);
      strlcpy(capas[i], v[k].capa, 200);
      strlcpy(s.capa[i], v[k].capa, 200);
      s.n++;
    }
    strlcpy(s.contexto, g_estado.player.contexto, sizeof(s.contexto));
    s.tocando = g_estado.player.tocando;
    s.versaoBib = b.versao;
    s.versaoPlayer = g_estado.player.versao;
  }
  for (int i = 0; i < 8; i++) {
    capas_pedir(CAPA_GRADE0 + i, i < s.n ? capas[i] : "");
    s_geracao[i] = capas_geracao(CAPA_GRADE0 + i);
  }
}

static int celula_tocando() {
  for (int i = 0; i < s.n; i++)
    if (s.contexto[0] && strcmp(s.uri[i], s.contexto) == 0) return i;
  return -1;
}

// Selo preto no canto inferior direito da capa, com 3 barrinhas animadas.
static void selo(Canvas& c, int x, int y) {
  float sx = x + 64 - 4 - 20, sy = y + 64 - 4 - 16;
  forma_ret_arred(c, sx, sy, 20, 16, 4, COR_PRETO);
  float t = millis() / 1000.f;
  for (int i = 0; i < 3; i++) {
    float h = s.tocando ? 3.f + 5.f * (0.5f + 0.5f * sinf(t * 6.2831853f * 1.7f + i * 2.1f)) : (i == 1 ? 6.f : 4.f);
    forma_ret_arred(c, sx + 5 + i * 4, sy + 12 - h, 2, h, 1, COR_BRANCO);
  }
}

static void desenhar(Canvas& c) {
  ret_preencher(c, c.x0, c.y0, c.w, c.h, COR_BRANCO);
  const uint16_t t = COR_TINTA;

  icone_casa(c, 14, 10, 22, t);
  if (s_aba == 0) {
    int x = texto(c, F_M13, 54, 13, "Playlists", t);
    linha_h(c, 54, 32, x - 54, 1, t, 255);
    texto(c, F_R13, 136, 13, "\xC3\x81lbuns", t, OP(40));
  } else {
    texto(c, F_R13, 54, 13, "Playlists", t, OP(40));
    int x = texto(c, F_M13, 136, 13, "\xC3\x81lbuns", t);
    linha_h(c, 136, 32, x - 136, 1, t, 255);
  }
  icone_seta_esq(c, 226, 10, 22, t, s_pagina > 0 ? 255 : OP(25));
  char pag[8];
  snprintf(pag, sizeof(pag), "%d/%d", s_pagina + 1, paginas());
  texto(c, F_R12, 253, 13, pag, t, OP(50));
  icone_seta_dir(c, 288, 10, 22, t, s_pagina < paginas() - 1 ? 255 : OP(25));

  if (!s.carregada) {
    texto_centro(c, F_R12, 160, 120, "Carregando\xE2\x80\xA6", t, OP(50));
    return;
  }
  if (s.total == 0) {
    texto_centro(c, F_R12, 160, 120, "Nada por aqui ainda", t, OP(50));
    return;
  }
  int tocando = celula_tocando();
  for (int i = 0; i < s.n; i++) {
    int x = COL_X[i % 4], y = LIN_Y[i / 4];
    if (!capas_desenhar(c, CAPA_GRADE0 + i, x, y, 8)) forma_ret_arred(c, x, y, 64, 64, 8, t, OP(8));
    if (i == tocando) selo(c, x, y);
    char nome[72];
    texto_cortar(F_M11, s.nome[i], 64, nome, sizeof(nome));
    texto(c, F_M11, x, y + 64 + 4, nome, t);
  }
}

enum { A_CASA, A_PLAYLISTS, A_ALBUNS, A_ESQ, A_DIR, A_CELULA0 };

static void entrar() {
  g_estado.pollRapido = false;
  bool recarregar;
  {
    Trava t;
    recarregar = !g_estado.bib.carregada || millis() - g_estado.bib.carregadaEm > BIBLIOTECA_VALIDADE_MS;
  }
  if (recarregar) {
    Comando c = {};
    c.tipo = Cmd::Biblioteca;
    comando_enviar(c);
  }
  retratar();
}

static void tick(uint32_t agora) {
  if (agora - s_ultimaVerif >= 100) {
    s_ultimaVerif = agora;
    uint32_t vb, vp;
    {
      Trava t;
      vb = g_estado.bib.versao;
      vp = g_estado.player.versao;
    }
    if (vb != s.versaoBib) {  // a lista chegou ou mudou
      retratar();
      render_tela(desenhar);
      return;
    }
    if (vp != s.versaoPlayer) {
      char ctx[64];
      bool toc;
      {
        Trava t;
        strlcpy(ctx, g_estado.player.contexto, sizeof(ctx));
        toc = g_estado.player.tocando;
      }
      s.versaoPlayer = vp;
      if (strcmp(ctx, s.contexto) != 0 || toc != s.tocando) {
        strlcpy(s.contexto, ctx, sizeof(s.contexto));
        s.tocando = toc;
        render_regiao(0, 44, TELA_W, TELA_H - 44, desenhar);
      }
    }
    for (int i = 0; i < s.n; i++) {  // capas que ficaram prontas
      uint32_t g = capas_geracao(CAPA_GRADE0 + i);
      if (g != s_geracao[i]) {
        s_geracao[i] = g;
        render_regiao(COL_X[i % 4], LIN_Y[i / 4], 64, 64, desenhar);
      }
    }
  }
  int i = celula_tocando();
  if (i >= 0 && s.tocando && agora - s_ultimaAnim >= 110) {
    s_ultimaAnim = agora;
    int x = COL_X[i % 4], y = LIN_Y[i / 4];
    render_regiao(x + 40, y + 44, 20, 16, desenhar);
  }
}

static bool toque(int x, int y, Rect& area, int& acao) {
  static const struct {
    Rect r;
    int a;
  } CAB[] = {{{0, 0, 48, 44}, A_CASA}, {{48, 0, 80, 44}, A_PLAYLISTS}, {{128, 0, 66, 44}, A_ALBUNS},
             {{216, 0, 44, 44}, A_ESQ}, {{276, 0, 44, 44}, A_DIR}};
  for (auto& z : CAB) {
    if (!z.r.contem(x, y)) continue;
    if (z.a == A_ESQ && s_pagina == 0) return false;
    if (z.a == A_DIR && s_pagina >= paginas() - 1) return false;
    area = z.r;
    acao = z.a;
    return true;
  }
  for (int i = 0; i < s.n; i++) {
    Rect r = {(int16_t)TOQ_X[i % 4], (int16_t)TOQ_Y[i / 4], (int16_t)TOQ_W[i % 4], (int16_t)TOQ_H[i / 4]};
    if (r.contem(x, y)) {
      area = r;
      acao = A_CELULA0 + i;
      return true;
    }
  }
  return false;
}

static void executar(int acao) {
  switch (acao) {
    case A_CASA: ui_ir(Tela::Clima); return;
    case A_PLAYLISTS:
    case A_ALBUNS: {
      int aba = acao == A_PLAYLISTS ? 0 : 1;
      if (aba == s_aba) return;
      s_aba = aba;
      s_pagina = 0;
      break;
    }
    case A_ESQ: s_pagina--; break;
    case A_DIR: s_pagina++; break;
    default: {
      int i = acao - A_CELULA0;
      if (i < s.n) {
        // O que já está tocando abre o Player normal; o resto abre pronto para tocar.
        if (i != celula_tocando()) player_selecionar(s.uri[i], s.nome[i], s.capa[i]);
        ui_ir(Tela::Player);
      }
      return;
    }
  }
  retratar();
  render_tela(desenhar);
}

const TelaFuncs TELA_INICIO = {entrar, tick, desenhar, toque, executar};
