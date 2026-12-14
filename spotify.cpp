#include "spotify.h"

#include <ArduinoJson.h>
#include <Preferences.h>
#include <base64.h>

#include "config.h"
#include "rede.h"
#include "secrets.h"


static char s_refresh[256];
static char s_auth[600];  // "Bearer <access token>"
static uint32_t s_expiraEm = 0;  // millis()
static bool s_temToken = false;
static uint32_t s_bloqueadoAte = 0;
static volatile bool s_bibPedida = false;

// ---------------------------------------------------------------------------
// Token

static uint32_t hash_texto(const char* s) {
  uint32_t h = 2166136261u;
  while (*s) h = (h ^ (uint8_t)*s++) * 16777619u;
  return h;
}

void spotify_iniciar() {
  strlcpy(s_refresh, SPOTIFY_REFRESH_TOKEN, sizeof(s_refresh));
  // Um refresh token novo devolvido pelo Spotify fica no NVS. Ele só vale enquanto o
  // secrets.h não mudar (se você gerar outro token, o do secrets.h volta a valer).
  // Uma conta conectada pelo celular (QR) vale sempre, até outro login pelo celular.
  Preferences p;
  p.begin("spotify", true);
  uint32_t origem = p.getUInt("origem", 0);
  bool doCelular = p.getBool("celular", false);
  // "Apagar tudo" guarda o hash do token do secrets.h para não voltar a usá-lo.
  bool esquecido = p.getUInt("esquecido", 0) == hash_texto(SPOTIFY_REFRESH_TOKEN);
  String salvo = p.getString("refresh", "");
  String conta = p.getString("conta", "");
  p.end();
  if (!doCelular && esquecido) s_refresh[0] = 0;
  if (salvo.length() && (doCelular || origem == hash_texto(SPOTIFY_REFRESH_TOKEN))) {
    strlcpy(s_refresh, salvo.c_str(), sizeof(s_refresh));
    Serial.printf("[spotify] usando refresh token salvo no NVS (%s)\n", doCelular ? "conta do celular" : "secrets.h");
  }
  if (!s_refresh[0]) Serial.println("[spotify] nenhuma conta: conecte uma pelos ajustes");
  Trava t;
  strlcpy(g_estado.ajustes.conta, conta.c_str(), sizeof(g_estado.ajustes.conta));
  g_estado.ajustes.semConta = !s_refresh[0];
}

void spotify_apagar_tudo() {
  Preferences p;
  p.begin("spotify", false);
  p.clear();
  p.putUInt("esquecido", hash_texto(SPOTIFY_REFRESH_TOKEN));  // o token do secrets.h também deixa de valer
  p.end();
  p.begin("wifi", false);
  p.clear();
  p.end();
}

static void salvar_refresh(const char* token, bool doCelular) {
  Preferences p;
  p.begin("spotify", false);
  p.putString("refresh", token);
  if (doCelular) p.putBool("celular", true);
  else p.putUInt("origem", hash_texto(SPOTIFY_REFRESH_TOKEN));
  p.end();
}

static void url_codificar(const char* in, String& out) {
  static const char* HEX_ = "0123456789ABCDEF";
  for (; *in; in++) {
    char c = *in;
    if (isalnum((unsigned char)c) || c == '-' || c == '_' || c == '.' || c == '~') {
      out += c;
    } else {
      out += '%';
      out += HEX_[(c >> 4) & 0xF];
      out += HEX_[c & 0xF];
    }
  }
}

static bool token_renovar() {
  String corpo = "grant_type=refresh_token&refresh_token=";
  url_codificar(s_refresh, corpo);
  String basic = "Basic " + base64::encode(String(SPOTIFY_CLIENT_ID) + ":" + SPOTIFY_CLIENT_SECRET);
  bool ok = false;
  int codigo = https("POST", "https://accounts.spotify.com/api/token", ca_accounts(), basic.c_str(), corpo.c_str(),
                     "application/x-www-form-urlencoded", [&](Stream& s, int) {
                       JsonDocument doc;
                       if (deserializeJson(doc, s)) return;
                       const char* acc = doc["access_token"];
                       if (!acc) return;
                       snprintf(s_auth, sizeof(s_auth), "Bearer %s", acc);
                       uint32_t exp = doc["expires_in"] | 3600;
                       s_expiraEm = millis() + exp * 1000UL;
                       const char* novo = doc["refresh_token"];
                       if (novo && strcmp(novo, s_refresh) != 0) {
                         strlcpy(s_refresh, novo, sizeof(s_refresh));
                         Preferences p;
                         p.begin("spotify", true);
                         bool doCelular = p.getBool("celular", false);
                         p.end();
                         salvar_refresh(novo, doCelular);
                         Serial.println("[spotify] refresh token novo salvo no NVS");
                       }
                       ok = true;
                     });
  s_temToken = ok;
  Serial.printf("[spotify] renovação do token: HTTP %d %s\n", codigo, ok ? "ok" : "FALHOU");
  return ok;
}

