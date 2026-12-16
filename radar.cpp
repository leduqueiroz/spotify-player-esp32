#include "radar.h"
#include "capas.h"

#include <ArduinoJson.h>
#include <LittleFS.h>
#include <rom/miniz.h>
#include <time.h>

#include "config.h"
#include "rede.h"
#include "secrets.h"

// Esquema de cores "Universal Blue" (2), sem suavização e sem neve: cor RGBA de cada dBZ,
// de -32 a 95 (tabela oficial: rainviewer.com/files/rainviewer_api_colors_table.csv).
static const uint32_t CORES[128] = {
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,  // -32
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,  // -24
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x63615914, 0x66635A19,  // -16
    0x69665C1E, 0x6C685D24, 0x6F6B5F29, 0x726E612E, 0x75706234, 0x78736439, 0x7C75653E, 0x7F786744,  // -8
    0x827B6949, 0x857D6A4E, 0x88806C54, 0x8B826D59, 0x8E856F5E, 0x92887164, 0x9E93756E, 0xAA9E7978,  // 0
    0xB6A97E82, 0xC2B4828C, 0xCEC08796, 0xD2C48BA0, 0xD6C88FAA, 0xDACC93B4, 0xDED097BE, 0x88DDEEFF,  // 8
    0x6CD1EBFF, 0x51C5E8FF, 0x36BAE5FF, 0x1BAEE2FF, 0x00A3E0FF, 0x009AD5FF, 0x0091CAFF, 0x0088BFFF,  // 16
    0x007FB4FF, 0x0077AAFF, 0x0070A3FF, 0x00699CFF, 0x006295FF, 0x005B8EFF, 0x005588FF, 0x005180FF,  // 24
    0x004E78FF, 0x004A70FF, 0x004768FF, 0xFFEE00FF, 0xFFE000FF, 0xFFD200FF, 0xFFC500FF, 0xFFB700FF,  // 32
    0xFFAA00FF, 0xFF9F00FF, 0xFF9500FF, 0xFF8B00FF, 0xFF8100FF, 0xFF4400FF, 0xF23600FF, 0xE62800FF,  // 40
    0xD91B00FF, 0xCD0D00FF, 0xC10000FF, 0xA80000FF, 0x8F0000FF, 0x760000FF, 0x5D0000FF, 0xFFAAFFFF,  // 48
    0xFF9FFFFF, 0xFF95FFFF, 0xFF8BFFFF, 0xFF81FFFF, 0xFF77FFFF, 0xFF6CFFFF, 0xFF62FFFF, 0xFF58FFFF,  // 56
    0xFF4EFFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF,  // 64
    0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0x00FF00FF, 0x00FF00FF, 0x00FF00FF, 0x00FF00FF, 0x00FF00FF,  // 72
    0x00FF00FF, 0x00FF00FF, 0x00FF00FF, 0x00FF00FF, 0x00FF00FF, 0x00FF00FF, 0x00FF00FF, 0x00FF00FF,  // 80
    0x00FF00FF, 0x00FF00FF, 0x00FF00FF, 0x00FF00FF, 0x00FF00FF, 0x00FF00FF, 0x00FF00FF, 0x00FF00FF,  // 88
};

static int dbz_da_cor(uint32_t rgba) {
  if ((rgba & 0xFF) == 0) return -32;
  int melhor = -32;
  long menor = LONG_MAX;
  for (int i = 0; i < 128; i++) {
    if (CORES[i] == rgba) return i - 32;
    long d = 0;
    for (int k = 0; k < 32; k += 8) {
      long a = (long)((rgba >> k) & 0xFF) - (long)((CORES[i] >> k) & 0xFF);
      d += a * a;
    }
    if (d < menor) {
      menor = d;
      melhor = i - 32;
    }
  }
  return melhor;
}

// Lê o PNG do radar (256x256 RGBA, 8 bits, sem entrelaçamento) linha por linha, com o
// descompressor da ROM do ESP32 (dois blocos: 32 KB + ~11 KB; a PNGdec pedia ~48 KB de uma
// vez e não cabia). Só as linhas perto da casa interessam. A imagem é centrada na casa (128, 128).
struct Leitura {
  int dbzCasa;
  int d2;      // menor distância² (px) até a chuva >= RADAR_VEM_DBZ, dentro de RADAR_RAIO_PX
  int d2Algo;  // menor distância² (px) até a chuva >= RADAR_ALGO_DBZ, dentro de RADAR_LONGE_PX
};

static const int RAIO_MAX = RADAR_LONGE_PX > RADAR_RAIO_PX ? RADAR_LONGE_PX : RADAR_RAIO_PX;

