#include "capas.h"

#include <LittleFS.h>
#include <TJpg_Decoder.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

#include "canvas.h"
#include "config.h"
#include "rede.h"

struct Vaga {
  uint16_t* px;  // nullptr nas vagas da grade: desenhadas direto do arquivo do cache
  char arquivo[80];
  int lado;
  volatile bool pronta;
  volatile bool pedida;
  char url[200];
  volatile uint32_t geracao;
};

static Vaga s_vagas[N_CAPAS];
static SemaphoreHandle_t s_mx;
static bool s_fsOk = false;

static const char* TMP_JPG = CACHE_DIR "/tmp.jpg";
#define JPG_MAX_BYTES (400UL * 1024)

void capas_iniciar() {
  s_mx = xSemaphoreCreateMutex();
  for (int i = 0; i < N_CAPAS; i++) {
    int lado = (i == CAPA_PLAYER) ? 120 : (i == CAPA_DESCANSO ? 44 : 64);
    s_vagas[i].lado = lado;
    // Só o player e o descanso ficam em RAM (32 KB); a grade lê do LittleFS e não ocupa RAM,
    // o que deixa memória para o TLS (cada conexão HTTPS precisa de 60 a 80 KB).
    s_vagas[i].px = (i < CAPA_GRADE0) ? (uint16_t*)malloc(lado * lado * 2) : nullptr;
    s_vagas[i].arquivo[0] = 0;
    s_vagas[i].pronta = s_vagas[i].pedida = false;
    s_vagas[i].url[0] = 0;
    s_vagas[i].geracao = 0;
  }
}

int capas_lado(int vaga) { return s_vagas[vaga].lado; }

void capas_pedir(int vaga, const char* url) {
  Vaga& v = s_vagas[vaga];
  xSemaphoreTake(s_mx, portMAX_DELAY);
  if (strcmp(v.url, url) != 0) {  // capa que falhou só é pedida de novo se a URL mudar
    strlcpy(v.url, url, sizeof(v.url));
    v.pronta = false;
    v.pedida = url[0] != 0;
    v.geracao++;
  }
  xSemaphoreGive(s_mx);
}

bool capas_pronta(int vaga) { return s_vagas[vaga].pronta; }

bool capas_desenhar(Canvas& c, int vaga, int x, int y, float raio) {
  Vaga& v = s_vagas[vaga];
  if (!v.pronta) return false;
  int lado = v.lado;
  int ya = max(y, c.y0), yb = min(y + lado, c.y1());
  if (ya >= yb || x >= c.x1() || x + lado <= c.x0) return true;
  if (v.px) {
    imagem_arred(c, v.px, x, y, lado, raio);
    return true;
  }
  File f = LittleFS.open(v.arquivo, "r");
  if (!f) return false;
  uint16_t linha[64];
  bool ok = f.seek((ya - y) * lado * 2);
  for (int yy = ya; ok && yy < yb; yy++) {
    ok = f.read((uint8_t*)linha, lado * 2) == (size_t)(lado * 2);
    if (ok) imagem_arred_linha(c, linha, x, y, lado, raio, yy);
  }
  f.close();
  return ok;
}
uint32_t capas_geracao(int vaga) { return s_vagas[vaga].geracao; }

// ---------------------------------------------------------------------------
// Cache

// Nome no cache: o id da imagem (o trecho depois de /image/) ou um hash da URL.
static void chave(const char* url, char* out, size_t n) {
  const char* p = strstr(url, "/image/");
  if (p) {
    p += 7;
    size_t len = strcspn(p, "/?");
    if (len > 0 && len < 48 && len < n) {
      memcpy(out, p, len);
      out[len] = 0;
      return;
    }
  }
  uint64_t h = 1469598103934665603ULL;
  for (const char* q = url; *q; q++) h = (h ^ (uint8_t)*q) * 1099511628211ULL;
  snprintf(out, n, "h%08x%08x", (unsigned)(h >> 32), (unsigned)h);
}

static void caminho(const char* url, int lado, char* out, size_t n) {
  char k[56];
  chave(url, k, sizeof(k));
  snprintf(out, n, CACHE_DIR "/%s_%d.raw", k, lado);
}

static size_t fs_livre() { return LittleFS.totalBytes() - LittleFS.usedBytes(); }