bool spotify_trocar_conta(const char* codigo, char* nome, size_t n) {
  String corpo = "grant_type=authorization_code&code=";
  url_codificar(codigo, corpo);
  corpo += "&redirect_uri=";
  url_codificar(SPOTIFY_REDIRECT_PAGINA, corpo);
  String basic = "Basic " + base64::encode(String(SPOTIFY_CLIENT_ID) + ":" + SPOTIFY_CLIENT_SECRET);
  char refresh[sizeof(s_refresh)] = "";
  char erro[64] = "";
  int codigoHttp = https("POST", "https://accounts.spotify.com/api/token", ca_accounts(), basic.c_str(), corpo.c_str(),
                         "application/x-www-form-urlencoded", [&](Stream& s, int) {
                           JsonDocument doc;
                           if (deserializeJson(doc, s)) return;
                           const char* acc = doc["access_token"];
                           const char* ref = doc["refresh_token"];
                           if (!acc || !ref) return;
                           snprintf(s_auth, sizeof(s_auth), "Bearer %s", acc);
                           s_expiraEm = millis() + (uint32_t)(doc["expires_in"] | 3600) * 1000UL;
                           strlcpy(refresh, ref, sizeof(refresh));
                         });
  Serial.printf("[spotify] login pelo celular: HTTP %d\n", codigoHttp);
  if (!refresh[0]) {
    snprintf(erro, sizeof(erro), "O Spotify recusou o login (HTTP %d).", codigoHttp);
    strlcpy(nome, erro, n);
    return false;
  }
  strlcpy(s_refresh, refresh, sizeof(s_refresh));
  s_temToken = true;
  salvar_refresh(refresh, true);

  // Nome da conta, para mostrar na tela.
  char conta[64] = "";
  api_spotify("GET", "/v1/me", s_auth, nullptr, [&](Stream& s, int) {
    JsonDocument filtro;
    filtro["display_name"] = true;
    filtro["id"] = true;
    JsonDocument doc;
    if (deserializeJson(doc, s, DeserializationOption::Filter(filtro))) return;
    const char* d = doc["display_name"] | (const char*)doc["id"];
    if (d) strlcpy(conta, d, sizeof(conta));
  });
  if (!conta[0]) strlcpy(conta, "conta nova", sizeof(conta));
  Preferences p;
  p.begin("spotify", false);
  p.putString("conta", conta);
  p.end();
  strlcpy(nome, conta, n);

  // Começa do zero com a conta nova.
  Trava t;
  g_estado.player.temFaixa = false;
  g_estado.player.tocando = false;
  g_estado.player.iniciando = false;
  g_estado.player.versao++;
  g_estado.bib.carregada = false;
  g_estado.bib.nPlaylists = g_estado.bib.nAlbuns = 0;
  g_estado.bib.versao++;
  strlcpy(g_estado.ajustes.conta, conta, sizeof(g_estado.ajustes.conta));
  g_estado.ajustes.semConta = false;
  return true;
}

static bool s_contaBuscada = false;

// Nome da conta em uso, para a tela de ajustes (uma vez por boot, se ainda não souber).
static void conta_buscar() {
  s_contaBuscada = true;
  {
    Trava t;
    if (g_estado.ajustes.conta[0]) return;
  }
  char conta[64] = "";
  api_spotify("GET", "/v1/me", s_auth, nullptr, [&](Stream& s, int) {
    JsonDocument filtro;
    filtro["display_name"] = true;
    filtro["id"] = true;
    JsonDocument doc;
    if (deserializeJson(doc, s, DeserializationOption::Filter(filtro))) return;
    const char* d = doc["display_name"] | (const char*)doc["id"];
    if (d) strlcpy(conta, d, sizeof(conta));
  });
  if (!conta[0]) return;
  Serial.printf("[spotify] conta: %s\n", conta);
  Preferences p;
  p.begin("spotify", false);
  p.putString("conta", conta);
  p.end();
  Trava t;
  strlcpy(g_estado.ajustes.conta, conta, sizeof(g_estado.ajustes.conta));
  g_estado.ajustes.versao++;
}

