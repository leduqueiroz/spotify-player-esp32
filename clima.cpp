#include "clima.h"

#include <ArduinoJson.h>
#include <esp_random.h>

#include "rede.h"
#include "secrets.h"

static const Paleta PALETAS[N_CLIMAS] = {
    {0xFFDCC4, {0xFF9A6B, 0xFFCF8F, 0xFF8FAE}, false},  // calor
    {0xCFE6F5, {0x9CCBF0, 0xE3F2FB, 0x6FA8E0}, false},  // frio
    {0x3C3489, {0x534AB7, 0x7F77DD, 0x26215C}, true},  // noite
    {0xE4E6EB, {0xD7DAE2, 0xEEF0F3, 0xC3C8D3}, false},  // nublado
    {0xC9D6E3, {0x9FC0E8, 0xDCE5EE, 0x6F9BD6}, false},  // chuva
    {0x444963, {0x5A607A, 0x8A90A8, 0x2E3246}, true},  // tempestade
    {0xEAE8E3, {0xE2DFD8, 0xF4F3EF, 0xCFCBC2}, false},  // neblina
    {0xD3DBE4, {0xB4C6DA, 0xE6ECF2, 0x8FA9C6}, false},  // vem chuva
};

static const char* NOMES[N_CLIMAS] = {"calor", "frio", "noite", "nublado", "chuva", "tempestade", "neblina", "vem chuva"};

const Paleta& clima_paleta(Clima c) { return PALETAS[(int)c]; }
const char* clima_nome(Clima c) { return NOMES[(int)c]; }

Clima clima_classificar(int codigo, float t, bool dia, bool vemChuva, bool& soSol) {
  soSol = false;
  if (codigo >= 95 && codigo <= 99) return Clima::Tempestade;
  if ((codigo >= 51 && codigo <= 67) || (codigo >= 80 && codigo <= 82)) return Clima::Chuva;
  if (vemChuva) return Clima::VemChuva;
  if (codigo == 45 || codigo == 48) return Clima::Neblina;
  if ((codigo >= 71 && codigo <= 77) || codigo == 85 || codigo == 86 || t < 15.f) return Clima::Frio;
  if (t > 30.f) return Clima::Calor;
  if (codigo == 2 || codigo == 3) return Clima::Nublado;
  if (!dia) return Clima::Noite;
  soSol = true;
  return Clima::Calor;
}

int clima_chuva_em_min(const ClimaEstado& e, uint32_t agora) {
  if (!e.valido || e.chuvaEmMin < 0) return -1;
  int passou = (int)((agora - e.consultaMs) / 60000UL);
  int resta = e.chuvaEmMin - passou;
  if (resta < -30) return -1;  // previsão velha: a próxima consulta decide
  return resta < 0 ? 0 : resta;
}

#define N(a) (sizeof(a) / sizeof(a[0]))

// Frase que fala de sol: tem a palavra "sol" ou "solar" (não conta "solta").
static bool palavra_sol(const char* t) {
  for (const char* p = t; (p = strcasestr(p, "sol")) != nullptr; p += 3) {
    bool inicio = (p == t) || !isalpha((unsigned char)p[-1]);
    const char* q = p + 3;
    if (!strncasecmp(q, "ar", 2)) q += 2;
    if (inicio && !isalpha((unsigned char)*q)) return true;
  }
  return false;
}

static bool fala_de_sol(const Frase& f) { return palavra_sol(f.l1) || palavra_sol(f.l2) || palavra_sol(f.legenda); }

bool clima_eh_dia(bool diaApi) {
  int h, m;
  if (!relogio(h, m)) return diaApi;
  return h >= 6 && h < 19;
}

// Frases de sol só de dia (6h-19h).
static bool hora_de_sol() { return clima_eh_dia(true); }

const Frase& clima_sortear_frase(Clima c, bool soSol) {
  static const Frase* ultima = nullptr;
  const Frase* lista;
  size_t n;
  bool semSol = !hora_de_sol();
  if (soSol && !semSol) {
    lista = FRASES_SO_SOL;
    n = N(FRASES_SO_SOL);
  } else {
    if (soSol) c = Clima::Calor;  // céu limpo de dia mas já depois das 19h: frases de calor sem sol
    switch (c) {
      case Clima::Calor: lista = FRASES_CALOR; n = N(FRASES_CALOR); break;
      case Clima::Frio: lista = FRASES_FRIO; n = N(FRASES_FRIO); break;
      case Clima::Noite: lista = FRASES_NOITE; n = N(FRASES_NOITE); break;
      case Clima::Nublado: lista = FRASES_NUBLADO; n = N(FRASES_NUBLADO); break;
      case Clima::Chuva: lista = FRASES_CHUVA; n = N(FRASES_CHUVA); break;
      case Clima::Tempestade: lista = FRASES_TEMPESTADE; n = N(FRASES_TEMPESTADE); break;
      case Clima::VemChuva: lista = FRASES_VEM_CHUVA; n = N(FRASES_VEM_CHUVA); break;
      default: lista = FRASES_NEBLINA; n = N(FRASES_NEBLINA); break;
    }
  }
  // Candidatas: sem sol fora do horário, e sem repetir a última (se houver outra opção).
  const Frase* cand[16];
  size_t nc = 0;
  for (size_t i = 0; i < n && nc < 16; i++) {
    if (semSol && fala_de_sol(lista[i])) continue;
    cand[nc++] = &lista[i];
  }
  if (nc == 0) {  // todas falam de sol: melhor alguma do que nenhuma
    for (size_t i = 0; i < n && nc < 16; i++) cand[nc++] = &lista[i];
  }
  if (nc > 1) {
    size_t k = 0;
    for (size_t i = 0; i < nc; i++)
      if (cand[i] != ultima) cand[k++] = cand[i];
    if (k) nc = k;
  }
  ultima = cand[esp_random() % nc];
  return *ultima;
}

