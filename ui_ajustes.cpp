// Tela de ajustes: QR code para configurar Wi-Fi e conta do Spotify pelo celular.
#include <WiFi.h>

extern "C" {
#include "qrcode.h"
}

#include "config.h"
#include "estado.h"
#include "fontes.h"
#include "icones.h"
#include "spotify.h"
#include "ui.h"

#define QR_MAX 57  // versão 10
static uint8_t s_qr[QR_MAX][QR_MAX];
static int s_qrLado = 0;
static char s_qrTexto[128] = "";

static struct {
  bool ap, wifi;
  int clientes;
  char ip[16], chave[10], apSenha[12], conta[64], msg[80];
  char ssid[33];
  uint32_t versao;
} s;

static uint32_t s_ultimo = 0;
static uint32_t s_abertaEm = 0;
static uint32_t s_confirmarAte = 0;  // "Apagar tudo" pede um segundo toque em até 4 s
static bool s_semConta = false;
// Fecha sozinha 3 s depois de ficar tudo pronto (Wi-Fi conectado + conta), ou de trocar a conta.
static bool s_okAntes = false;
static char s_contaAntes[64] = "";
static uint32_t s_fecharEm = 0;

static void qr_copiar(esp_qrcode_handle_t q) {
  s_qrLado = min(esp_qrcode_get_size(q), QR_MAX);
  for (int y = 0; y < s_qrLado; y++)
    for (int x = 0; x < s_qrLado; x++) s_qr[y][x] = esp_qrcode_get_module(q, x, y);
}

static void qr_gerar(const char* texto) {
  if (!strcmp(texto, s_qrTexto)) return;
  strlcpy(s_qrTexto, texto, sizeof(s_qrTexto));
  esp_qrcode_config_t cfg = ESP_QRCODE_CONFIG_DEFAULT();
  cfg.display_func = qr_copiar;
  cfg.max_qrcode_version = 10;
  cfg.qrcode_ecc_level = ESP_QRCODE_ECC_MED;
  s_qrLado = 0;
  if (esp_qrcode_generate(&cfg, texto) != ESP_OK) Serial.println("[ajustes] falha ao gerar o QR code");
}

static void retratar() {
  {
    Trava t;
    const AjustesEstado& a = g_estado.ajustes;
    s.ap = a.ap;
    s.wifi = g_estado.rede.wifi;
    strlcpy(s.ip, a.ip, sizeof(s.ip));
    strlcpy(s.chave, a.chave, sizeof(s.chave));
    strlcpy(s.apSenha, a.apSenha, sizeof(s.apSenha));
    strlcpy(s.conta, a.conta, sizeof(s.conta));
    strlcpy(s.msg, a.msg, sizeof(s.msg));
    s.versao = a.versao;
    s_semConta = a.semConta;
  }
  s.clientes = s.ap ? WiFi.softAPgetStationNum() : 0;
  strlcpy(s.ssid, s.wifi ? WiFi.SSID().c_str() : "", sizeof(s.ssid));

  char texto[128];
  if (s.ap && !s.wifi && s.clientes == 0) {  // 1º passo: entrar na rede própria
    snprintf(texto, sizeof(texto), "WIFI:T:WPA;S:%s;P:%s;;", AP_NOME, s.apSenha);
  } else if (s.chave[0] && strcmp(s.ip, "0.0.0.0")) {  // 2º passo: abrir a página
    snprintf(texto, sizeof(texto), "http://%s/?k=%s", s.ip, s.chave);
  } else {
    texto[0] = 0;
  }
  if (texto[0]) qr_gerar(texto);
  else {
    s_qrTexto[0] = 0;
    s_qrLado = 0;
  }
}

static void desenhar_apagando(Canvas& c) {
  ret_preencher(c, c.x0, c.y0, c.w, c.h, COR_TINTA);
  texto_centro(c, F_M15, 160, 110, "Apagando tudo\xE2\x80\xA6", COR_BRANCO);
}

