#include "ajustes.h"

#include <DNSServer.h>
#include <Preferences.h>
#include <WebServer.h>
#include <WiFi.h>

#include "config.h"
#include "estado.h"
#include "secrets.h"
#include "spotify.h"

static WebServer* s_srv = nullptr;
static DNSServer* s_dns = nullptr;
static bool s_apAtivo = false;
static char s_nonce[12] = "";  // "state" do login em andamento
static bool s_reconectar = false;
static String s_redes;  // <option>s da última busca de redes (busca na hora derrubaria o celular da rede da placa)

// Procura as redes uma vez: a busca troca de canal e desconecta quem está na rede própria.
static void redes_buscar() {
  int n = WiFi.scanNetworks();
  String h, vistos = "\n";
  for (int i = 0; i < n; i++) {
    String s = WiFi.SSID(i);
    if (!s.length() || vistos.indexOf("\n" + s + "\n") >= 0) continue;
    vistos += s + "\n";
    String e;
    for (char c : s) {
      if (c == '<') e += "&lt;";
      else if (c == '>') e += "&gt;";
      else if (c == '&') e += "&amp;";
      else if (c == '"') e += "&quot;";
      else e += c;
    }
    h += "<option value=\"" + e + "\">" + e + (WiFi.encryptionType(i) == WIFI_AUTH_OPEN ? " (aberta)" : "") + "</option>";
  }
  WiFi.scanDelete();
  s_redes = h;
  Serial.printf("[ajustes] %d redes encontradas\n", n);
}
static uint32_t s_reconectarEm = 0;

void wifi_credenciais(String& ssid, String& senha) {
  Preferences p;
  p.begin("wifi", true);
  ssid = p.getString("ssid", "");
  senha = p.getString("senha", "");
  p.end();
  if (!ssid.length()) {
    ssid = WIFI_SSID;
    senha = WIFI_PASS;
  }
}

static void aleatorio(char* out, size_t n, const char* alfabeto) {
  size_t k = strlen(alfabeto);
  for (size_t i = 0; i + 1 < n; i++) out[i] = alfabeto[esp_random() % k];
  out[n - 1] = 0;
}

static void publicar(const char* msg = nullptr) {
  Trava t;
  AjustesEstado& a = g_estado.ajustes;
  a.ap = s_apAtivo;
  a.servidor = s_srv != nullptr;
  IPAddress ip = s_apAtivo && WiFi.status() != WL_CONNECTED ? WiFi.softAPIP() : WiFi.localIP();
  strlcpy(a.ip, ip.toString().c_str(), sizeof(a.ip));
  if (msg) strlcpy(a.msg, msg, sizeof(a.msg));
  a.versao++;
}

// ---------------------------------------------------------------------------
// Páginas

static String html_escapar(const String& s) {
  String o;
  o.reserve(s.length() + 8);
  for (char c : s) {
    if (c == '<') o += "&lt;";
    else if (c == '>') o += "&gt;";
    else if (c == '&') o += "&amp;";
    else if (c == '"') o += "&quot;";
    else if (c == '\'') o += "&#39;";
    else o += c;
  }
  return o;
}

