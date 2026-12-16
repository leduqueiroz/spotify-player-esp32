// Clima: classificação pelo código da Open-Meteo, paletas e frases.
#pragma once
#include <Arduino.h>

#include "estado.h"
#include "frases.h"

struct Paleta {
  uint32_t base;
  uint32_t mancha[3];
  bool textoBranco;
};

const Paleta& clima_paleta(Clima c);
const char* clima_nome(Clima c);
// vemChuva: há chuva prevista para a próxima hora (só vale se não estiver chovendo agora).
Clima clima_classificar(int codigo, float temperatura, bool dia, bool vemChuva, bool& soSol);
// Minutos que faltam para a chuva prevista, contando o tempo desde a consulta. -1 = nenhuma.
int clima_chuva_em_min(const ClimaEstado& e, uint32_t agora);
// Dia = das 6h às 19h pelo relógio (sem relógio: usa o is_day da Open-Meteo).
bool clima_eh_dia(bool diaApi);
bool clima_hora_de_sol();  // pode sortear frase que fala de sol agora?
// Sorteia uma frase do clima, sem repetir a última mostrada.
const Frase& clima_sortear_frase(Clima c, bool soSol);
// Tarefa de rede: busca o clima atual na Open-Meteo e publica em g_estado.
bool clima_atualizar();
