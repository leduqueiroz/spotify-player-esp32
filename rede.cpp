#include "rede.h"

#include <HTTPClient.h>
#include <LittleFS.h>
#include <WiFi.h>

#include "ajustes.h"
#include <WiFiClientSecure.h>
#include <time.h>

#include "capas.h"
#include "certs.h"
#include "clima.h"
#include "estado.h"
#include "secrets.h"
#include "spotify.h"

const char* ca_accounts() { return CA_ACCOUNTS; }
const char* ca_api() { return CA_API; }
const char* ca_meteo() { return CA_METEO; }
const char* ca_imagens() { return CA_IMAGENS; }

bool relogio(int& h, int& m) {
  struct tm t;
  if (!getLocalTime(&t, 0) || t.tm_year < 124) return false;
  h = t.tm_hour;
  m = t.tm_min;
  return true;
}

int https(const char* metodo, const char* url, const char* ca, const char* auth, const char* corpo,
          const char* tipoCorpo, Leitor leitor, uint32_t* retryAfterS) {
  api_spotify_fechar();  // um TLS por vez: não há memória para dois
  WiFiClientSecure cli;
  cli.setCACert(ca);
  cli.setTimeout(15);
  HTTPClient http;
  http.useHTTP10(true);
  http.setReuse(false);
  http.setTimeout(15000);
  http.setConnectTimeout(10000);
  uint32_t t0 = millis();
  if (!http.begin(cli, url)) return -1;
  if (auth) http.addHeader("Authorization", auth);
  static const char* CABS[] = {"Retry-After"};
  http.collectHeaders(CABS, 1);
  int codigo;
  if (corpo) {
    http.addHeader("Content-Type", tipoCorpo ? tipoCorpo : "application/json");
    codigo = http.sendRequest(metodo, (uint8_t*)corpo, strlen(corpo));
  } else {
    if (strcmp(metodo, "GET") != 0) http.addHeader("Content-Length", "0");
    codigo = http.sendRequest(metodo, (uint8_t*)nullptr, 0);
  }
  uint32_t t1 = millis();
  if (codigo < 0) {
    char erro[120] = "";
    int n = cli.lastError(erro, sizeof(erro));
    Serial.printf("[https] %s %.48s: %s | tls %d (%s) | livre=%u bloco=%u\n", metodo, url,
                  http.errorToString(codigo).c_str(), n, erro, ESP.getFreeHeap(), ESP.getMaxAllocHeap());
  }
  if (codigo == 429 && retryAfterS) *retryAfterS = (uint32_t)http.header("Retry-After").toInt();
  if (codigo >= 200 && codigo < 300 && leitor) leitor(http.getStream(), http.getSize());
  http.end();
  uint32_t t2 = millis();
  if (t2 - t0 > 1500) {
    Serial.printf("[https] %.40s: conexão+pedido %u ms, leitura %u ms\n", url + 8, (unsigned)(t1 - t0),
                  (unsigned)(t2 - t1));
  }
  return codigo;
}

bool baixar_imagem(const char* url, const char* caminho, size_t maxBytes) {
  String u(url);
  if (u.startsWith("https://")) u = "http://" + u.substring(8);
  WiFiClient cli;
  HTTPClient http;
  http.useHTTP10(true);
  http.setReuse(false);
  http.setTimeout(10000);
  http.setConnectTimeout(5000);
  if (!http.begin(cli, u)) return false;
  int codigo = http.GET();
  int tam = http.getSize();
  size_t total = 0;
  bool ok = false;
  if (codigo == 200 && (tam <= 0 || (size_t)tam <= maxBytes)) {
    File f = LittleFS.open(caminho, "w");
    if (f) {
      Stream& s = http.getStream();
      uint8_t buf[1024];
      uint32_t ultimo = millis();
      // Lê só o que já chegou: readBytes() esperaria o tempo limite no último pedaço.
      while (tam <= 0 || total < (size_t)tam) {
        int disp = s.available();
        if (disp <= 0) {
          if (!cli.connected() || millis() - ultimo > 8000) break;
          vTaskDelay(pdMS_TO_TICKS(2));
          continue;
        }
        int n = s.readBytes(buf, min(disp, (int)sizeof(buf)));
        if (n <= 0) break;
        ultimo = millis();
        total += n;
        if (total > maxBytes) break;
        f.write(buf, n);
      }
      f.close();
      ok = total > 0 && total <= maxBytes && (tam <= 0 || total == (size_t)tam);
    }
  }
  http.end();
  if (!ok) {
    LittleFS.remove(caminho);
    Serial.printf("[capa] download falhou: HTTP %d, %u de %d bytes\n", codigo, (unsigned)total, tam);
  }
  return ok;
}