static void ret_preencher_tela_apagando() { render_tela(desenhar_apagando); }

static void linhas(Canvas& c, int y, const char* const* ls, int n, uint16_t t) {
  for (int i = 0; i < n; i++) {
    if (!ls[i]) continue;
    char buf[64];
    texto_cortar(F_R11, ls[i], 136, buf, sizeof(buf));
    texto(c, F_R11, 174, y + i * 16, buf, t, OP(70));
  }
}

static void desenhar(Canvas& c) {
  ret_preencher(c, c.x0, c.y0, c.w, c.h, COR_BRANCO);
  const uint16_t t = COR_TINTA;
  icone_casa(c, 14, 10, 22, t);
  texto(c, F_M15, 50, 12, s.ap && !s.wifi ? "Configurar Wi-Fi" : "Ajustes", t);

  // QR code: módulos inteiros (nítido), com margem branca.
  const int caixa = 156, bx = 10, by = 48;
  if (s_qrLado) {
    int m = caixa / (s_qrLado + 2);
    int lado = m * s_qrLado;
    int x0 = bx + (caixa - lado) / 2, y0 = by + (caixa - lado) / 2;
    for (int y = 0; y < s_qrLado; y++)
      for (int x = 0; x < s_qrLado; x++)
        if (s_qr[y][x]) ret_preencher(c, x0 + x * m, y0 + y * m, m, m, COR_PRETO);
  } else {
    texto_centro(c, F_R12, bx + caixa / 2, by + caixa / 2 - 8, "Aguarde\xE2\x80\xA6", t, OP(50));
  }

  char l1[64], l2[64], l3[64];
  if (s.ap && !s.wifi && s.clientes == 0) {
    snprintf(l1, sizeof(l1), "Rede: %s", AP_NOME);
    snprintf(l2, sizeof(l2), "Senha: %s", s.apSenha);
    const char* ls[] = {"Aponte a c\xC3\xA2mera do", "celular para entrar", "na rede da placa.", "", l1, l2};
    texto(c, F_M13, 174, 52, "1. Wi-Fi da placa", t);
    linhas(c, 74, ls, 6, t);
  } else if (s.ap && !s.wifi) {
    snprintf(l1, sizeof(l1), "ou abra %s", s.ip);
    const char* ls[] = {"Leia este QR para", "abrir a p\xC3\xA1gina e", "escolher o Wi-Fi", "da casa.", "", l1};
    texto(c, F_M13, 174, 52, "2. Escolha o Wi-Fi", t);
    linhas(c, 74, ls, 6, t);
  } else if (s.wifi) {
    snprintf(l1, sizeof(l1), "Wi-Fi: %s", s.ssid);
    snprintf(l2, sizeof(l2), "Conta: %s", s.conta);
    if (s_semConta) {
      const char* ls[] = {"Leia com o celular", "na mesma rede e", "entre com uma conta", "do Spotify.", "", l1};
      texto(c, F_M13, 174, 52, "Conectar o Spotify", t);
      linhas(c, 74, ls, 6, t);
    } else {
      const char* ls[] = {"Leia com o celular", "na mesma rede para", "trocar a conta do", "Spotify ou o Wi-Fi.", "", l1,
                          s.conta[0] ? l2 : nullptr};
      texto(c, F_M13, 174, 52, "Pelo celular", t);
      linhas(c, 74, ls, 7, t);
    }
  } else {
    const char* ls[] = {"Conectando ao Wi-Fi\xE2\x80\xA6"};
    linhas(c, 74, ls, 1, t);
  }
  if (s.msg[0]) {
    texto_cortar(F_M11, s.msg, 168, l3, sizeof(l3));
    texto(c, F_M11, 12, 216, l3, t);
  }

  // Apagar tudo (pede confirmação)
  bool confirmar = (int32_t)(s_confirmarAte - millis()) > 0;
  if (confirmar) {
    forma_ret_arred(c, 188, 204, 120, 30, 15, rgb565(0xD93025));
    texto_centro(c, F_M13, 248, 210, "Confirmar?", COR_BRANCO);
  } else {
    forma_ret_arred(c, 188, 204, 120, 30, 15, t, OP(30));
    forma_ret_arred(c, 189, 205, 118, 28, 14, COR_BRANCO);
    texto_centro(c, F_M13, 248, 210, "Apagar tudo", t);
  }
}