static void ler_linha(Leitura& L, int y, const uint8_t* px) {
  int dy = y - 128;
  if (dy < -RAIO_MAX || dy > RAIO_MAX) return;
  for (int dx = -RAIO_MAX; dx <= RAIO_MAX; dx++) {
    const uint8_t* q = px + (128 + dx) * 4;
    if (q[3] == 0) continue;
    int z = dbz_da_cor(((uint32_t)q[0] << 24) | ((uint32_t)q[1] << 16) | ((uint32_t)q[2] << 8) | q[3]);
    if (dx == 0 && dy == 0) L.dbzCasa = z;  // só o pixel da casa (~1 km)
    int d2 = dx * dx + dy * dy;
    if (z >= RADAR_VEM_DBZ && d2 <= RADAR_RAIO_PX * RADAR_RAIO_PX && d2 < L.d2) L.d2 = d2;
    if (z >= RADAR_ALGO_DBZ && d2 <= RADAR_LONGE_PX * RADAR_LONGE_PX && d2 < L.d2Algo) L.d2Algo = d2;
  }
}

static uint32_t be32(const uint8_t* p) { return ((uint32_t)p[0] << 24) | (p[1] << 16) | (p[2] << 8) | p[3]; }

// Arquivo temporário: a imagem vai para o LittleFS durante o download (a conexão HTTPS ocupa
// a memória) e é apagada logo depois de lida. Assim o bloco de 32 KB do descompressor cabe.
static const char* ARQ = "/radar.png";

// Entrega os dados comprimidos dos pedaços IDAT, em sequência.
struct Fonte {
  File& f;
  uint32_t resta;  // bytes que faltam no IDAT atual
  bool fim;
};

static int idat_ler(Fonte& s, uint8_t* buf, int max) {
  int n = 0;
  while (n < max && !s.fim) {
    if (s.resta == 0) {
      uint8_t h[8];
      if (s.f.read(h, 8) != 8 || !memcmp(h + 4, "IEND", 4)) {
        s.fim = true;
        break;
      }
      uint32_t len = be32(h);
      if (memcmp(h + 4, "IDAT", 4) || len == 0) {  // outro pedaço: pula dados e CRC
        s.f.seek(s.f.position() + len + 4);
        continue;
      }
      s.resta = len;
    }
    int k = s.f.read(buf + n, min<uint32_t>(max - n, s.resta));
    if (k <= 0) {
      s.fim = true;
      break;
    }
    n += k;
    s.resta -= k;
    if (s.resta == 0) s.f.seek(s.f.position() + 4);  // CRC
  }
  return n;
}