// Apaga as capas mais antigas até sobrar CACHE_FOLGA_BYTES livres de verdade (o LittleFS grava
// em blocos de 4 KB, então o espaço ocupado é maior que a soma dos tamanhos).
static void cache_limitar() {
  while (fs_livre() < CACHE_FOLGA_BYTES) {
    File d = LittleFS.open(CACHE_DIR);
    String velho;
    time_t tVelho = 0;
    for (File f = d.openNextFile(); f; f = d.openNextFile()) {
      time_t t = f.getLastWrite();
      if (velho.isEmpty() || t < tVelho) {
        velho = String(CACHE_DIR "/") + f.name();
        tVelho = t;
      }
    }
    d.close();
    if (velho.isEmpty()) break;
    LittleFS.remove(velho);
  }
}

void capas_liberar_espaco() {
  if (s_fsOk) cache_limitar();
}

bool capas_iniciar_fs() {
  s_fsOk = LittleFS.begin(true);
  if (!s_fsOk) return false;
  if (!LittleFS.exists(CACHE_DIR)) LittleFS.mkdir(CACHE_DIR);
  LittleFS.remove(TMP_JPG);
  // Capas da música tocando (player 120 px, descanso 44 px) não ficam mais no cache: apaga as antigas.
  File d;
  String apagar[16];
  int nApagar, apagadas = 0;
  do {
    nApagar = 0;
    d = LittleFS.open(CACHE_DIR);
    for (File f = d.openNextFile(); f && nApagar < 16; f = d.openNextFile()) {
      String nome = f.name();
      if (nome.endsWith("_120.raw") || nome.endsWith("_44.raw")) apagar[nApagar++] = String(CACHE_DIR "/") + nome;
    }
    d.close();
    for (int i = 0; i < nApagar; i++) LittleFS.remove(apagar[i]);
    apagadas += nApagar;
  } while (nApagar > 0);
  cache_limitar();
  int n = 0;
  size_t soma = 0;
  d = LittleFS.open(CACHE_DIR);
  for (File f = d.openNextFile(); f; f = d.openNextFile()) {
    soma += f.size();
    n++;
  }
  d.close();
  Serial.printf("[capa] cache: %d arquivos, %u KB (apagadas %d da música tocando), livre %u de %u KB\n", n,
                (unsigned)(soma / 1024), apagadas, (unsigned)(fs_livre() / 1024),
                (unsigned)(LittleFS.totalBytes() / 1024));
  return true;
}

// ---------------------------------------------------------------------------
// Decodificação e encaixe

static inline void rgb(uint16_t c, int& r, int& g, int& b) {
  r = (c >> 11) & 0x1F;
  g = (c >> 5) & 0x3F;
  b = c & 0x1F;
}

// Redimensionamento em streaming: o TJpg entrega blocos (MCUs) em ordem, linha de MCUs
// por linha de MCUs. Guardamos só a linha de MCUs atual (até 16 linhas) e a última linha
// da anterior, e emitimos as linhas de destino (bilinear) assim que as de origem chegam.
// Assim a imagem nunca fica inteira na memória (antes: até 50 KB; agora: ~5 KB).
#define MCU_MAX 16
#define SRC_MAX 400
static struct {
  uint16_t* dst;
  int T, dw, dh, ox, oy;
  int sw, sh;
  uint16_t* buf;  // MCU_MAX linhas x sw
  uint16_t* ant;  // última linha da linha de MCUs anterior
  int mcuY, mcuH;
  int proxDy;
  uint32_t sr, sg, sb, n;  // soma da borda (cor das faixas, se a imagem não for quadrada)
} R;

static inline uint16_t origem(int y, int x) {
  if (y < R.mcuY) return R.ant[x];
  int k = y - R.mcuY;
  if (k >= R.mcuH) k = R.mcuH - 1;
  return R.buf[k * R.sw + x];
}

