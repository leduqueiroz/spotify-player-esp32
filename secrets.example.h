// Modelo de credenciais. Copie para secrets.h (que fica fora do git) e preencha.
// WIFI_* e WEATHER_* você preenche à mão.
// SPOTIFY_* são gravados por: python3 tools/get_refresh_token.py
#pragma once

#define WIFI_SSID ""  // opcional: vazio = escolher pelo celular (rede Spotify-CYD)
#define WIFI_PASS ""

#define SPOTIFY_CLIENT_ID ""
#define SPOTIFY_CLIENT_SECRET ""
#define SPOTIFY_REFRESH_TOKEN ""

// Coordenadas decimais, com ponto (ex.: São Paulo = -23.55, -46.63)
#define WEATHER_LAT "-23.55"
#define WEATHER_LON "-46.63"