static bool ler_png(File& f, Leitura& L) {
  static const uint8_t ASSINATURA[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
  const int W = 256, BPP = 4, LINHA = W * BPP, ENTRADA = 1024;
  const int ULTIMA = 128 + RAIO_MAX;
  // Assinatura + IHDR: 256x256, 8 bits, RGBA (6), sem entrelaçamento.
  uint8_t h[33];
  if (f.read(h, 33) != 33 || memcmp(h, ASSINATURA, 8) || memcmp(h + 12, "IHDR", 4) || be32(h + 16) != (uint32_t)W ||
      be32(h + 20) != 256 || h[24] != 8 || h[25] != 6 || h[28] != 0) {
    Serial.println("[radar] cabeçalho PNG inesperado");
    return false;
  }

  // O dicionário (32 KB) primeiro: é o que precisa do maior bloco livre. Se o descompressor
  // (~11 KB) vier antes, ele pode cair nesse bloco e não sobrar 32 KB seguidos.
  uint8_t* dic = (uint8_t*)malloc(TINFL_LZ_DICT_SIZE);
  tinfl_decompressor* dec = (tinfl_decompressor*)malloc(sizeof(tinfl_decompressor));
  uint8_t* mem = (uint8_t*)malloc(2 * (LINHA + 1) + ENTRADA);  // linha atual, anterior e entrada
  bool ok = false;
  if (!dec || !dic || !mem) {
    Serial.printf("[radar] sem memória (maior bloco %u)\n", ESP.getMaxAllocHeap());
  } else {
    uint8_t* atual = mem;
    uint8_t* ant = mem + LINHA + 1;
    uint8_t* inb = mem + 2 * (LINHA + 1);
    memset(ant, 0, LINHA + 1);
    tinfl_init(dec);
    Fonte fonte = {f, 0, false};
    size_t inN = 0, inPos = 0, ofs = 0;
    int y = 0, k = 0;  // linha e byte dentro da linha
    while (y <= ULTIMA) {
      if (inPos == inN && !fonte.fim) {
        inN = idat_ler(fonte, inb, ENTRADA);
        inPos = 0;
      }
      size_t nIn = inN - inPos, nOut = TINFL_LZ_DICT_SIZE - ofs;
      mz_uint32 fl = TINFL_FLAG_PARSE_ZLIB_HEADER | (fonte.fim ? 0 : TINFL_FLAG_HAS_MORE_INPUT);
      tinfl_status st = tinfl_decompress(dec, inb + inPos, &nIn, dic, dic + ofs, &nOut, fl);
      inPos += nIn;
      for (size_t i = 0; i < nOut && y <= ULTIMA; i++) {
        atual[k++] = dic[ofs + i];
        if (k < LINHA + 1) continue;
        // Desfaz o filtro da linha (PNG: None, Sub, Up, Average, Paeth).
        uint8_t ft = atual[0];
        uint8_t *c = atual + 1, *b = ant + 1;
        for (int x = 0; x < LINHA; x++) {
          int a = x >= BPP ? c[x - BPP] : 0, u = b[x], d = x >= BPP ? b[x - BPP] : 0;
          if (ft == 1) c[x] += a;
          else if (ft == 2) c[x] += u;
          else if (ft == 3) c[x] += (a + u) / 2;
          else if (ft == 4) {
            int p = a + u - d, pa = abs(p - a), pb = abs(p - u), pc = abs(p - d);
            c[x] += (pa <= pb && pa <= pc) ? a : (pb <= pc ? u : d);
          }
        }
        ler_linha(L, y, c);
        std::swap(atual, ant);
        k = 0;
        y++;
      }
      ofs = (ofs + nOut) & (TINFL_LZ_DICT_SIZE - 1);
      if (st == TINFL_STATUS_DONE || st < 0) {
        if (st < 0) Serial.printf("[radar] descompressão falhou (%d) na linha %d\n", (int)st, y);
        break;
      }
      if (st == TINFL_STATUS_NEEDS_MORE_INPUT && inPos == inN && fonte.fim) break;
    }
    ok = y > ULTIMA;
  }
  free(dec);
  free(dic);
  free(mem);
  return ok;
}

bool radar_ler(Radar& r) {
  // 1) Lista de quadros: o último de "past" é o mais novo.
  String host, caminho;
  uint32_t quadro = 0;
  JsonDocument filtro;
  filtro["host"] = true;
  filtro["radar"]["past"] = true;
  int http = https("GET", "https://api.rainviewer.com/public/weather-maps.json", ca_meteo(), nullptr, nullptr,
                   nullptr, [&](Stream& s, int) {
                     JsonDocument doc;
                     if (deserializeJson(doc, s, DeserializationOption::Filter(filtro))) return;
                     JsonArray past = doc["radar"]["past"];
                     if (past.size() == 0) return;
                     JsonObject u = past[past.size() - 1];
                     host = doc["host"] | "";
                     caminho = u["path"] | "";
                     quadro = u["time"] | 0;
                   });
  if (!quadro || !host.length() || !caminho.length()) {
    Serial.printf("[radar] lista falhou: HTTP %d\n", http);
    return false;
  }
  if (r.valido && quadro == r.quadro) {
    r.lidoMs = millis();
    Serial.println("[radar] mesmo quadro, nada novo");
    return true;
  }

  // 2) Imagem 256x256 centrada na casa (coordenada com 3 casas, ~100 m).
  String url = host + caminho + "/256/7/" + String(String(WEATHER_LAT).toFloat(), 3) + "/" +
               String(String(WEATHER_LON).toFloat(), 3) + "/2/0_0.png";
  int n = 0;
  http = https("GET", url.c_str(), ca_meteo(), nullptr, nullptr, nullptr, [&](Stream& s, int tam) {
    if (tam > RADAR_PNG_MAX) return;
    capas_liberar_espaco();
    File f = LittleFS.open(ARQ, "w");
    if (!f) return;
    uint8_t buf[512];
    uint32_t ultimo = millis();
    while (tam <= 0 || n < tam) {  // lê só o que já chegou
      int disp = s.available();
      if (disp <= 0) {
        if (millis() - ultimo > 8000) break;
        vTaskDelay(pdMS_TO_TICKS(2));
        continue;
      }
      int k = s.readBytes(buf, min(disp, (int)sizeof(buf)));
      if (k <= 0) break;
      ultimo = millis();
      n += k;
      if (n > RADAR_PNG_MAX) break;
      f.write(buf, k);
    }
    f.close();
  });
  if (n <= 0 || n > RADAR_PNG_MAX) {
    Serial.printf("[radar] imagem falhou: HTTP %d, %d bytes\n", http, n);
    LittleFS.remove(ARQ);
    return false;
  }

  // 3) Lê as linhas perto da casa.
  Leitura L = {-32, INT_MAX, INT_MAX};
  File f = LittleFS.open(ARQ, "r");
  bool ok = f && ler_png(f, L);
  if (f) f.close();
  LittleFS.remove(ARQ);
  if (!ok) {
    Serial.printf("[radar] PNG ilegível (%d bytes)\n", n);
    return false;
  }

  r.valido = true;
  r.quadro = quadro;
  r.lidoMs = millis();
  r.dbzCasa = L.dbzCasa;
  r.kmChuva = L.d2 == INT_MAX ? -1 : (int)lroundf(sqrtf((float)L.d2) * RADAR_KM_POR_PX);
  r.kmAlgo = L.d2Algo == INT_MAX ? -1 : (int)lroundf(sqrtf((float)L.d2Algo) * RADAR_KM_POR_PX);
  Serial.printf("[radar] quadro %lu: %d dBZ na casa, chuva mais perto %d km, fraca %d km\n", (unsigned long)quadro,
                r.dbzCasa, r.kmChuva, r.kmAlgo);
  return true;
}

bool radar_recente(const Radar& r) {
  if (!r.valido) return false;
  time_t agora = time(nullptr);
  if (agora > 1700000000) return (long)(agora - r.quadro) <= RADAR_VALIDADE_S;
  return millis() - r.lidoMs <= RADAR_VALIDADE_S * 1000UL;
}
