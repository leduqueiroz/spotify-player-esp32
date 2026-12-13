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
};

static const char* NOMES[N_CLIMAS] = {"calor", "frio", "noite", "nublado", "chuva", "tempestade", "neblina"};

const Paleta& clima_paleta(Clima c) { return PALETAS[(int)c]; }
const char* clima_nome(Clima c) { return NOMES[(int)c]; }

Clima clima_classificar(int codigo, float t, bool dia, bool& soSol) {
  soSol = false;
  if (codigo >= 95 && codigo <= 99) return Clima::Tempestade;
  if ((codigo >= 51 && codigo <= 67) || (codigo >= 80 && codigo <= 82)) return Clima::Chuva;
  if (codigo == 45 || codigo == 48) return Clima::Neblina;
  if ((codigo >= 71 && codigo <= 77) || codigo == 85 || codigo == 86 || t < 15.f) return Clima::Frio;
  if (t > 30.f) return Clima::Calor;
  if (codigo == 2 || codigo == 3) return Clima::Nublado;
  if (!dia) return Clima::Noite;
  soSol = true;
  return Clima::Calor;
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

bool clima_atualizar() {
  String url = String("https://api.open-meteo.com/v1/forecast?latitude=") + WEATHER_LAT + "&longitude=" + WEATHER_LON +
               "&current=temperature_2m,weather_code,is_day&timezone=America%2FSao_Paulo";
  JsonDocument filtro;
  filtro["current"]["temperature_2m"] = true;
  filtro["current"]["weather_code"] = true;
  filtro["current"]["is_day"] = true;
  bool ok = false;
  float temp = 0;
  int codigo = 0;
  bool dia = true;
  int http = https("GET", url.c_str(), ca_meteo(), nullptr, nullptr, nullptr, [&](Stream& s, int) {
    JsonDocument doc;
    if (deserializeJson(doc, s, DeserializationOption::Filter(filtro))) return;
    JsonObject c = doc["current"];
    if (c["temperature_2m"].isNull() || c["weather_code"].isNull()) return;
    temp = c["temperature_2m"];
    codigo = c["weather_code"];
    dia = (c["is_day"] | 1) != 0;
    ok = true;
  });
  if (!ok) {
    Serial.printf("[clima] falhou: HTTP %d\n", http);
    return false;
  }
  bool soSol;
  Clima tipo = clima_classificar(codigo, temp, clima_eh_dia(dia), soSol);
  {
    Trava t;
    ClimaEstado& e = g_estado.clima;
    e.valido = true;
    e.temperatura = temp;
    e.codigo = codigo;
    e.dia = dia;
    e.tipo = tipo;
    e.soSol = soSol;
    e.versao++;
  }
  Serial.printf("[clima] %.1f°, código %d, %s -> %s%s\n", temp, codigo, dia ? "dia" : "noite", clima_nome(tipo),
                soSol ? " (só sol)" : "");
  return true;
}
