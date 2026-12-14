// Spotify Web API: token, estado do player, comandos e biblioteca do Início.
// Tudo aqui roda na tarefa de rede (núcleo 0).
#pragma once
#include <Arduino.h>

#include "estado.h"

void spotify_iniciar();  // lê o refresh token (NVS ou secrets.h)
// Login pelo celular: troca o código devolvido pelo Spotify por tokens e passa a usar a conta.
// Devolve o nome da conta em "nome" (ou o erro).
// Esquece Wi-Fi e conta (inclusive o token do secrets.h). Reinicie depois.
void spotify_apagar_tudo();
bool spotify_trocar_conta(const char* codigo, char* nome, size_t n);
bool spotify_token_garantir();
int spotify_poll();  // código HTTP, ou < 0 se falhou
void spotify_comando(const Comando& c);
uint32_t spotify_bloqueado_ms();  // > 0 enquanto respeita um Retry-After
bool spotify_biblioteca_pendente();
void spotify_carregar_biblioteca();