bool spotify_token_garantir() {
  if (!s_refresh[0]) return false;  // sem conta
  if (s_temToken && (int32_t)(s_expiraEm - millis()) > (int32_t)(5UL * 60 * 1000)) return true;
  bool ok = token_renovar();
  if (ok && !s_contaBuscada) conta_buscar();
  return ok;
}

uint32_t spotify_bloqueado_ms() {
  int32_t r = (int32_t)(s_bloqueadoAte - millis());
  return r > 0 ? (uint32_t)r : 0;
}

// Chamada à API com 401 → renova e repete uma vez; 429 → respeita o Retry-After.
static int api(const char* metodo, const char* caminho, const char* corpo, Leitor leitor) {
  if (spotify_bloqueado_ms()) return -429;
  if (!spotify_token_garantir()) return -401;
  for (int tentativa = 0; tentativa < 2; tentativa++) {
    uint32_t retry = 0;
    int codigo = api_spotify(metodo, caminho, s_auth, corpo, leitor, &retry);
    if (codigo == 401 && tentativa == 0) {
      s_temToken = false;
      if (!token_renovar()) return 401;
      continue;
    }
    if (codigo == 429) {
      if (retry == 0) retry = 5;
      s_bloqueadoAte = millis() + retry * 1000UL;
      Serial.printf("[spotify] 429: esperando %u s\n", (unsigned)retry);
    }
    return codigo;
  }
  return -1;
}

// ---------------------------------------------------------------------------
// Escolha de imagens (a largura pode vir null nas capas de playlist).
// Todas as capas saem da imagem de ~300 px: a miniatura de 64 px do Spotify é muito
// comprimida, e reduzir a de 300 na placa fica bem mais nítido.

static void imagem_media(JsonArrayConst imgs, char* out, size_t n) {
  out[0] = 0;
  int melhor = 1 << 30, maior = 0;
  const char* urlMaior = nullptr;
  for (JsonObjectConst im : imgs) {
    int w = im["width"] | 0;
    const char* u = im["url"];
    if (!u) continue;
    if (w == 0 && !out[0]) strlcpy(out, u, n);  // sem largura: costuma ser ~300 px
    if (w >= 240 && w < melhor) {
      melhor = w;
      strlcpy(out, u, n);
    }
    if (w > maior) {
      maior = w;
      urlMaior = u;
    }
  }
  if (!out[0] && urlMaior) strlcpy(out, urlMaior, n);
}

// ---------------------------------------------------------------------------
// Estado do player