// "2026-12-14T15:30" -> 930. -1 se não der para ler.
static int minuto_do_dia(const char* iso) {
  const char* t = strchr(iso, 'T');
  if (!t || strlen(t) < 6) return -1;
  int h = atoi(t + 1), m = atoi(t + 4);
  return h * 60 + m;
}

bool clima_atualizar() {
  String url = String("https://api.open-meteo.com/v1/forecast?latitude=") + WEATHER_LAT + "&longitude=" + WEATHER_LON +
               "&current=temperature_2m,weather_code,is_day,precipitation,cloud_cover"
               "&minutely_15=precipitation&forecast_minutely_15=6&hourly=precipitation_probability&forecast_hours=3"
               "&timezone=America%2FSao_Paulo";
  JsonDocument filtro;
  filtro["current"]["temperature_2m"] = true;
  filtro["current"]["weather_code"] = true;
  filtro["current"]["is_day"] = true;
  filtro["current"]["precipitation"] = true;
  filtro["current"]["cloud_cover"] = true;
  filtro["current"]["time"] = true;
  filtro["minutely_15"]["time"] = true;
  filtro["minutely_15"]["precipitation"] = true;
  filtro["hourly"]["time"] = true;
  filtro["hourly"]["precipitation_probability"] = true;
  bool ok = false;
  float temp = 0;
  int codigo = 0;
  bool dia = true;
  float chuva = 0;
  int nuvens = 0;
  int chuvaEm = -1, chance = 0;
  int http = https("GET", url.c_str(), ca_meteo(), nullptr, nullptr, nullptr, [&](Stream& s, int) {
    JsonDocument doc;
    if (deserializeJson(doc, s, DeserializationOption::Filter(filtro))) return;
    JsonObject c = doc["current"];
    if (c["temperature_2m"].isNull() || c["weather_code"].isNull()) return;
    temp = c["temperature_2m"];
    codigo = c["weather_code"];
    dia = (c["is_day"] | 1) != 0;
    chuva = c["precipitation"] | 0.0f;
    nuvens = c["cloud_cover"] | 0;
    // Próxima chuva: primeiro bloco de 15 min, dentro da janela, com chuva e chance suficientes.
    // O valor de um bloco é a chuva dos 15 min que terminam no horário dele.
    int agoraMin = minuto_do_dia(c["time"] | "");
    JsonArray mt = doc["minutely_15"]["time"], mp = doc["minutely_15"]["precipitation"];
    JsonArray ht = doc["hourly"]["time"], hp = doc["hourly"]["precipitation_probability"];
    for (size_t i = 0; agoraMin >= 0 && i < mt.size() && i < mp.size(); i++) {
      const char* quando = mt[i] | "";
      int fim = minuto_do_dia(quando);
      if (fim < 0) continue;
      int em = fim - 15 - agoraMin;
      if (em < -15) em += 24 * 60;  // virou o dia
      if (em > VEM_CHUVA_JANELA_MIN) break;
      if ((mp[i] | 0.0f) < VEM_CHUVA_MIN_MM) continue;
      int horaBloco = (fim - 15 + 24 * 60) % (24 * 60) / 60;
      int pct = 0;  // chance da hora em que o bloco começa
      for (size_t j = 0; j < ht.size() && j < hp.size(); j++) {
        if (minuto_do_dia(ht[j] | "") / 60 == horaBloco) {
          pct = hp[j] | 0;
          break;
        }
      }
      if (pct < VEM_CHUVA_CHANCE) continue;
      chuvaEm = em < 0 ? 0 : em;
      chance = pct;
      break;
    }
    ok = true;
  });
  if (!ok) {
    Serial.printf("[clima] falhou: HTTP %d\n", http);
    return false;
  }
  // O código vem do modelo e marca trovoada só pelo risco. Sem chuva de
  // verdade nos últimos 15 min, decide pelas nuvens.
  int codigoApi = codigo;
  bool molhado = (codigo >= 51 && codigo <= 67) || (codigo >= 80 && codigo <= 82) || (codigo >= 95 && codigo <= 99);
  if (molhado && chuva < CLIMA_CHUVA_MIN_MM) codigo = nuvens >= CLIMA_NUVENS_NUBLADO ? 3 : 1;
  bool soSol;
  Clima tipo = clima_classificar(codigo, temp, clima_eh_dia(dia), chuvaEm >= 0, soSol);
  {
    Trava t;
    ClimaEstado& e = g_estado.clima;
    e.valido = true;
    e.temperatura = temp;
    e.codigo = codigo;
    e.dia = dia;
    e.tipo = tipo;
    e.soSol = soSol;
    e.chuvaEmMin = chuvaEm;
    e.chuvaChance = chance;
    e.consultaMs = millis();
    e.versao++;
  }
  Serial.printf("[clima] %.1f°, código %d (api %d), chuva %.2f mm, nuvens %d%%, próxima chuva %d min (%d%%), %s -> %s%s\n",
                temp, codigo, codigoApi, chuva, nuvens, chuvaEm, chance, dia ? "dia" : "noite", clima_nome(tipo),
                soSol ? " (só sol)" : "");
  return true;
}
