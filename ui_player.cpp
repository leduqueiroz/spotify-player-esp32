// Tela 3: Player.
#include "capas.h"
#include "estado.h"
#include "fontes.h"
#include "icones.h"
#include "ui.h"

static struct {
  bool temFaixa, tocando, aleatorio, semAparelho, iniciando, ocupado;
  char id[24];
  char titulo1[112], titulo2[112];
  char artista[64], album[100];
  uint32_t progresso, duracao;
  uint32_t versao;
} s;

static uint32_t s_geracaoCapa = 0, s_ultimoProgresso = 0, s_ultimaVerif = 0;

// Escolhido no Início e ainda não tocado.
static struct {
  bool ativo;
  char uri[64], nome[64], capa[200];
} s_sel;

void player_selecionar(const char* uri, const char* nome, const char* capa) {
  s_sel.ativo = true;
  strlcpy(s_sel.uri, uri, sizeof(s_sel.uri));
  strlcpy(s_sel.nome, nome, sizeof(s_sel.nome));
  strlcpy(s_sel.capa, capa, sizeof(s_sel.capa));
}

void player_cancelar_selecao() { s_sel.ativo = false; }

// Nome + "." em até 2 linhas de 154 px; a segunda termina com "…" se não couber.
static void quebrar_titulo(const char* nome) {
  char cheio[112];
  snprintf(cheio, sizeof(cheio), "%s.", nome);
  s.titulo2[0] = 0;
  if (texto_largura(F_M22, cheio) <= 154) {
    strlcpy(s.titulo1, cheio, sizeof(s.titulo1));
    return;
  }
  char tmp[112];
  int corte = -1;
  for (int i = 1; cheio[i]; i++) {  // último espaço que ainda cabe
    if (cheio[i] != ' ') continue;
    memcpy(tmp, cheio, i);
    tmp[i] = 0;
    if (texto_largura(F_M22, tmp) <= 154) corte = i;
    else break;
  }
  if (corte < 0) {  // palavra única comprida: corta por letra
    texto_cortar(F_M22, cheio, 154, s.titulo1, sizeof(s.titulo1));
    return;
  }
  memcpy(s.titulo1, cheio, corte);
  s.titulo1[corte] = 0;
  const char* resto = cheio + corte;
  while (*resto == ' ') resto++;
  texto_cortar(F_M22, resto, 154, s.titulo2, sizeof(s.titulo2));
}

static void retratar() {
  char capa[200];
  char nome[100];
  bool mudouFaixa;
  {
    Trava t;
    const PlayerEstado& p = g_estado.player;
    uint32_t agora = millis();
    s.temFaixa = p.temFaixa;
    s.tocando = p.tocando;
    s.aleatorio = p.aleatorio;
    s.semAparelho = p.semAparelho;
    s.iniciando = p.iniciando && !p.semAparelho;
    s.ocupado = player_ocupado(p, agora);
    const char* id = s_sel.ativo ? s_sel.uri : (s.iniciando ? p.pedidoUri : p.faixa.id);
    mudouFaixa = strcmp(s.id, id) != 0;
    strlcpy(s.id, id, sizeof(s.id));
    strlcpy(nome, s_sel.ativo ? s_sel.nome : (s.iniciando ? p.pedidoNome : p.faixa.nome), sizeof(nome));
    strlcpy(s.artista, p.faixa.artista, sizeof(s.artista));
    strlcpy(s.album, p.faixa.album, sizeof(s.album));
    s.progresso = player_progresso(p, agora);
    s.duracao = p.faixa.duracaoMs;
    strlcpy(capa, s_sel.ativo ? s_sel.capa : (s.iniciando ? p.pedidoCapa : p.faixa.capa300), sizeof(capa));
    if (s_sel.ativo) s.tocando = false;  // play pronto, ainda parado
    s.versao = p.versao;
  }
  bool mostra = s.temFaixa || s.iniciando || s_sel.ativo;
  if (mudouFaixa || !s.titulo1[0]) quebrar_titulo(mostra ? nome : "Nada tocando");
  capas_pedir(CAPA_PLAYER, mostra ? capa : "");
  s_geracaoCapa = capas_geracao(CAPA_PLAYER);
}

static void progresso(Canvas& c) {
  const uint16_t t = COR_TINTA;
  linha_h(c, 150, 146, 154, 1, t, OP(15));
  int w = s.duracao ? (int)((uint64_t)154 * min(s.progresso, s.duracao) / s.duracao) : 0;
  ret_preencher(c, 150, 145, w, 3, t);
  char a[8], b[8];
  fmt_tempo(s.progresso, a, sizeof(a));
  fmt_tempo(s.duracao, b, sizeof(b));
  texto(c, F_R11, 150, 152, a, t, OP(60));
  texto_direita(c, F_R11, 304, 152, b, t, OP(60));
}

