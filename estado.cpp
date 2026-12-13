#include "estado.h"

#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>

#include "config.h"

Estado g_estado;
static SemaphoreHandle_t s_mutex;
static QueueHandle_t s_fila;

void estado_iniciar() {
  memset(&g_estado, 0, sizeof(g_estado));
  s_mutex = xSemaphoreCreateMutex();
  s_fila = xQueueCreate(8, sizeof(Comando));
}

Trava::Trava() { xSemaphoreTake(s_mutex, portMAX_DELAY); }
Trava::~Trava() { xSemaphoreGive(s_mutex); }

bool comando_enviar(const Comando& c) { return xQueueSend(s_fila, &c, 0) == pdTRUE; }

bool comando_receber(Comando& c, uint32_t esperaMs) {
  return xQueueReceive(s_fila, &c, pdMS_TO_TICKS(esperaMs)) == pdTRUE;
}

uint32_t player_progresso(const PlayerEstado& p, uint32_t agora) {
  uint32_t ms = p.progressoMs;
  if (p.tocando) ms += agora - p.lidoEm;
  if (p.faixa.duracaoMs && ms > p.faixa.duracaoMs) ms = p.faixa.duracaoMs;
  return ms;
}

bool player_tem_musica(const PlayerEstado& p, uint32_t agora) {
  if (!p.temFaixa) return false;
  if (!p.tocando && agora - p.pausadoDesde > PAUSA_LONGA_MS) return false;
  return true;
}

bool player_ocupado(const PlayerEstado& p, uint32_t agora) { return p.ocupado && agora - p.ocupadoEm < 6000; }