int spotify_poll() {
  uint32_t versaoUi;
  {
    Trava t;
    versaoUi = g_estado.player.versaoUi;
  }
  JsonDocument filtro;
  filtro["is_playing"] = true;
  filtro["progress_ms"] = true;
  filtro["shuffle_state"] = true;
  filtro["context"]["uri"] = true;
  JsonObject it = filtro["item"].to<JsonObject>();
  it["id"] = true;
  it["name"] = true;
  it["duration_ms"] = true;
  it["artists"][0]["name"] = true;
  it["album"]["name"] = true;
  it["album"]["images"][0]["url"] = true;
  it["album"]["images"][0]["width"] = true;

  JsonDocument doc;
  bool lido = false;
  uint32_t t0 = millis();
  int codigo = api("GET", "/v1/me/player", nullptr, [&](Stream& s, int) {
    lido = !deserializeJson(doc, s, DeserializationOption::Filter(filtro));
  });
  if (codigo < 0) return codigo;
  if (codigo != 200 && codigo != 204) return codigo;
  if (codigo == 200 && !lido) return -2;

  uint32_t agora = millis();
  Trava t;
  PlayerEstado& p = g_estado.player;
  if (p.versaoUi != versaoUi) return codigo;  // o usuário mexeu durante a consulta: espera a próxima
  bool tocavaAntes = p.tocando;
  if (codigo == 204) {
    p.tocando = false;
  } else {
    p.tocando = doc["is_playing"] | false;
    p.aleatorio = doc["shuffle_state"] | false;
    p.progressoMs = doc["progress_ms"] | 0;
    p.lidoEm = t0 + (agora - t0) / 2;  // metade do tempo da requisição
    strlcpy(p.contexto, doc["context"]["uri"] | "", sizeof(p.contexto));
    p.semAparelho = false;
    JsonObject item = doc["item"];
    if (!item.isNull() && item["id"]) {
      Faixa& f = p.faixa;
      const char* id = item["id"];
      if (!p.temFaixa || strcmp(f.id, id) != 0) {
        strlcpy(f.id, id, sizeof(f.id));
        strlcpy(f.nome, item["name"] | "", sizeof(f.nome));
        strlcpy(f.artista, item["artists"][0]["name"] | "", sizeof(f.artista));
        strlcpy(f.album, item["album"]["name"] | "", sizeof(f.album));
        imagem_media(item["album"]["images"], f.capa300, sizeof(f.capa300));
      }
      f.duracaoMs = item["duration_ms"] | 0;
      p.temFaixa = true;
    }
  }
  // O Spotify confirmou o contexto pedido (ou desistimos depois de 10 s).
  if (p.iniciando && ((p.temFaixa && strcmp(p.contexto, p.pedidoUri) == 0) || agora - p.iniciandoEm > 10000)) {
    p.iniciando = false;
  } else if (p.iniciando) {
    strlcpy(p.contexto, p.pedidoUri, sizeof(p.contexto));  // não pisca o contexto antigo no Início
    p.tocando = true;
  }
  if (tocavaAntes && !p.tocando) p.pausadoDesde = agora;
  if (!p.tocando && p.pausadoDesde == 0) p.pausadoDesde = agora;
  p.versao++;
  return codigo;
}

// ---------------------------------------------------------------------------
// Comandos

static void marcar_sem_aparelho(bool v) {
  Trava t;
  if (g_estado.player.semAparelho != v) {
    g_estado.player.semAparelho = v;
    g_estado.player.versao++;
  }
}

// PUT /play; se der 404 (nenhum aparelho ativo), tenta no primeiro aparelho disponível.
static void tocar(const char* corpo) {
  int codigo = api("PUT", "/v1/me/player/play", corpo, nullptr);
  if (codigo != 404) {
    Serial.printf("[spotify] play: HTTP %d\n", codigo);
    return;
  }
  JsonDocument filtro;
  filtro["devices"][0]["id"] = true;
  filtro["devices"][0]["is_active"] = true;
  char aparelho[64] = "";
  api("GET", "/v1/me/player/devices", nullptr, [&](Stream& s, int) {
    JsonDocument doc;
    if (deserializeJson(doc, s, DeserializationOption::Filter(filtro))) return;
    for (JsonObject d : doc["devices"].as<JsonArray>()) {
      const char* id = d["id"];
      if (!id) continue;
      if (!aparelho[0] || (d["is_active"] | false)) strlcpy(aparelho, id, sizeof(aparelho));
    }
  });
  if (!aparelho[0]) {
    Serial.println("[spotify] nenhum aparelho disponível");
    marcar_sem_aparelho(true);
    {
      Trava t;
      g_estado.player.iniciando = false;
    }
    return;
  }
  String caminho = String("/v1/me/player/play?device_id=") + aparelho;
  codigo = api("PUT", caminho.c_str(), corpo, nullptr);
  Serial.printf("[spotify] play no primeiro aparelho: HTTP %d\n", codigo);
  marcar_sem_aparelho(codigo == 404);
}

