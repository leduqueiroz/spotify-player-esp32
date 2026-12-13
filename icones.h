// Ícones desenhados com formas antialiased (sem bitmaps).
#pragma once
#include "canvas.h"
#include "estado.h"

// Ícones de interface: (x, y) = canto superior esquerdo de uma caixa de "lado" px.
void icone_casa(Canvas& c, float x, float y, float lado, uint16_t cor, uint8_t a = 255);
void icone_aleatorio(Canvas& c, float x, float y, float lado, uint16_t cor, uint8_t a = 255);
void icone_lista(Canvas& c, float x, float y, float lado, uint16_t cor, uint8_t a = 255);
void icone_seta_esq(Canvas& c, float x, float y, float lado, uint16_t cor, uint8_t a = 255);
void icone_seta_dir(Canvas& c, float x, float y, float lado, uint16_t cor, uint8_t a = 255);
void icone_play(Canvas& c, float x, float y, float lado, uint16_t cor, uint8_t a = 255);
void icone_pause(Canvas& c, float x, float y, float lado, uint16_t cor, uint8_t a = 255);
void icone_voltar(Canvas& c, float x, float y, float lado, uint16_t cor, uint8_t a = 255);
void icone_pular(Canvas& c, float x, float y, float lado, uint16_t cor, uint8_t a = 255);

// Botão redondo de tocar/pausar com centro (cx, cy) e diâmetro d.
void botao_play_pause(Canvas& c, float cx, float cy, float d, bool tocando, uint16_t corCirculo, uint16_t corIcone,
                      uint8_t a = 255);

// Ícone animado do clima, centrado em (cx, cy), caixa de 52 px, traço de 2 px.
void icone_clima(Canvas& c, Clima tipo, float cx, float cy, uint16_t cor, uint32_t ms);