// ---------------------------------------------------------------------------
// API do Spotify: conexão HTTPS persistente, HTTP/1.1 com keep-alive.

static WiFiClientSecure* s_api = nullptr;
static char s_ultimoCab[48] = "";  // diagnóstico: como veio o corpo da última resposta
static const char* API_HOST = "api.spotify.com";

void api_spotify_fechar() {
  if (s_api) {
    s_api->stop();
    delete s_api;
    s_api = nullptr;
  }
}

// Corpo da resposta como Stream: respeita Content-Length ou "chunked".
class Corpo : public Stream {
 public:
  Corpo(WiFiClient& c, int tamanho, bool chunked) : c_(c), restante_(tamanho), chunked_(chunked) {
    fim_ = !chunked && tamanho == 0;
    semTamanho_ = !chunked && tamanho < 0;
    setTimeout(10000);
  }
  int available() override {
    if (fim_) return 0;
    int d = c_.available();
    if (!chunked_ && !semTamanho_ && d > restante_) d = restante_;
    return d > 0 ? d : 0;
  }
  int read() override {
    if (fim_) return -1;
    if (chunked_ && restante_ == 0 && !proximo_pedaco()) return -1;
    int b = byte_bloqueante();
    if (b < 0) {
      fim_ = true;
      return -1;
    }
    if (!semTamanho_) restante_--;
    if (!chunked_ && !semTamanho_ && restante_ == 0) fim_ = true;
    if (chunked_ && restante_ == 0) {  // fim do pedaço: consome o \r\n
      byte_bloqueante();
      byte_bloqueante();
    }
    return b;
  }
  int peek() override { return -1; }
  size_t write(uint8_t) override { return 0; }
  bool terminou() const { return fim_; }
  void descartar() {  // lê o que sobrou, para a conexão poder ser reusada
    uint32_t t0 = millis();
    while (!fim_ && millis() - t0 < 10000) {
      if (read() < 0) break;
    }
  }

 private:
  int byte_bloqueante() {
    uint32_t t0 = millis();
    while (!c_.available()) {
      if (!c_.connected() || millis() - t0 > 10000) return -1;
      vTaskDelay(1);
    }
    return c_.read();
  }
  bool linha(char* buf, size_t n) {
    size_t i = 0;
    for (;;) {
      int b = byte_bloqueante();
      if (b < 0) return false;
      if (b == '\n') break;
      if (b != '\r' && i + 1 < n) buf[i++] = (char)b;
    }
    buf[i] = 0;
    return true;
  }
  bool proximo_pedaco() {
    char l[24];
    if (!linha(l, sizeof(l))) {
      fim_ = true;
      return false;
    }
    restante_ = (int)strtol(l, nullptr, 16);
    if (restante_ <= 0) {  // pedaço final: consome os trailers até a linha vazia
      while (linha(l, sizeof(l)) && l[0]) {
      }
      fim_ = true;
      return false;
    }
    return true;
  }
  WiFiClient& c_;
  int restante_;
  bool chunked_;
  bool semTamanho_ = false;
  bool fim_ = false;
};