void spotify_comando(const Comando& c) {
  int codigo = 0;
  switch (c.tipo) {
    case Cmd::Tocar: {
      JsonDocument d;
      d["context_uri"] = c.uri;
      String corpo;
      serializeJson(d, corpo);
      tocar(corpo.c_str());
      return;
    }
    case Cmd::Retomar: tocar(nullptr); return;
    case Cmd::Pausar: codigo = api("PUT", "/v1/me/player/pause", nullptr, nullptr); break;
    case Cmd::Proxima: codigo = api("POST", "/v1/me/player/next", nullptr, nullptr); break;
    case Cmd::Anterior:
      codigo = api("POST", "/v1/me/player/previous", nullptr, nullptr);
      // 403: o Spotify não deixa voltar (ex.: primeira faixa). Volta a música atual para o começo.
      if (codigo == 403) codigo = api("PUT", "/v1/me/player/seek?position_ms=0", nullptr, nullptr);
      break;
    case Cmd::Aleatorio:
      codigo = api("PUT", c.valor ? "/v1/me/player/shuffle?state=true" : "/v1/me/player/shuffle?state=false", nullptr, nullptr);
      break;
    case Cmd::Biblioteca: s_bibPedida = true; return;
  }
  Serial.printf("[spotify] comando %d: HTTP %d\n", (int)c.tipo, codigo);
  if (codigo == 404) marcar_sem_aparelho(true);
}

// ---------------------------------------------------------------------------
// Biblioteca do Início

bool spotify_biblioteca_pendente() { return s_bibPedida; }

static int achar(const ItemBib* v, int n, const char* uri) {
  for (int i = 0; i < n; i++)
    if (strcmp(v[i].uri, uri) == 0) return i;
  return -1;
}

static bool juntar(ItemBib* v, uint8_t& n, const char* uri, const char* nome, const char* capa) {
  if (n >= BIB_MAX || !uri || !uri[0] || achar(v, n, uri) >= 0) return false;
  strlcpy(v[n].uri, uri, sizeof(v[n].uri));
  strlcpy(v[n].nome, nome ? nome : "", sizeof(v[n].nome));
  strlcpy(v[n].capa, capa ? capa : "", sizeof(v[n].capa));
  n++;
  return true;
}

// Lê o array "chave" de uma resposta, um elemento por vez (cada um com o filtro),
// para não montar a resposta inteira na memória (o /me/albums tem mais de 1 MB).
template <typename F>
static void ler_itens(Stream& s, const char* chave, JsonDocument& filtro, F f) {
  char alvo[24];
  snprintf(alvo, sizeof(alvo), "\"%s\"", chave);
  if (!s.find(alvo) || !s.find("[")) return;
  for (;;) {
    JsonDocument doc;
    if (deserializeJson(doc, s, DeserializationOption::Filter(filtro))) return;
    f(doc.as<JsonObject>());
    if (!s.findUntil(",", "]")) return;  // próximo elemento, ou fim do array
  }
}