static void emitir(int limiteY) {
  while (R.proxDy < R.dh) {
    float fy = (R.proxDy + 0.5f) * R.sh / R.dh - 0.5f;
    if (fy < 0) fy = 0;
    int y0 = (int)fy, y1 = min(y0 + 1, R.sh - 1);
    if (y1 >= limiteY) return;
    if (y0 < R.mcuY - 1) y0 = R.mcuY - 1;
    int wy = (int)((fy - (int)fy) * 256);
    uint16_t* d = R.dst + (R.proxDy + R.oy) * R.T + R.ox;
    for (int x = 0; x < R.dw; x++) {
      float fx = (x + 0.5f) * R.sw / R.dw - 0.5f;
      if (fx < 0) fx = 0;
      int x0 = (int)fx, x1 = min(x0 + 1, R.sw - 1);
      int wx = (int)((fx - x0) * 256);
      int r00, g00, b00, r01, g01, b01, r10, g10, b10, r11, g11, b11;
      rgb(origem(y0, x0), r00, g00, b00);
      rgb(origem(y0, x1), r01, g01, b01);
      rgb(origem(y1, x0), r10, g10, b10);
      rgb(origem(y1, x1), r11, g11, b11);
      int r = ((r00 * (256 - wx) + r01 * wx) * (256 - wy) + (r10 * (256 - wx) + r11 * wx) * wy + 32768) >> 16;
      int g = ((g00 * (256 - wx) + g01 * wx) * (256 - wy) + (g10 * (256 - wx) + g11 * wx) * wy + 32768) >> 16;
      int b = ((b00 * (256 - wx) + b01 * wx) * (256 - wy) + (b10 * (256 - wx) + b11 * wx) * wy + 32768) >> 16;
      d[x] = (uint16_t)((r << 11) | (g << 5) | b);
    }
    R.proxDy++;
  }
}

static bool tjpg_bloco(int16_t x, int16_t y, uint16_t w, uint16_t h, uint16_t* bmp) {
  if (x == 0) {
    R.mcuY = y;
    R.mcuH = min<int>(h, MCU_MAX);
  }
  for (int j = 0; j < R.mcuH && j < h; j++) {
    int yy = y + j;
    if (yy >= R.sh) break;
    for (int i = 0; i < w; i++) {
      int xx = x + i;
      if (xx >= R.sw) break;
      uint16_t c = bmp[j * w + i];
      R.buf[j * R.sw + xx] = c;
      if (yy == 0 || yy == R.sh - 1 || xx == 0 || xx == R.sw - 1) {
        int r, g, b;
        rgb(c, r, g, b);
        R.sr += r;
        R.sg += g;
        R.sb += b;
        R.n++;
      }
    }
  }
  if (x + w >= R.sw) {  // terminou a linha de MCUs
    emitir(R.mcuY + R.mcuH);
    memcpy(R.ant, R.buf + (R.mcuH - 1) * R.sw, R.sw * 2);
  }
  return true;
}

// Decodifica TMP_JPG para dst (T x T). Escala do TJpg: a maior que ainda deixa a imagem >= T.
// Sem cortar: se não for quadrada, sobra faixa da cor média da borda. Quase quadrada (< 4%) é esticada.
static bool decodificar(uint16_t* dst, int T) {
  uint16_t w = 0, h = 0;
  JRESULT r = TJpgDec.getFsJpgSize(&w, &h, TMP_JPG, LittleFS);
  if (r != JDR_OK || !w || !h) {
    Serial.printf("[capa] JPEG ilegível (erro %d)\n", (int)r);
    return false;
  }
  int escala = 1;
  for (int sc : {8, 4, 2}) {
    if (max(w, h) / sc >= T) {
      escala = sc;
      break;
    }
  }
  R.sw = max(1, w / escala);  // o tjpgd arredonda para baixo (rx >>= scale)
  R.sh = max(1, h / escala);
  if (R.sw > SRC_MAX || R.sh > SRC_MAX) {
    Serial.printf("[capa] imagem grande demais: %ux%u\n", w, h);
    return false;
  }
  R.T = T;
  R.dw = R.dh = T;
  int maior = max(R.sw, R.sh), menor = min(R.sw, R.sh);
  if (menor * 100 < maior * 96) {
    if (R.sw > R.sh) R.dh = max(1, (int)lroundf((float)T * R.sh / R.sw));
    else R.dw = max(1, (int)lroundf((float)T * R.sw / R.sh));
  }
  R.ox = (T - R.dw) / 2;
  R.oy = (T - R.dh) / 2;
  R.dst = dst;
  R.mcuY = 0;
  R.mcuH = 1;
  R.proxDy = 0;
  R.sr = R.sg = R.sb = R.n = 0;
  R.buf = (uint16_t*)malloc(MCU_MAX * R.sw * 2);
  R.ant = (uint16_t*)malloc(R.sw * 2);
  if (!R.buf || !R.ant) {
    free(R.buf);
    free(R.ant);
    Serial.println("[capa] sem memória para decodificar");
    return false;
  }
  TJpgDec.setJpgScale(escala);
  TJpgDec.setSwapBytes(false);
  TJpgDec.setCallback(tjpg_bloco);
  JRESULT r2 = TJpgDec.drawFsJpg(0, 0, TMP_JPG, LittleFS);
  if (r2 == JDR_OK) emitir(1 << 30);  // garante as últimas linhas (origem() repete a última recebida)
  free(R.buf);
  free(R.ant);
  bool ok = r2 == JDR_OK && R.proxDy == R.dh;
  if (!ok) {
    Serial.printf("[capa] falha ao decodificar %ux%u (erro %d, %d/%d linhas)\n", w, h, (int)r2, R.proxDy, R.dh);
    return false;
  }
  if (R.dw != T || R.dh != T) {  // faixas laterais com a cor média da borda
    uint16_t media = R.n ? (uint16_t)(((R.sr / R.n) << 11) | ((R.sg / R.n) << 5) | (R.sb / R.n)) : 0;
    for (int y = 0; y < T; y++)
      for (int x = 0; x < T; x++)
        if (y < R.oy || y >= R.oy + R.dh || x < R.ox || x >= R.ox + R.dw) dst[y * T + x] = media;
  }
  return true;
}

