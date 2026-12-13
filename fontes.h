// Fontes suaves Poppins no formato .vlw da TFT_eSPI, lidas direto do flash.
#pragma once
#include <Arduino.h>
#include "canvas.h"

struct Fonte {
  const uint8_t* dados;
  uint16_t n;
  uint8_t tamanho;
  int8_t subida;  // distância do topo da caixa de texto até a linha de base
  uint32_t* offs;  // deslocamento de cada bitmap (calculado uma vez)
};

extern Fonte F_R11, F_R12, F_R13, F_M11, F_M13, F_M15, F_M20, F_M22, F_M30, F_M40;

void fontes_iniciar();

uint32_t utf8_proximo(const char*& p);
int texto_largura(const Fonte& f, const char* s);
// (x, y) = canto superior esquerdo da caixa de texto. Devolve o x final.
int texto(Canvas& c, const Fonte& f, int x, int y, const char* s, uint16_t cor, uint8_t opac = 255);
int texto_direita(Canvas& c, const Fonte& f, int xDir, int y, const char* s, uint16_t cor, uint8_t opac = 255);
int texto_centro(Canvas& c, const Fonte& f, int xc, int y, const char* s, uint16_t cor, uint8_t opac = 255);
// Corta com "…" para caber em larguraMax.
void texto_cortar(const Fonte& f, const char* s, int larguraMax, char* out, size_t tam);
