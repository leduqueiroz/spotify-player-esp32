// Radar de chuva do RainViewer (rainviewer.com): o que está chovendo de verdade agora,
// atualizado a cada 10 min. Complementa os modelos da Open-Meteo, que não veem pancadas
// que se formam em minutos. Uso pessoal; crédito: "Weather data by RainViewer".
#pragma once
#include <Arduino.h>

struct Radar {
  bool valido;
  uint32_t quadro;  // hora do quadro de radar (unix)
  uint32_t lidoMs;  // millis() da leitura
  int dbzCasa;      // refletividade no pixel da casa (~1 km); -32 = nada
  int kmChuva;      // distância da chuva mais próxima (>= RADAR_VEM_DBZ) até RADAR_RAIO_PX; -1 = nenhuma
  int kmAlgo;       // distância da chuva mais próxima (>= RADAR_ALGO_DBZ) até RADAR_LONGE_PX; -1 = nenhuma
};

// Lê o quadro mais novo. Se for o mesmo da última leitura, só atualiza lidoMs. Falso se falhar.
bool radar_ler(Radar& r);
// O quadro tem no máximo RADAR_VALIDADE_S (pelo relógio; sem relógio, pela hora da leitura).
bool radar_recente(const Radar& r);