static void desenhar(Canvas& c) {
  ret_preencher(c, c.x0, c.y0, c.w, c.h, COR_BRANCO);
  const uint16_t t = COR_TINTA;

  icone_casa(c, 14, 10, 22, t);
  icone_aleatorio(c, 240, 10, 22, t, s.ocupado ? OP(15) : (s.aleatorio ? 255 : OP(30)));
  icone_lista(c, 284, 10, 22, t);

  if (!capas_desenhar(c, CAPA_PLAYER, 16, 44, 10)) forma_ret_arred(c, 16, 44, 120, 120, 10, t, OP(8));

  texto(c, F_M22, 150, 46, s.titulo1, t);
  if (s.titulo2[0]) texto(c, F_M22, 150, 72, s.titulo2, t);

  char buf[112];
  if (s_sel.ativo) {
    texto(c, F_R12, 150, 102, "Toque no play", t, OP(60));
    texto(c, F_R12, 150, 119, "para come\xC3\xA7" "ar", t, OP(60));
  } else if (s.semAparelho) {
    texto(c, F_R11, 150, 102, "Abra o Spotify em", t, OP(60));
    texto(c, F_R11, 150, 117, "algum aparelho", t, OP(60));
  } else if (s.iniciando) {
    texto(c, F_R12, 150, 102, "Come\xC3\xA7" "ando a tocar\xE2\x80\xA6", t, OP(60));
  } else if (s.temFaixa) {
    texto_cortar(F_R12, s.artista, 154, buf, sizeof(buf));
    texto(c, F_R12, 150, 102, buf, t, OP(60));
    texto_cortar(F_R11, s.album, 154, buf, sizeof(buf));
    texto(c, F_R11, 150, 120, buf, t, OP(40));
  } else {
    texto(c, F_R12, 150, 102, "Escolha algo no In\xC3\xAD" "cio", t, OP(60));
  }

  if (!s.iniciando && !s_sel.ativo) progresso(c);
  linha_h(c, 16, 174, 289, 1, t, OP(10));

  uint8_t ctl = s.ocupado ? OP(30) : 255;  // travados até o Spotify confirmar
  uint8_t lados = s_sel.ativo ? OP(20) : ctl;  // voltar/pular não valem antes de tocar
  icone_voltar(c, 81 - 15, 206 - 15, 30, t, lados);
  botao_play_pause(c, 160, 206, 56, s.tocando, COR_TINTA, COR_BRANCO, s_sel.ativo ? 255 : ctl);
  icone_pular(c, 239 - 15, 206 - 15, 30, t, lados);
}

enum { A_CASA, A_ALEATORIO, A_LISTA, A_VOLTAR, A_TOCAR, A_PULAR };

static void entrar() {
  g_estado.pollRapido = true;
  s.id[0] = 0;
  s.titulo1[0] = 0;
  retratar();
  s_ultimoProgresso = millis();
}

static void tick(uint32_t agora) {
  if (agora - s_ultimaVerif >= 100) {
    s_ultimaVerif = agora;
    uint32_t v;
    {
      Trava t;
      v = g_estado.player.versao;
    }
    bool expirou = false;
    if (s.ocupado) {
      Trava t;
      expirou = !player_ocupado(g_estado.player, agora);
    }
    if (v != s.versao || expirou) {
      retratar();
      render_tela(desenhar);
      return;
    }
    if (capas_geracao(CAPA_PLAYER) != s_geracaoCapa) {
      s_geracaoCapa = capas_geracao(CAPA_PLAYER);
      render_regiao(16, 44, 120, 120, desenhar);
    }
  }
  if (s.tocando && !s.iniciando && !s_sel.ativo && agora - s_ultimoProgresso >= 250) {  // progresso local a cada 250 ms
    s_ultimoProgresso = agora;
    {
      Trava t;
      s.progresso = player_progresso(g_estado.player, agora);
    }
    render_regiao(150, 140, 156, 28, desenhar);
  }
}

static bool toque(int x, int y, Rect& area, int& acao) {
  static const struct {
    Rect r;
    int a;
  } ZONAS[] = {{{0, 0, 46, 42}, A_CASA},       {{228, 0, 46, 42}, A_ALEATORIO}, {{274, 0, 46, 42}, A_LISTA},
               {{0, 174, 118, 66}, A_VOLTAR}, {{118, 174, 84, 66}, A_TOCAR},   {{202, 174, 118, 66}, A_PULAR}};
  for (auto& z : ZONAS) {
    if (z.r.contem(x, y)) {
      if (s_sel.ativo && (z.a == A_VOLTAR || z.a == A_PULAR)) return false;
      if (s.ocupado && !(s_sel.ativo && z.a == A_TOCAR) && z.a >= A_ALEATORIO && z.a != A_LISTA)
        return false;  // controles travados
      area = z.r;
      acao = z.a;
      return true;
    }
  }
  return false;
}

static void executar(int acao) {
  switch (acao) {
    case A_CASA: ui_ir(Tela::Clima); return;
    case A_LISTA: ui_ir(Tela::Inicio); return;
    case A_ALEATORIO: acao_aleatorio(); break;
    case A_VOLTAR: acao_anterior(); break;
    case A_TOCAR:
      if (s_sel.ativo) {
        s_sel.ativo = false;
        acao_tocar_contexto(s_sel.uri, s_sel.nome, s_sel.capa);
      } else {
        acao_tocar_pausar();
      }
      break;
    case A_PULAR: acao_proxima(); break;
  }
  retratar();
  render_tela(desenhar);
}

const TelaFuncs TELA_PLAYER = {entrar, tick, desenhar, toque, executar};
