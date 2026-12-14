// Gerência de telas: navegação, toque com realce, descanso e brilho.
#pragma once
#include "canvas.h"

enum class Tela : uint8_t { Clima, Inicio, Player, Ajustes };

struct TelaFuncs {
  void (*entrar)();
  void (*tick)(uint32_t agora);
  FuncDesenho desenhar;
  // Verdadeiro se (x, y) cai numa área de toque: preenche a área e a ação.
  bool (*toque)(int x, int y, Rect& area, int& acao);
  void (*executar)(int acao);
};

extern const TelaFuncs TELA_CLIMA, TELA_INICIO, TELA_PLAYER, TELA_AJUSTES;

void ui_iniciar();
void ui_loop();
void ui_ir(Tela t);
Tela ui_tela();

// Ações de reprodução: atualizam a interface na hora e enfileiram o comando.
void acao_tocar_pausar();
void acao_proxima();
void acao_anterior();
void acao_tocar_contexto(const char* uri, const char* nome, const char* capa);
void acao_aleatorio();

// Início → Player: mostra a playlist/álbum escolhido com o play pronto (só toca ao apertar play).
void player_selecionar(const char* uri, const char* nome, const char* capa);
void player_cancelar_selecao();

void fmt_tempo(uint32_t ms, char* out, size_t n);

// Estatística de desenho (para o log de memória).
void ui_registrar_quadro(uint32_t ms);
void ui_estatisticas(uint32_t& quadros, uint32_t& mediaMs, uint32_t& maxMs);
