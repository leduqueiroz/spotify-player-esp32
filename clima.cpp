#include "clima.h"

#include <ArduinoJson.h>
#include <esp_random.h>

#include "radar.h"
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
    {0xEEE3D2, {0xF6CFA0, 0xF3EEE6, 0xD9DCE3}, false},  // parcialmente ensolarado
    {0xD6DFE8, {0xB6CBE4, 0xE6ECF2, 0x93B2D9}, false},  // garoa
};

static const char* NOMES[N_CLIMAS] = {"calor", "frio", "noite", "nublado", "chuva", "tempestade", "neblina", "vem chuva", "parcialmente ensolarado", "garoa"};

const Paleta& clima_paleta(Clima c) { return PALETAS[(int)c]; }
const char* clima_nome(Clima c) { return NOMES[(int)c]; }

Clima clima_classificar(int codigo, float t, bool dia, bool vemChuva, bool& soSol) {
  soSol = false;
  if (codigo >= 95 && codigo <= 99) return Clima::Tempestade;
  if (codigo >= 51 && codigo <= 57) return Clima::Garoa;
  if ((codigo >= 61 && codigo <= 67) || (codigo >= 80 && codigo <= 82)) return Clima::Chuva;
  if (vemChuva) return Clima::VemChuva;
  if (codigo == 45 || codigo == 48) return Clima::Neblina;
  if ((codigo >= 71 && codigo <= 77) || codigo == 85 || codigo == 86 || t < 15.f) return Clima::Frio;
  if (codigo == 2 && dia) return Clima::Parcial;  // sol com nuvens, quente ou não
  if (t > 30.f) return Clima::Calor;
  if (codigo == 3) return Clima::Nublado;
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

// Frases que falam de sol só entre SOL_INICIO_H e SOL_FIM_H. Sem relógio, nenhuma.
bool clima_hora_de_sol() {
  int h, m;
  return relogio(h, m) && h >= SOL_INICIO_H && h < SOL_FIM_H;
}

const Frase& clima_sortear_frase(Clima c, bool soSol) {
  static const Frase* ultima = nullptr;
  const Frase* lista;
  size_t n;
  bool semSol = !clima_hora_de_sol();
  if (soSol && !semSol) {
    lista = FRASES_SO_SOL;
    n = N(FRASES_SO_SOL);
  } else {
    if (soSol) c = Clima::Calor;  // céu limpo de dia mas já depois das 19h: frases de calor sem sol
    switch (c) {
      case Clima::Calor: lista = FRASES_CALOR; n = N(FRASES_CALOR); break;
      case Clima::Frio: lista = FRASES_FRIO; n = N(FRASES_FRIO); break;
      case Clima::Noite: lista = FRASES_NOITE; n = N(FRASES_NOITE); break;
      case Clima::Nublado:
        if (clima_eh_dia(true)) lista = FRASES_NUBLADO, n = N(FRASES_NUBLADO);
        else lista = FRASES_NUBLADO_NOITE, n = N(FRASES_NUBLADO_NOITE);
        break;
      case Clima::Chuva: lista = FRASES_CHUVA; n = N(FRASES_CHUVA); break;
      case Clima::Garoa: lista = FRASES_GAROA; n = N(FRASES_GAROA); break;
      case Clima::Tempestade: lista = FRASES_TEMPESTADE; n = N(FRASES_TEMPESTADE); break;
      case Clima::VemChuva: lista = FRASES_VEM_CHUVA; n = N(FRASES_VEM_CHUVA); break;
      case Clima::Parcial: lista = FRASES_PARCIAL; n = N(FRASES_PARCIAL); break;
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

// Modelos que votam. Todos cobrem o interior de SP. O UKMO saiu: previa trovoada o dia todo.
// Com 6, a maioria é 4 (CLIMA_MAIORIA); 3 a 3 não decide.
static const char* const MODELOS[] = {"best_match",   "ecmwf_ifs025",        "gfs_seamless",
                                      "icon_seamless", "jma_seamless", "meteofrance_seamless"};
#define N_MODELOS (int)(sizeof(MODELOS) / sizeof(MODELOS[0]))

static float mediana(float* v, int n) {
  for (int i = 1; i < n; i++)
    for (int j = i; j > 0 && v[j] < v[j - 1]; j--) std::swap(v[j], v[j - 1]);
  return (n % 2) ? v[n / 2] : (v[n / 2 - 1] + v[n / 2]) / 2;
}

bool clima_atualizar() {
  String url = String("https://api.open-meteo.com/v1/forecast?latitude=") + WEATHER_LAT + "&longitude=" + WEATHER_LON +
               "&current=is_day"
               "&minutely_15=temperature_2m,precipitation,cloud_cover,sunshine_duration,weather_code"
               "&past_minutely_15=1&forecast_minutely_15=4"
               "&hourly=precipitation_probability&forecast_hours=2&models=";
  for (int k = 0; k < N_MODELOS; k++) {
    if (k) url += ',';
    url += MODELOS[k];
  }
  url += "&timezone=America%2FSao_Paulo";

  static const char* const VARS[] = {"temperature_2m", "precipitation", "cloud_cover", "sunshine_duration",
                                     "weather_code"};
  char chave[48];
  JsonDocument filtro;
  filtro["current"]["time"] = true;
  filtro["current"]["is_day"] = true;
  filtro["minutely_15"]["time"] = true;
  filtro["hourly"]["time"] = true;
  for (int k = 0; k < N_MODELOS; k++) {
    for (const char* v : VARS) {
      snprintf(chave, sizeof(chave), "%s_%s", v, MODELOS[k]);
      filtro["minutely_15"][chave] = true;
    }
    snprintf(chave, sizeof(chave), "precipitation_probability_%s", MODELOS[k]);
    filtro["hourly"][chave] = true;
  }

  bool ok = false;
  float temp = 0, nuvens = 0, sol = -1;  // sol: fração do bloco com sol (0-1); -1 = sem dado
  int nModelos = 0, nChuva = 0, nTempest = 0, nNeblina = 0;
  bool dia = true;
  int chuvaEm = -1, chance = 0;
  int http = https("GET", url.c_str(), ca_meteo(), nullptr, nullptr, nullptr, [&](Stream& s, int) {
    JsonDocument doc;
    if (deserializeJson(doc, s, DeserializationOption::Filter(filtro))) return;
    dia = (doc["current"]["is_day"] | 1) != 0;
    int agoraMin = minuto_do_dia(doc["current"]["time"] | "");
    JsonObject m = doc["minutely_15"];
    JsonArray mt = m["time"];
    // Bloco de agora: o que termina no horário de "current". Chuva e sol de um
    // bloco são dos 15 min que terminam no horário dele.
    int agora = -1;
    for (size_t i = 0; i < mt.size(); i++)
      if (minuto_do_dia(mt[i] | "") == agoraMin) agora = (int)i;
    if (agora < 0) return;
    auto valor = [&](const char* var, int k, int i, float& out) {
      snprintf(chave, sizeof(chave), "%s_%s", var, MODELOS[k]);
      JsonVariant v = m[chave][i];
      if (v.isNull()) return false;
      out = v.as<float>();
      return true;
    };
    // Quantos modelos veem chuva no bloco i.
    auto chovendo = [&](int i) {
      int n = 0;
      float mm;
      for (int k = 0; k < N_MODELOS; k++)
        if (valor("precipitation", k, i, mm) && mm >= CLIMA_CHUVA_MIN_MM) n++;
      return n;
    };

    float temps[N_MODELOS], nuv[N_MODELOS], sols[N_MODELOS];
    int nt = 0, nn = 0, ns = 0;
    for (int k = 0; k < N_MODELOS; k++) {
      float v;
      if (valor("temperature_2m", k, agora, v)) temps[nt++] = v;
      if (valor("cloud_cover", k, agora, v)) nuv[nn++] = v;
      if (valor("sunshine_duration", k, agora, v)) sols[ns++] = v / 900.f;
      float mm, cod;
      // Um modelo conta como "chovendo" se prevê garoa, chuva ou trovoada
      // (código >= 51), mesmo com pouca água, ou se passa do mínimo em mm.
      bool temCod = valor("weather_code", k, agora, cod);
      bool molhado = (temCod && cod >= 51) ||
                     (valor("precipitation", k, agora, mm) && mm >= CLIMA_CHUVA_MIN_MM);
      if (molhado) nChuva++;
      if (temCod) {
        if (cod >= 95) nTempest++;
        if (cod == 45 || cod == 48) nNeblina++;
      }
    }
    if (nt == 0) return;
    nModelos = nt;
    temp = mediana(temps, nt);
    nuvens = nn ? mediana(nuv, nn) : 0;
    sol = ns ? mediana(sols, ns) : -1;

    // Vem chuva: primeiro bloco dos próximos 30 min em que a maioria vê chuva,
    // com chance média (dos modelos que mandam) suficiente naquela hora.
    if (nChuva < CLIMA_MAIORIA) {
      JsonObject h = doc["hourly"];
      JsonArray ht = h["time"];
      for (size_t i = agora + 1; i < mt.size(); i++) {
        int fim = minuto_do_dia(mt[i] | "");
        if (fim < 0) continue;
        int em = fim - 15 - agoraMin;
        if (em < -15) em += 24 * 60;  // virou o dia
        if (em > VEM_CHUVA_JANELA_MIN) break;
        if (chovendo((int)i) < CLIMA_MAIORIA) continue;
        int horaBloco = (fim - 15 + 24 * 60) % (24 * 60) / 60;
        int soma = 0, n = 0;
        for (size_t j = 0; j < ht.size(); j++) {
          if (minuto_do_dia(ht[j] | "") / 60 != horaBloco) continue;
          for (int k = 0; k < N_MODELOS; k++) {
            snprintf(chave, sizeof(chave), "precipitation_probability_%s", MODELOS[k]);
            JsonVariant p = h[chave][j];
            if (!p.isNull()) {
              soma += p.as<int>();
              n++;
            }
          }
          break;
        }
        int pct = n ? soma / n : 0;
        if (pct < VEM_CHUVA_CHANCE) continue;
        chuvaEm = em < 0 ? 0 : em;
        chance = pct;
        break;
      }
    }
    ok = true;
  });
  if (!ok) {
    Serial.printf("[clima] falhou: HTTP %d\n", http);
    return false;
  }

  // Radar: a cada 1 h; a cada 5 min (junto com o clima) se algum modelo vê garoa/chuva ou o radar viu chuva por perto.
  static Radar radar = {};
  static uint32_t radarMs = 0;
  static bool radarJa = false;
  bool radarPerto = radar_recente(radar) && (radar.dbzCasa >= RADAR_ALGO_DBZ || radar.kmChuva >= 0);
  uint32_t intervalo = (nChuva >= 1 || chuvaEm >= 0 || radarPerto) ? RADAR_RAPIDO_MS : RADAR_LENTO_MS;
  if (!radarJa || millis() - radarMs >= intervalo - 30000) {  // folga: o clima roda a cada 5 min
    radar_ler(radar);
    radarMs = millis();
    radarJa = true;
  }
  bool radarOk = radar_recente(radar);

  // Chovendo: radar forte na casa = sim; radar fraco = a maioria dos modelos decide;
  // radar sem nada = não. Sem radar recente, só os modelos.
  bool maioria = nChuva >= CLIMA_MAIORIA;
  bool radarForte = radarOk && radar.dbzCasa >= RADAR_CHUVA_DBZ;
  bool chovendo;
  if (!radarOk) chovendo = maioria;
  else if (radarForte) chovendo = true;
  else if (radar.dbzCasa >= RADAR_ALGO_DBZ) chovendo = maioria;
  else chovendo = false;
  int chuvaKm = -1;
  if (radarOk && !chovendo && radar.kmChuva >= 0) {  // chuva no radar por perto: vem chuva
    chuvaKm = radar.kmChuva;
    chuvaEm = RADAR_VEM_MIN;
    chance = 0;
  } else if (radarOk && !chovendo && radar.kmAlgo < 0) {  // modelos preveem chuva, mas o radar está limpo
    chuvaEm = -1;
    chance = 0;
  }

  // Código final.
  int codigo;
  if (chovendo) {  // trovoada: algum modelo vê trovão (com radar forte, se houver radar) ou radar muito forte
    bool trovao = nTempest >= 1 && (!radarOk || radarForte);
    // Radar na faixa do meio (RADAR_ALGO_DBZ..39) com a maioria dos modelos: garoa, não chuva forte.
    bool garoa = radarOk && !radarForte;
    codigo = (trovao || (radarOk && radar.dbzCasa >= RADAR_TEMPESTADE_DBZ)) ? 95 : (garoa ? 53 : 61);
  }
  else if (nNeblina >= CLIMA_MAIORIA) codigo = 45;
  else if (clima_eh_dia(dia) && sol >= 0) {
    // De dia vale o sol: nuvem alta e fina conta como nuvem, mas o sol passa.
    if (sol >= 2.f / 3) codigo = nuvens < CLIMA_NUVENS_POUCAS ? 1 : 2;
    else if (sol >= 1.f / 3) codigo = 2;
    else codigo = nuvens < CLIMA_NUVENS_POUCAS ? 1 : 3;  // fim de tarde: sol baixo mas céu limpo
  } else {
    codigo = nuvens >= CLIMA_NUVENS_FECHADO ? 3 : (nuvens >= CLIMA_NUVENS_POUCAS ? 2 : 1);
  }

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
    e.chuvaKm = chuvaKm;
    e.consultaMs = millis();
    e.versao++;
  }
  Serial.printf("[clima] %d modelos: %.1f°, nuvens %.0f%%, sol %.0f%%, chuva %d/%d, trovoada %d, próxima chuva %d min "
                "(%d%%), radar %s %d dBZ %d km (fraca %d km), %s -> código %d, %s%s\n",
                nModelos, temp, nuvens, sol * 100, nChuva, N_MODELOS, nTempest, chuvaEm, chance,
                radarOk ? "ok" : "velho", radar.dbzCasa, radar.kmChuva, radar.kmAlgo, dia ? "dia" : "noite", codigo, clima_nome(tipo), soSol ? " (só sol)" : "");
  return true;
}
