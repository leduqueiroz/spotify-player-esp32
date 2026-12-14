#include "ui.h"

#include "config.h"
#include "estado.h"
#include "rede.h"
#include "toque.h"

static Tela s_tela = Tela::Clima;
static const TelaFuncs* s_f = &TELA_CLIMA;
static uint32_t s_ultimoToque = 0;

static bool s_pendente = false;
static int s_pendAcao = 0;
static uint32_t s_pendEm = 0;
static Rect s_pendArea;

static int s_brilho = -1;
static uint32_t s_quadros = 0, s_somaMs = 0, s_maxMs = 0;

static const TelaFuncs* funcs(Tela t) {
  switch (t) {
    case Tela::Inicio: return &TELA_INICIO;
    case Tela::Player: return &TELA_PLAYER;
    case Tela::Ajustes: return &TELA_AJUSTES;
    default: return &TELA_CLIMA;
  }
}

static void brilho_atualizar() {
  int h, m;
  bool noite = relogio(h, m) && (h >= NOITE_INICIO_H || h < NOITE_FIM_H);
  int alvo = noite ? BRILHO_NOITE : (s_tela == Tela::Clima ? BRILHO_DESCANSO : BRILHO_NORMAL);
  if (alvo != s_brilho) {
    s_brilho = alvo;
    ledcWrite(BRILHO_CANAL, alvo);
  }
}

void ui_iniciar() {
  ledcSetup(BRILHO_CANAL, BRILHO_FREQ, BRILHO_BITS);
  ledcAttachPin(PIN_BACKLIGHT, BRILHO_CANAL);
  s_ultimoToque = millis();
  ui_ir(Tela::Clima);
}

Tela ui_tela() { return s_tela; }

void ui_ir(Tela t) {
  if (t != Tela::Player) player_cancelar_selecao();
  s_tela = t;
  s_f = funcs(t);
  s_pendente = false;
  realce_limpar();
  s_f->entrar();
  uint32_t t0 = millis();
  render_tela(s_f->desenhar);
  ui_registrar_quadro(millis() - t0);
  brilho_atualizar();
}

void ui_loop() {
  uint32_t agora = millis();

  int x, y;
  if (toque_novo(x, y)) {
    s_ultimoToque = agora;
    Rect area;
    int acao;
    if (!s_pendente && s_f->toque(x, y, area, acao)) {
      realce_definir(area);
      render_regiao(area.x, area.y, area.w, area.h, s_f->desenhar);
      s_pendente = true;
      s_pendAcao = acao;
      s_pendArea = area;
      s_pendEm = agora + TOQUE_ESCURECE_MS;
    }
  }

  // Segurar o dedo 3 s em qualquer tela abre os ajustes (Wi-Fi e conta do Spotify).
  uint32_t desde;
  bool segurando = toque_ativo(desde);
  if (segurando && s_tela != Tela::Ajustes && agora - desde >= AJUSTES_SEGURAR_MS) {
    Serial.println("[ui] toque longo: ajustes");
    ui_ir(Tela::Ajustes);
    return;
  }

  // Sem Wi-Fi e com a rede própria ligada: mostra os ajustes (uma vez por vez que ela liga).
  static bool apVisto = false;
  bool ap = g_estado.ajustes.ap && !g_estado.rede.wifi;
  if (ap && !apVisto && s_tela != Tela::Ajustes) ui_ir(Tela::Ajustes);
  apVisto = ap;
  static bool semContaVisto = false;
  bool semConta = g_estado.ajustes.semConta && g_estado.rede.wifi;
  if (semConta && !semContaVisto && s_tela != Tela::Ajustes) ui_ir(Tela::Ajustes);
  semContaVisto = semConta;

  // A ação acontece depois do realce e com o dedo já fora da tela (toque longo não dispara ação).
  if (s_pendente && !segurando && (int32_t)(agora - s_pendEm) >= 0) {
    s_pendente = false;
    realce_limpar();
    Tela antes = s_tela;
    s_f->executar(s_pendAcao);
    if (s_tela == antes) render_regiao(s_pendArea.x, s_pendArea.y, s_pendArea.w, s_pendArea.h, s_f->desenhar);
  }

  if (s_tela != Tela::Clima && s_tela != Tela::Ajustes && agora - s_ultimoToque > DESCANSO_MS) {
    Serial.println("[ui] 120 s sem toque: tela de clima");
    ui_ir(Tela::Clima);
  }

  if (!s_pendente) s_f->tick(agora);

  static uint32_t ultimoBrilho = 0;
  if (agora - ultimoBrilho > 1000) {
    ultimoBrilho = agora;
    brilho_atualizar();
  }
}

