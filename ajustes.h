// Ajustes pelo celular: rede própria "Spotify-CYD" quando não há Wi-Fi, página para escolher
// o Wi-Fi e login do Spotify por QR code. Tudo roda na tarefa de rede (núcleo 0).
#pragma once
#include <Arduino.h>

// Wi-Fi em uso: o salvo pela página (NVS) ou, se não houver, o do secrets.h.
void wifi_credenciais(String& ssid, String& senha);

void ajustes_ap_iniciar();  // liga a rede própria e a página (sem Wi-Fi)
void ajustes_ap_parar();
// Chamada a cada volta da tarefa de rede: liga/desliga a página conforme a tela de ajustes
// e atende os pedidos. Verdadeiro se o Wi-Fi deve ser reconectado (credenciais novas).
bool ajustes_trabalhar();