static void gravar_cache(const char* cam, const uint16_t* px, int T) {
  File f = LittleFS.open(cam, "w");
  if (!f) return;
  size_t n = f.write((const uint8_t*)px, T * T * 2);
  f.close();
  if (n != (size_t)(T * T * 2)) {
    LittleFS.remove(cam);
    return;
  }
  cache_limitar();
}

bool capas_trabalhar() {
  // Ordem de prioridade: player, descanso, grade.
  for (int i = 0; i < N_CAPAS; i++) {
    Vaga& v = s_vagas[i];
    if (!v.pedida) continue;
    char url[200];
    uint32_t ger;
    xSemaphoreTake(s_mx, portMAX_DELAY);
    strlcpy(url, v.url, sizeof(url));
    ger = v.geracao;
    xSemaphoreGive(s_mx);

    char cam[80];
    caminho(url, v.lado, cam, sizeof(cam));
    // A vaga não está pronta enquanto a escrevemos: a interface não lê os pixels.
    // Player e descanso (com pixels em RAM) são a música tocando: sem cache, baixa sempre.
    // Grade (playlists e álbuns) usa o cache no LittleFS.
    bool ok = !v.px && s_fsOk && LittleFS.exists(cam);
    if (!ok && s_fsOk) {
      uint32_t t0 = millis();
      cache_limitar();
      if (baixar_imagem(url, TMP_JPG, JPG_MAX_BYTES)) {
        uint16_t* destino = v.px ? v.px : (uint16_t*)malloc(v.lado * v.lado * 2);
        if (destino) {
          ok = decodificar(destino, v.lado);
          LittleFS.remove(TMP_JPG);
          if (ok && !v.px) gravar_cache(cam, destino, v.lado);
          if (!v.px) {
            free(destino);
            ok = ok && LittleFS.exists(cam);
          }
        }
        LittleFS.remove(TMP_JPG);
      }
      Serial.printf("[capa] vaga %d (%d px) %.40s: %s em %u ms\n", i, v.lado, cam + sizeof(CACHE_DIR),
                    ok ? "baixada" : "FALHOU", (unsigned)(millis() - t0));
    }

    xSemaphoreTake(s_mx, portMAX_DELAY);
    if (v.geracao == ger) {  // ninguém pediu outra capa enquanto isso
      strlcpy(v.arquivo, cam, sizeof(v.arquivo));
      v.pedida = false;
      v.pronta = ok;
      v.geracao++;
    }
    xSemaphoreGive(s_mx);
    return true;
  }
  return false;
}

void capas_despejar(int vaga) {
  Vaga& v = s_vagas[vaga];
  if (!v.pronta) {
    Serial.printf("CAPA %d nao_pronta\n", vaga);
    return;
  }
  Serial.printf("CAPA %d %d\n", vaga, v.lado);
  File f;
  if (!v.px) f = LittleFS.open(v.arquivo, "r");
  uint16_t linha[120];
  for (int y = 0; y < v.lado; y++) {
    if (v.px) memcpy(linha, v.px + y * v.lado, v.lado * 2);
    else if (f.read((uint8_t*)linha, v.lado * 2) != (size_t)(v.lado * 2)) break;
    for (int x = 0; x < v.lado; x++) Serial.printf("%04x", linha[x]);
    Serial.println();
  }
  if (f) f.close();
  Serial.println("FIM");
}
