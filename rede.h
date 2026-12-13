// Tarefa de rede no núcleo 0: Wi-Fi, horário, clima, Spotify e capas.
// Recebe comandos pela fila (estado.h) e publica resultados em g_estado.
#pragma once
#include <Arduino.h>

#include <functional>

#include "config.h"

void rede_iniciar();

// Hora local; falso se ainda não foi acertada.
bool relogio(int& h, int& m);

// Autoridades raiz embutidas (certs.h).
const char* ca_accounts();
const char* ca_api();
const char* ca_meteo();

// HTTPS com verificação de certificado, HTTP/1.0 (sem chunked) para ler em streaming.
// "leitor" só é chamado com respostas 2xx. Devolve o código HTTP ou < 0 se a conexão falhar.
typedef std::function<void(Stream&, int tamanho)> Leitor;
int https(const char* metodo, const char* url, const char* ca, const char* auth, const char* corpo,
          const char* tipoCorpo, Leitor leitor, uint32_t* retryAfterS = nullptr);
// Baixa uma capa para o LittleFS por HTTP simples (imagens públicas, sem credencial:
// o HTTPS dos CDNs de imagem custa ~10 s de handshake no ESP32). Falso se falhar.
bool baixar_imagem(const char* url, const char* caminho, size_t maxBytes);

// API do Spotify numa conexão HTTPS persistente (HTTP/1.1 keep-alive): o handshake
// (~1,8 s) acontece uma vez e as chamadas seguintes levam ~0,1-0,3 s.
int api_spotify(const char* metodo, const char* caminho, const char* auth, const char* corpo, Leitor leitor,
                uint32_t* retryAfterS = nullptr);
void api_spotify_fechar();