static void entrar() {
  {
    Trava t;
    g_estado.ajustes.pedido = true;
    g_estado.ajustes.msg[0] = 0;
  }
  s_abertaEm = millis();
  retratar();
  s_ultimo = millis();
  s_okAntes = s.wifi && !s_semConta;
  strlcpy(s_contaAntes, s.conta, sizeof(s_contaAntes));
  s_fecharEm = 0;
}

static void tick(uint32_t agora) {
  if (agora - s_ultimo < 300) return;
  s_ultimo = agora;
  uint32_t v;
  bool wifi;
  {
    Trava t;
    v = g_estado.ajustes.versao;
    wifi = g_estado.rede.wifi;
  }
  int clientes = s.ap ? WiFi.softAPgetStationNum() : 0;
  static bool confirmavaAntes = false;
  bool confirmando = (int32_t)(s_confirmarAte - agora) > 0;
  bool mudouConfirmar = confirmando != confirmavaAntes;
  confirmavaAntes = confirmando;
  if (v != s.versao || wifi != s.wifi || clientes != s.clientes || mudouConfirmar) {
    retratar();
    bool ok = s.wifi && !s_semConta;
    bool contaNova = ok && s.conta[0] && strcmp(s.conta, s_contaAntes) != 0;
    if ((ok && !s_okAntes) || contaNova) s_fecharEm = agora + 3000;
    s_okAntes = ok;
    strlcpy(s_contaAntes, s.conta, sizeof(s_contaAntes));
    render_tela(desenhar);
  }
  if (s_fecharEm && (int32_t)(agora - s_fecharEm) >= 0) {
    s_fecharEm = 0;
    Trava t;
    g_estado.ajustes.pedido = false;
  }
  // Fecha sozinha depois de 5 min (a não ser que a placa esteja sem Wi-Fi).
  if (s.wifi && !s.ap && !s_semConta && agora - s_abertaEm > AJUSTES_FECHAR_MS) {
    Trava t;
    g_estado.ajustes.pedido = false;
  }
  if (!g_estado.ajustes.pedido) ui_ir(Tela::Clima);
}

enum { A_FECHAR, A_APAGAR };

static bool toque(int x, int y, Rect& area, int& acao) {
  s_abertaEm = millis();
  s_fecharEm = 0;  // mexeu na tela: não fecha sozinha
  if (x < 48 && y < 44) {
    area = {0, 0, 48, 44};
    acao = A_FECHAR;
    return true;
  }
  if (x >= 182 && y >= 196) {
    area = {182, 196, 138, 44};
    acao = A_APAGAR;
    return true;
  }
  return false;
}

static void executar(int acao) {
  if (acao == A_APAGAR) {
    if ((int32_t)(s_confirmarAte - millis()) > 0) {
      Serial.println("[ajustes] apagar tudo: Wi-Fi e conta esquecidos; reiniciando");
      ret_preencher_tela_apagando();
      spotify_apagar_tudo();
      delay(300);
      ESP.restart();
    }
    s_confirmarAte = millis() + 4000;
    render_tela(desenhar);
    return;
  }
  if (acao == A_FECHAR) {
    {
      Trava t;
      g_estado.ajustes.pedido = false;
    }
    ui_ir(Tela::Clima);
  }
}

const TelaFuncs TELA_AJUSTES = {entrar, tick, desenhar, toque, executar};