static const char CABECALHO[] PROGMEM = R"(<!doctype html><html lang="pt-br"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>Spotify CYD</title><style>
body{font-family:-apple-system,system-ui,sans-serif;background:#151515;color:#fff;margin:0;padding:24px;max-width:440px}
h1{font-size:22px;margin:0 0 4px}h2{font-size:16px;margin:28px 0 8px}p{color:#bbb;line-height:1.4;margin:6px 0}
a.b,button{display:block;width:100%;box-sizing:border-box;text-align:center;background:#1ed760;color:#000;border:0;
border-radius:24px;padding:14px;font-size:16px;font-weight:600;text-decoration:none;margin-top:12px}
select,input{width:100%;box-sizing:border-box;padding:12px;font-size:16px;border-radius:8px;border:1px solid #444;
background:#222;color:#fff;margin-top:8px}.ok{color:#1ed760}.erro{color:#ff6b6b}</style></head><body>)";

static void responder(int codigo, const String& corpo) {
  String h = FPSTR(CABECALHO);
  h += corpo;
  h += "</body></html>";
  s_srv->sendHeader("Cache-Control", "no-store");
  s_srv->send(codigo, "text/html; charset=utf-8", h);
}

// Quem está na rede própria já passou pela senha dela; na rede da casa, exige a chave do QR.
static bool autorizado() {
  if (s_apAtivo && s_srv->client().localIP() == WiFi.softAPIP()) return true;
  String k = s_srv->arg("k");
  Trava t;
  return k.length() && k == g_estado.ajustes.chave;
}

static String chave_param() {
  Trava t;
  return String("k=") + g_estado.ajustes.chave;
}

static void pagina_inicial() {
  if (!autorizado()) return responder(403, "<h1>Link vencido</h1><p>Leia de novo o QR code na tela da placa.</p>");
  String ssidAtual, senhaAtual;
  wifi_credenciais(ssidAtual, senhaAtual);
  bool conectado = WiFi.status() == WL_CONNECTED;
  String conta;
  {
    Trava t;
    conta = g_estado.ajustes.conta;
  }
  String k = chave_param();
  String h = "<h1>Spotify CYD</h1>";

  h += "<h2>Conta do Spotify</h2>";
  if (conta.length()) h += "<p>Conectada: <b>" + html_escapar(conta) + "</b></p>";
  if (conectado) {
    h += "<a class=b href=\"/login?" + k + "\">Entrar com uma conta do Spotify</a>";
    h += "<p>A conta precisa estar liberada no painel do app do Spotify (User Management).</p>";
  } else {
    h += "<p>Conecte o Wi-Fi primeiro; o login do Spotify precisa de internet.</p>";
  }

  h += "<h2>Wi-Fi</h2>";
  h += conectado ? "<p>Conectado em <b>" + html_escapar(WiFi.SSID()) + "</b>.</p>"
                 : (ssidAtual.length() ? "<p>Sem conexão com <b>" + html_escapar(ssidAtual) + "</b>.</p>"
                                       : String("<p>Nenhum Wi-Fi configurado.</p>"));
  // Na rede da casa dá para buscar na hora; na rede própria usa a busca feita ao ligá-la.
  if (conectado || !s_redes.length()) redes_buscar();
  h += "<form method=post action=\"/wifi?" + k + "\">";
  if (s_redes.length()) h += "<select name=ssid>" + s_redes + "</select>";
  else h += "<input name=ssid placeholder=\"Nome da rede\" autocapitalize=off>";  // nenhuma rede encontrada
  h += "<input name=senha id=senha type=password placeholder=\"Senha do Wi-Fi\" autocomplete=off autocapitalize=off>";
  h += "<label style=\"display:block;margin-top:10px;color:#bbb\"><input type=checkbox style=\"width:auto;margin:0 8px 0 0\" "
       "onclick=\"document.getElementById('senha').type=this.checked?'text':'password'\">Mostrar senha</label>";
  h += "<button>Salvar Wi-Fi</button></form>";
  responder(200, h);
}

static void salvar_wifi() {
  if (!autorizado()) return responder(403, "<h1>Link vencido</h1><p>Leia de novo o QR code na tela da placa.</p>");
  String ssid = s_srv->arg("ssid");
  ssid.trim();
  String senha = s_srv->arg("senha");
  if (!ssid.length() || ssid.length() > 32 || senha.length() > 63) {
    return responder(400, "<h1>Confira os dados</h1><p>Escolha uma rede e digite a senha.</p>"
                          "<a class=b href=\"/?" + chave_param() + "\">Voltar</a>");
  }
  Preferences p;
  p.begin("wifi", false);
  p.putString("ssid", ssid);
  p.putString("senha", senha);
  p.end();
  Serial.println("[ajustes] Wi-Fi novo salvo");
  responder(200, "<h1 class=ok>Wi-Fi salvo</h1><p>A placa vai conectar em <b>" + html_escapar(ssid) +
                     "</b>. Pode fechar esta página; o celular volta para a sua rede.</p>"
                     "<p>Se a senha estiver errada, a rede <b>" AP_NOME "</b> aparece de novo em 30 s.</p>");
  publicar("Wi-Fi salvo: conectando…");
  s_reconectar = true;
  s_reconectarEm = millis() + 1500;  // dá tempo de a página chegar ao celular
}

static void iniciar_login() {
  if (!autorizado()) return responder(403, "<h1>Link vencido</h1><p>Leia de novo o QR code na tela da placa.</p>");
  if (WiFi.status() != WL_CONNECTED) return responder(503, "<h1>Sem internet</h1><p>Conecte o Wi-Fi primeiro.</p>");
  aleatorio(s_nonce, sizeof(s_nonce), "abcdefghijkmnpqrstuvwxyz23456789");
  // O "state" leva o IP da placa: a página do GitHub Pages usa para devolver o código até aqui.
  String state = WiFi.localIP().toString() + "~" + s_nonce;
  String url = "https://accounts.spotify.com/authorize?response_type=code&show_dialog=true&client_id=";
  url += SPOTIFY_CLIENT_ID;
  url += "&scope=";
  String esc = SPOTIFY_ESCOPOS;
  esc.replace(" ", "%20");
  url += esc;
  url += "&redirect_uri=";
  String red = SPOTIFY_REDIRECT_PAGINA;
  red.replace(":", "%3A");
  red.replace("/", "%2F");
  url += red;
  url += "&state=" + state;
  s_srv->sendHeader("Location", url);
  s_srv->sendHeader("Cache-Control", "no-store");
  s_srv->send(302, "text/plain", "");
  publicar("Aguardando o login no celular…");
}

static void receber_login() {
  String state = s_srv->arg("state");
  String codigo = s_srv->arg("code");
  String esperado = WiFi.localIP().toString() + "~" + s_nonce;
  if (!s_nonce[0] || state != esperado) {
    return responder(403, "<h1 class=erro>Login não reconhecido</h1>"
                          "<p>Comece de novo pelo QR code da tela da placa.</p>");
  }
  s_nonce[0] = 0;  // uso único
  if (s_srv->hasArg("error") || !codigo.length()) {
    publicar("Login cancelado");
    return responder(200, "<h1>Login cancelado</h1><p>Nada mudou na placa.</p>");
  }
  publicar("Conectando a conta…");
  char nome[64];
  if (spotify_trocar_conta(codigo.c_str(), nome, sizeof(nome))) {
    char msg[80];
    snprintf(msg, sizeof(msg), "Conta conectada: %s", nome);
    publicar(msg);
    responder(200, "<h1 class=ok>Pronto!</h1><p>A placa agora usa a conta <b>" + html_escapar(nome) +
                       "</b>.</p><p>Pode fechar esta página.</p>");
  } else {
    publicar("Login falhou");
    responder(200, "<h1 class=erro>Não deu certo</h1><p>" + html_escapar(nome) +
                       "</p><p>Tente de novo pelo QR code da placa.</p>");
  }
}

static void nao_encontrado() {
  if (s_apAtivo && s_srv->client().localIP() == WiFi.softAPIP()) {  // portal: qualquer endereço leva à página
    s_srv->sendHeader("Location", "http://" + WiFi.softAPIP().toString() + "/");
    s_srv->send(302, "text/plain", "");
    return;
  }
  s_srv->send(404, "text/plain", "");
}

// ---------------------------------------------------------------------------

static void servidor_iniciar() {
  {
    Trava t;
    aleatorio(g_estado.ajustes.chave, sizeof(g_estado.ajustes.chave), "abcdefghijkmnpqrstuvwxyz23456789");
  }
  s_srv = new WebServer(80);
  s_srv->on("/", HTTP_GET, pagina_inicial);
  s_srv->on("/wifi", HTTP_POST, salvar_wifi);
  s_srv->on("/login", HTTP_GET, iniciar_login);
  s_srv->on("/spotify", HTTP_GET, receber_login);
  s_srv->onNotFound(nao_encontrado);
  s_srv->begin();
  Serial.println("[ajustes] página no ar");
  publicar("");
}

static void servidor_parar() {
  if (!s_srv) return;
  s_srv->stop();
  delete s_srv;
  s_srv = nullptr;
  s_nonce[0] = 0;
  Serial.println("[ajustes] página desligada");
  publicar();
}

void ajustes_ap_iniciar() {
  if (s_apAtivo) return;
  {
    Trava t;
    aleatorio(g_estado.ajustes.apSenha, 9, "23456789");
  }
  WiFi.mode(WIFI_AP_STA);
  redes_buscar();  // antes de alguém entrar na rede própria
  WiFi.softAP(AP_NOME, g_estado.ajustes.apSenha);
  s_dns = new DNSServer();
  s_dns->start(53, "*", WiFi.softAPIP());
  s_apAtivo = true;
  Serial.printf("[ajustes] rede própria %s ligada (%s)\n", AP_NOME, WiFi.softAPIP().toString().c_str());
  if (!s_srv) servidor_iniciar();
  publicar();
}

void ajustes_ap_parar() {
  if (!s_apAtivo) return;
  if (s_dns) {
    s_dns->stop();
    delete s_dns;
    s_dns = nullptr;
  }
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  s_apAtivo = false;
  Serial.println("[ajustes] rede própria desligada");
  publicar();
}

bool ajustes_trabalhar() {
  bool pedido = g_estado.ajustes.pedido;
  if (pedido && !s_apAtivo && WiFi.status() != WL_CONNECTED) ajustes_ap_iniciar();
  if (!pedido && s_apAtivo && WiFi.status() == WL_CONNECTED) ajustes_ap_parar();
  bool quer = s_apAtivo || pedido;
  if (quer && !s_srv) servidor_iniciar();
  if (!quer && s_srv) servidor_parar();
  if (s_dns) s_dns->processNextRequest();
  if (s_srv) s_srv->handleClient();

  // Mantém o IP mostrado em dia (ex.: o Wi-Fi conectou com a página aberta).
  static bool conectadoAntes = false;
  bool conectado = WiFi.status() == WL_CONNECTED;
  if (conectado != conectadoAntes) {
    conectadoAntes = conectado;
    publicar(conectado ? "Wi-Fi conectado" : nullptr);
    // Wi-Fi configurado pela rede própria: ela já não serve (o celular volta para a rede da casa).
    if (conectado && s_apAtivo) ajustes_ap_parar();
  }
  if (s_reconectar && (int32_t)(millis() - s_reconectarEm) >= 0) {
    s_reconectar = false;
    return true;
  }
  return false;
}