// ---------------------------------------------------------------------------

void acao_tocar_pausar() {
  Comando c = {};
  {
    Trava t;
    PlayerEstado& p = g_estado.player;
    uint32_t agora = millis();
    p.progressoMs = player_progresso(p, agora);
    p.lidoEm = agora;
    p.tocando = !p.tocando;
    if (!p.tocando) p.pausadoDesde = agora;
    p.ocupado = true;
    p.ocupadoEm = agora;
    p.versao++;
    p.versaoUi++;
    c.tipo = p.tocando ? Cmd::Retomar : Cmd::Pausar;
  }
  comando_enviar(c);
}

static void pular(Cmd tipo) {
  Comando c = {};
  c.tipo = tipo;
  {
    Trava t;
    g_estado.player.progressoMs = 0;
    g_estado.player.lidoEm = millis();
    g_estado.player.ocupado = true;
    g_estado.player.ocupadoEm = millis();
    g_estado.player.versao++;
    g_estado.player.versaoUi++;
  }
  comando_enviar(c);
}

void acao_proxima() { pular(Cmd::Proxima); }
void acao_anterior() { pular(Cmd::Anterior); }

void acao_tocar_contexto(const char* uri, const char* nome, const char* capa) {
  Comando c = {};
  c.tipo = Cmd::Tocar;
  strlcpy(c.uri, uri, sizeof(c.uri));
  {
    Trava t;
    PlayerEstado& p = g_estado.player;
    strlcpy(p.contexto, uri, sizeof(p.contexto));
    p.tocando = true;
    p.semAparelho = false;
    p.iniciando = true;
    p.iniciandoEm = millis();
    p.ocupado = true;
    p.ocupadoEm = millis();
    strlcpy(p.pedidoUri, uri, sizeof(p.pedidoUri));
    strlcpy(p.pedidoNome, nome, sizeof(p.pedidoNome));
    strlcpy(p.pedidoCapa, capa, sizeof(p.pedidoCapa));
    p.progressoMs = 0;
    p.lidoEm = millis();
    p.versao++;
    p.versaoUi++;
  }
  comando_enviar(c);
}

void acao_aleatorio() {
  Comando c = {};
  c.tipo = Cmd::Aleatorio;
  {
    Trava t;
    g_estado.player.aleatorio = !g_estado.player.aleatorio;
    g_estado.player.ocupado = true;
    g_estado.player.ocupadoEm = millis();
    g_estado.player.versao++;
    g_estado.player.versaoUi++;
    c.valor = g_estado.player.aleatorio;
  }
  comando_enviar(c);
}

void fmt_tempo(uint32_t ms, char* out, size_t n) {
  uint32_t s = ms / 1000;
  snprintf(out, n, "%u:%02u", (unsigned)(s / 60), (unsigned)(s % 60));
}

void ui_registrar_quadro(uint32_t ms) {
  s_quadros++;
  s_somaMs += ms;
  if (ms > s_maxMs) s_maxMs = ms;
}

void ui_estatisticas(uint32_t& quadros, uint32_t& mediaMs, uint32_t& maxMs) {
  quadros = s_quadros;
  mediaMs = s_quadros ? s_somaMs / s_quadros : 0;
  maxMs = s_maxMs;
  s_quadros = s_somaMs = s_maxMs = 0;
}