static bool ler_linha(WiFiClient& c, char* buf, size_t n, uint32_t limiteMs) {
  size_t i = 0;
  uint32_t t0 = millis();
  for (;;) {
    while (!c.available()) {
      if (!c.connected() || millis() - t0 > limiteMs) return false;
      vTaskDelay(1);
    }
    int b = c.read();
    if (b == '\n') break;
    if (b != '\r' && i + 1 < n) buf[i++] = (char)b;
  }
  buf[i] = 0;
  return true;
}

static int api_uma_vez(const char* metodo, const char* caminho, const char* auth, const char* corpo, Leitor& leitor,
                       uint32_t* retryAfterS, bool& reusada) {
  reusada = s_api && s_api->connected();
  if (!reusada) {
    api_spotify_fechar();
    s_api = new WiFiClientSecure();
    s_api->setCACert(ca_api());
    s_api->setTimeout(15);
    uint32_t t0 = millis();
    if (!s_api->connect(API_HOST, 443)) {
      char erro[100] = "";
      int n = s_api->lastError(erro, sizeof(erro));
      Serial.printf("[api] conexão falhou: tls %d (%s) | livre=%u bloco=%u\n", n, erro, ESP.getFreeHeap(),
                    ESP.getMaxAllocHeap());
      api_spotify_fechar();
      return -1;
    }
    Serial.printf("[api] conectado em %u ms\n", (unsigned)(millis() - t0));
  }
  WiFiClientSecure& c = *s_api;
  size_t lenCorpo = corpo ? strlen(corpo) : 0;
  char cab[900];
  int n = snprintf(cab, sizeof(cab),
                   "%s %s HTTP/1.1\r\nHost: %s\r\nAuthorization: %s\r\nConnection: keep-alive\r\n"
                   "Accept: application/json\r\nContent-Length: %u\r\n%s\r\n",
                   metodo, caminho, API_HOST, auth, (unsigned)lenCorpo,
                   corpo ? "Content-Type: application/json\r\n" : "");
  if (n <= 0 || n >= (int)sizeof(cab) || c.write((const uint8_t*)cab, n) != (size_t)n) return -1;
  if (lenCorpo && c.write((const uint8_t*)corpo, lenCorpo) != lenCorpo) return -1;

  uint32_t tEnv = millis();
  char l[160];
  if (!ler_linha(c, l, sizeof(l), 15000)) return -1;
  uint32_t tStatus = millis();
  int codigo = 0;
  if (sscanf(l, "HTTP/1.%*d %d", &codigo) != 1) return -1;
  int tamanho = -1;
  bool chunked = false, fechar = false;
  for (;;) {
    if (!ler_linha(c, l, sizeof(l), 10000)) return -1;
    if (!l[0]) break;
    if (!strncasecmp(l, "Content-Length:", 15)) tamanho = atoi(l + 15);
    else if (!strncasecmp(l, "Transfer-Encoding:", 18) && strcasestr(l, "chunked")) chunked = true;
    else if (!strncasecmp(l, "Connection:", 11) && strcasestr(l, "close")) fechar = true;
    else if (!strncasecmp(l, "Retry-After:", 12) && retryAfterS) *retryAfterS = (uint32_t)atoi(l + 12);
  }
  if (codigo == 204 || codigo == 304) {
    tamanho = 0;
    chunked = false;
  }
  uint32_t tCab = millis();
  if (!chunked && tamanho < 0) fechar = true;  // corpo vai até a conexão fechar
  snprintf(s_ultimoCab, sizeof(s_ultimoCab), "%s%d%s st=%u cab=%u", chunked ? "chunked " : "len=", chunked ? 0 : tamanho,
           fechar ? " close" : "", (unsigned)(tStatus - tEnv), (unsigned)(tCab - tStatus));
  Corpo body(c, tamanho, chunked);
  // Sem corpo (204, ou Content-Length 0): não chama o leitor, que esperaria dados até o tempo limite.
  if (codigo >= 200 && codigo < 300 && leitor && !body.terminou()) leitor(body, tamanho);
  body.descartar();
  if (fechar || !body.terminou()) api_spotify_fechar();
  return codigo;
}