void spotify_carregar_biblioteca() {
  s_bibPedida = false;
  uint32_t t0 = millis();
  Biblioteca* nb = (Biblioteca*)calloc(1, sizeof(Biblioteca));
  ItemBib* albFaixas = (ItemBib*)calloc(BIB_MAX, sizeof(ItemBib));
  if (!nb || !albFaixas) {
    Serial.println("[spotify] sem memória para a biblioteca");
    free(nb);
    free(albFaixas);
    return;
  }
  uint8_t nAlbFaixas = 0;

  // 1. Histórico: playlists recentes (só a URI por enquanto), álbuns de contexto e das faixas.
  {
    JsonDocument filtro;
    filtro["context"]["type"] = true;
    filtro["context"]["uri"] = true;
    filtro["track"]["album"]["uri"] = true;
    filtro["track"]["album"]["name"] = true;
    filtro["track"]["album"]["images"][0]["url"] = true;
    filtro["track"]["album"]["images"][0]["width"] = true;
    int c = api("GET", "/v1/me/player/recently-played?limit=50", nullptr, [&](Stream& s, int) {
      ler_itens(s, "items", filtro, [&](JsonObject it) {
        const char* tipo = it["context"]["type"] | "";
        const char* uri = it["context"]["uri"] | "";
        JsonObject al = it["track"]["album"];
        char capa[200];
        imagem_media(al["images"], capa, sizeof(capa));
        if (strcmp(tipo, "playlist") == 0) juntar(nb->playlists, nb->nPlaylists, uri, "", "");
        if (strcmp(tipo, "album") == 0) juntar(nb->albuns, nb->nAlbuns, uri, al["name"] | "", capa);
        juntar(albFaixas, nAlbFaixas, al["uri"] | "", al["name"] | "", capa);
      });
    });
    Serial.printf("[spotify] histórico: HTTP %d, %d playlists, %d álbuns de contexto, %d de faixas\n", c,
                  nb->nPlaylists, nb->nAlbuns, nAlbFaixas);
  }
  for (int i = 0; i < nAlbFaixas; i++) juntar(nb->albuns, nb->nAlbuns, albFaixas[i].uri, albFaixas[i].nome, albFaixas[i].capa);
  free(albFaixas);
  int nRecentes = nb->nPlaylists;

  // 2. Playlists da biblioteca: completam o nome das recentes e entram depois delas.
  {
    JsonDocument filtro;
    filtro["uri"] = true;
    filtro["name"] = true;
    filtro["images"][0]["url"] = true;
    filtro["images"][0]["width"] = true;
    int c = api("GET", "/v1/me/playlists?limit=50", nullptr, [&](Stream& s, int) {
      ler_itens(s, "items", filtro, [&](JsonObject it) {
        const char* uri = it["uri"] | "";
        char capa[200];
        imagem_media(it["images"], capa, sizeof(capa));
        int k = achar(nb->playlists, nRecentes, uri);
        if (k >= 0) {
          strlcpy(nb->playlists[k].nome, it["name"] | "", sizeof(nb->playlists[k].nome));
          strlcpy(nb->playlists[k].capa, capa, sizeof(nb->playlists[k].capa));
        } else {
          juntar(nb->playlists, nb->nPlaylists, uri, it["name"] | "", capa);
        }
      });
    });
    Serial.printf("[spotify] playlists da biblioteca: HTTP %d\n", c);
  }

  // 3. Recentes fora da biblioteca: busca o nome; 403/404 (as do próprio Spotify) = "Mix do Spotify".
  for (int i = 0; i < nRecentes; i++) {
    ItemBib& it = nb->playlists[i];
    if (it.nome[0]) continue;
    const char* id = strrchr(it.uri, ':');
    if (!id) continue;
    String caminho = String("/v1/playlists/") + (id + 1) + "?fields=name,images";
    int c = api("GET", caminho.c_str(), nullptr, [&](Stream& s, int) {
      JsonDocument doc;
      if (deserializeJson(doc, s)) return;
      strlcpy(it.nome, doc["name"] | "", sizeof(it.nome));
      imagem_media(doc["images"], it.capa, sizeof(it.capa));
    });
    if (c == 403 || c == 404) strlcpy(it.nome, "Mix do Spotify", sizeof(it.nome));
  }
  uint8_t n = 0;  // tira as que ficaram sem nome (falha de rede)
  for (int i = 0; i < nb->nPlaylists; i++) {
    if (!nb->playlists[i].nome[0]) continue;
    if (n != i) nb->playlists[n] = nb->playlists[i];
    n++;
  }
  nb->nPlaylists = n;

  // 4. Álbuns salvos, só o que falta para 24 (cada álbum traz as faixas: ~25 KB).
  if (nb->nAlbuns < BIB_MAX) {
    JsonDocument filtro;
    filtro["album"]["uri"] = true;
    filtro["album"]["name"] = true;
    filtro["album"]["images"][0]["url"] = true;
    filtro["album"]["images"][0]["width"] = true;
    String caminho = String("/v1/me/albums?limit=") + (BIB_MAX - nb->nAlbuns);
    int c = api("GET", caminho.c_str(), nullptr, [&](Stream& s, int) {
      ler_itens(s, "items", filtro, [&](JsonObject it) {
        JsonObject al = it["album"];
        char capa[200];
        imagem_media(al["images"], capa, sizeof(capa));
        juntar(nb->albuns, nb->nAlbuns, al["uri"] | "", al["name"] | "", capa);
      });
    });
    Serial.printf("[spotify] álbuns salvos: HTTP %d\n", c);
  }

  {
    Trava tr;
    Biblioteca& b = g_estado.bib;
    memcpy(b.playlists, nb->playlists, sizeof(b.playlists));
    memcpy(b.albuns, nb->albuns, sizeof(b.albuns));
    b.nPlaylists = nb->nPlaylists;
    b.nAlbuns = nb->nAlbuns;
    b.carregada = true;
    b.carregadaEm = millis();
    b.versao++;
  }
  Serial.printf("[spotify] biblioteca: %d playlists, %d álbuns em %u ms | livre=%u bloco=%u\n", nb->nPlaylists,
                nb->nAlbuns, (unsigned)(millis() - t0), ESP.getFreeHeap(), ESP.getMaxAllocHeap());
  free(nb);
}
