// Controle de Spotify com clima na ESP32-2432S028 (CYD).
//  - núcleo 0: tarefa de rede (rede.cpp): Wi-Fi, horário, clima, Spotify, capas
//  - núcleo 1: loop(): toque, desenho e animação (ui*.cpp)
#include "canvas.h"
#include "capas.h"
#include "config.h"
#include "estado.h"
#include "fontes.h"
#include "rede.h"
#include "toque.h"
#include "ui.h"

void setup() {
  Serial.begin(115200);
  delay(100);
  Serial.println();
  Serial.println("[boot] spotify_cyd");
  estado_iniciar();
  fontes_iniciar();
  capas_iniciar();
  tela_iniciar();
  toque_iniciar();
  ui_iniciar();  // já mostra a tela de clima com "Conectando…"
  rede_iniciar();
  Serial.printf("[mem] livre=%u maior_bloco=%u\n", ESP.getFreeHeap(), ESP.getMaxAllocHeap());
}

void loop() {
  ui_loop();

  // Diagnóstico pela serial: "d" manda os pixels da capa do Player e da 1ª da grade.
  if (Serial.available() && Serial.read() == 'd') {
    capas_despejar(CAPA_PLAYER);
    capas_despejar(CAPA_GRADE0);
  }

  static uint32_t ultimoLog = 0;
  uint32_t agora = millis();
  if (agora - ultimoLog >= HEAP_LOG_MS) {
    ultimoLog = agora;
    uint32_t q, med, mx;
    ui_estatisticas(q, med, mx);
    Serial.printf("[mem] t=%lus livre=%u maior_bloco=%u minimo=%u | quadros=%u media=%ums max=%ums\n",
                  (unsigned long)(agora / 1000), ESP.getFreeHeap(), ESP.getMaxAllocHeap(), ESP.getMinFreeHeap(),
                  (unsigned)q, (unsigned)med, (unsigned)mx);
  }
  delay(1);
}
