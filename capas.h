// Capas em RAM (RGB565), uma por "vaga". Os buffers são alocados uma vez no
// início para não fragmentar a memória. A interface pede; a tarefa de rede
// busca no cache do LittleFS ou baixa, decodifica e redimensiona.
#pragma once
#include <Arduino.h>

enum {
  CAPA_PLAYER = 0,  // 120 px (da imagem de ~300 px)
  CAPA_DESCANSO = 1,  // 44 px (da imagem de 64 px)
  CAPA_GRADE0 = 2,  // 8 vagas de 64 px para a grade do Início
  N_CAPAS = 10
};

void capas_iniciar();  // interface, no setup()
bool capas_iniciar_fs();  // tarefa de rede
void capas_liberar_espaco();  // apaga capas antigas até sobrar CACHE_FOLGA_BYTES
int capas_lado(int vaga);
// Pede a capa da URL na vaga (URL vazia = sem capa).
void capas_pedir(int vaga, const char* url);
struct Canvas;
// Desenha a capa da vaga com cantos arredondados. Falso se ainda não está pronta.
bool capas_desenhar(Canvas& c, int vaga, int x, int y, float raio);
bool capas_pronta(int vaga);
// "geracao" muda sempre que a vaga recebe outra capa.
uint32_t capas_geracao(int vaga);
// Diagnóstico: manda os pixels da vaga pela serial em hexadecimal.
void capas_despejar(int vaga);
// Tarefa de rede: atende uma vaga pendente. Verdadeiro se fez algo.
bool capas_trabalhar();
