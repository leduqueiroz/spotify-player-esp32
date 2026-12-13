// Spotify Web API: token, estado do player, comandos e biblioteca do Início.
// Tudo aqui roda na tarefa de rede (núcleo 0).
#pragma once
#include <Arduino.h>

#include "estado.h"

void spotify_iniciar();  // lê o refresh token (NVS ou secrets.h)
bool spotify_token_garantir();
int spotify_poll();  // código HTTP, ou < 0 se falhou
void spotify_comando(const Comando& c);
uint32_t spotify_bloqueado_ms();  // > 0 enquanto respeita um Retry-After
bool spotify_biblioteca_pendente();
void spotify_carregar_biblioteca();