int api_spotify(const char* metodo, const char* caminho, const char* auth, const char* corpo, Leitor leitor,
                uint32_t* retryAfterS) {
  uint32_t t0 = millis();
  bool reusada = false;
  int codigo = api_uma_vez(metodo, caminho, auth, corpo, leitor, retryAfterS, reusada);
  if (codigo < 0 && reusada) {  // o servidor fechou a conexão ociosa: reconecta e tenta de novo
    api_spotify_fechar();
    codigo = api_uma_vez(metodo, caminho, auth, corpo, leitor, retryAfterS, reusada);
  }
  if (codigo < 0) api_spotify_fechar();
  uint32_t dt = millis() - t0;
  if (dt > 1500) Serial.printf("[api] %s %.40s: HTTP %d, %u ms (%s)\n", metodo, caminho, codigo, (unsigned)dt, s_ultimoCab);
  return codigo;
}

// ---------------------------------------------------------------------------

static void marcar(bool RedeEstado::*campo, bool valor) {
  Trava t;
  g_estado.rede.*campo = valor;
}

static void tarefa(void*) {
  bool fsOk = capas_iniciar_fs();
  Serial.printf("[rede] LittleFS %s\n", fsOk ? "ok" : "FALHOU (capas sem cache)");
  spotify_iniciar();

  String ssid, senha;
  wifi_credenciais(ssid, senha);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  if (ssid.length()) WiFi.begin(ssid.c_str(), senha.c_str());
  else Serial.println("[rede] nenhum Wi-Fi configurado: use o celular (rede " AP_NOME ")");

  uint32_t esperaWifi = 15000;
  uint32_t semWifiDesde = millis();
  uint32_t proxTentativa = millis() + 15000;
  bool horaPedida = false;
  uint32_t proxClima = 0, esperaClima = 5000;
  uint32_t proxPoll = 0, esperaPoll = POLL_RAPIDO_MS;
  uint32_t rajadaAte = 0;
  uint32_t comandoFeitoEm = 0;  // para destravar os controles depois da confirmação  // depois de um comando: consulta a cada 0,7 s por 5 s

  for (;;) {
    // ----- Página de ajustes (rede própria ou tela de ajustes aberta) -----
    if (ajustes_trabalhar()) {  // Wi-Fi novo salvo pela página
      wifi_credenciais(ssid, senha);
      WiFi.disconnect(false);
      WiFi.begin(ssid.c_str(), senha.c_str());
      esperaWifi = 15000;
      proxTentativa = millis() + 20000;
      semWifiDesde = millis();
    }

    // ----- Wi-Fi: tenta de novo com espera crescente; sem Wi-Fi por 30 s, liga a rede própria -----
    if (WiFi.status() != WL_CONNECTED) {
      if (g_estado.rede.wifi) {
        Serial.println("[rede] Wi-Fi caiu");
        marcar(&RedeEstado::wifi, false);
        semWifiDesde = millis();
      }
      uint32_t agoraW = millis();
      if (!g_estado.ajustes.ap && (!ssid.length() || agoraW - semWifiDesde > AP_SEM_WIFI_MS)) ajustes_ap_iniciar();
      // Com alguém na rede própria, não troca de canal (derrubaria o celular).
      bool podeTentar = !g_estado.ajustes.ap || WiFi.softAPgetStationNum() == 0;
      if (podeTentar && ssid.length() && (int32_t)(agoraW - proxTentativa) >= 0) {
        Serial.printf("[rede] sem Wi-Fi; tentando de novo\n");
        WiFi.disconnect(false);
        WiFi.begin(ssid.c_str(), senha.c_str());
        proxTentativa = agoraW + esperaWifi;
        esperaWifi = min<uint32_t>(esperaWifi * 2, 60000);
      }
      vTaskDelay(pdMS_TO_TICKS(20));
      continue;
    }
    if (!g_estado.rede.wifi) {
      esperaWifi = 15000;
      Serial.printf("[rede] Wi-Fi ok, IP %s, RSSI %d\n", WiFi.localIP().toString().c_str(),
                    WiFi.RSSI());
      marcar(&RedeEstado::wifi, true);
      if (g_estado.ajustes.ap && !g_estado.ajustes.pedido) ajustes_ap_parar();
    }

    // ----- Horário (o TLS precisa dele para validar certificados) -----
    if (!g_estado.rede.hora) {
      if (!horaPedida) {
        configTzTime(FUSO_HORARIO, NTP_1, NTP_2);
        horaPedida = true;
      }
      int h, m;
      if (!relogio(h, m)) {
        vTaskDelay(pdMS_TO_TICKS(250));
        continue;
      }
      Serial.printf("[rede] horário acertado: %02d:%02d\n", h, m);
      marcar(&RedeEstado::hora, true);
    }

    // ----- Comandos do usuário têm prioridade -----
    Comando cmd;
    while (comando_receber(cmd, 0)) {
      spotify_comando(cmd);
      proxPoll = millis() + 300;  // confere o resultado logo depois
      rajadaAte = millis() + 5000;
      comandoFeitoEm = millis();
    }

    uint32_t agora = millis();

    // ----- Clima a cada 30 min -----
    if ((int32_t)(agora - proxClima) >= 0) {
      bool ok = clima_atualizar();
      if (ok) {
        esperaClima = 5000;
        proxClima = millis() + CLIMA_INTERVALO_MS;
      } else {
        proxClima = millis() + esperaClima;
        esperaClima = min<uint32_t>(esperaClima * 2, 10UL * 60 * 1000);
      }
    }

    // ----- Primeira carga concluída -----
    if (!g_estado.rede.pronto) {
      spotify_token_garantir();
      marcar(&RedeEstado::pronto, true);
      Serial.println("[rede] pronto");
    }

    // ----- Estado do player -----
    if ((int32_t)(millis() - proxPoll) >= 0) {
      int r = spotify_poll();
      uint32_t intervalo = g_estado.pollRapido ? POLL_RAPIDO_MS : POLL_LENTO_MS;
      if ((int32_t)(rajadaAte - millis()) > 0) intervalo = 700;
      if (r >= 0 && comandoFeitoEm && millis() - comandoFeitoEm >= 800) {
        comandoFeitoEm = 0;
        Trava t;
        if (g_estado.player.ocupado) {
          g_estado.player.ocupado = false;
          g_estado.player.versao++;
        }
      }
      if (r >= 0) {
        esperaPoll = POLL_RAPIDO_MS;
        proxPoll = millis() + intervalo;
      } else {
        proxPoll = millis() + max(intervalo, esperaPoll);
        esperaPoll = min<uint32_t>(esperaPoll * 2, 60000);
      }
      uint32_t bloq = spotify_bloqueado_ms();
      if (bloq) proxPoll = millis() + bloq;
    }

    // ----- Biblioteca do Início -----
    if (spotify_biblioteca_pendente()) spotify_carregar_biblioteca();

    // ----- Capas: uma por volta, para não atrasar comandos -----
    if (!capas_trabalhar()) {
      if (comando_receber(cmd, 100)) {
        spotify_comando(cmd);
        proxPoll = millis() + 300;
        rajadaAte = millis() + 5000;
        comandoFeitoEm = millis();
      }
    }
  }
}

// Prioridade 0 (a mesma da tarefa ociosa): o handshake TLS e a leitura do stream ocupam a CPU
// por segundos; com prioridade igual o FreeRTOS reveza e o watchdog do núcleo 0 continua alimentado.
void rede_iniciar() { xTaskCreatePinnedToCore(tarefa, "rede", 16384, nullptr, tskIDLE_PRIORITY, nullptr, 0); }
