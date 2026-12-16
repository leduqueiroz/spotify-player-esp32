// Configuração geral do controle Spotify na CYD (ESP32-2432S028).
#pragma once
#include <Arduino.h>

// ---------- Pinos ----------
#define PIN_BACKLIGHT 21
#define TOUCH_CLK 25
#define TOUCH_MISO 39
#define TOUCH_MOSI 32
#define TOUCH_CS 33
#define TOUCH_IRQ 36

// Calibração do touch (conferida na Fase A)
#define TOUCH_X_MIN 200
#define TOUCH_X_MAX 3700
#define TOUCH_Y_MIN 240
#define TOUCH_Y_MAX 3800
#define TOUCH_Z_MIN 300  // ignora toques com pressão menor

// ---------- Tela ----------
#define TELA_W 320
#define TELA_H 240
#define FAIXA_H 24  // altura das faixas de desenho (320 x 24 x 2 bytes = 15 KB)

constexpr uint16_t rgb565(uint32_t rgb) {
  return (uint16_t)(((rgb >> 8) & 0xF800) | ((rgb >> 5) & 0x07E0) | ((rgb >> 3) & 0x001F));
}
constexpr uint16_t COR_TINTA = rgb565(0x151515);
constexpr uint16_t COR_BRANCO = 0xFFFF;
constexpr uint16_t COR_PRETO = 0x0000;

// Opacidades (0-255)
#define OP(pct) ((uint8_t)((pct) * 255 / 100))

// ---------- Tempos (ms) ----------
#define DESCANSO_MS (120UL * 1000)
#define PAUSA_LONGA_MS (2UL * 60 * 1000)  // pausado há 2 min: volta ao estado inicial
#define CLIMA_INTERVALO_MS (5UL * 60 * 1000)
// O clima é a votação de 6 modelos do Open-Meteo (ver MODELOS em clima.cpp).
#define CLIMA_MAIORIA 4           // modelos que precisam concordar para chover
#define CLIMA_CHUVA_MIN_MM 0.1f   // chuva no bloco de 15 min para um modelo contar como "chovendo"
#define CLIMA_NUVENS_POUCAS 50    // % de nuvens: abaixo disso, céu limpo
#define CLIMA_NUVENS_FECHADO 85   // % de nuvens: a partir disso, nublado (à noite ou sem dado de sol)
#define VEM_CHUVA_JANELA_MIN 30   // "vem chuva": olha a previsão até 30 min à frente
#define VEM_CHUVA_CHANCE 50       // % mínima de chance de chuva naquela hora
// Radar do RainViewer: confirma a chuva de verdade. Consulta a cada 1 h e, quando algum
// modelo vê garoa/chuva ou o radar vê chuva por perto, a cada 5 min (junto com o clima; a lista
// de quadros é pequena e a imagem só é baixada quando sai quadro novo, a cada 10 min).
#define RADAR_LENTO_MS (60UL * 60 * 1000)
#define RADAR_RAPIDO_MS (5UL * 60 * 1000)
#define RADAR_VALIDADE_S (25 * 60)  // quadro mais velho que isso não vale: volta aos modelos
// Faixas do radar na casa (14/12: chuva forte 41-54 dBZ; entre 27 e 34 houve seco e chuva):
//   >= RADAR_CHUVA_DBZ: chove.  RADAR_ALGO_DBZ..39: a maioria dos modelos decide.  abaixo: seco.
//   (35-37 dBZ na casa já deu seco: a chuva evaporava antes de chegar ao chão; 18-24 dBZ com
//   4 modelos vendo chuva deu só 1 min de garoa; 27 dBZ com 4 modelos foi chuva forte.)
// Tempestade: radar >= RADAR_CHUVA_DBZ com trovão em algum modelo, ou radar >= RADAR_TEMPESTADE_DBZ.
// O "vem chuva" olha chuva >= RADAR_VEM_DBZ dentro do raio.
#define RADAR_CHUVA_DBZ 40
#define RADAR_VEM_DBZ 35
#define RADAR_ALGO_DBZ 25
#define RADAR_TEMPESTADE_DBZ 45     // chuva forte (vermelho): tempestade mesmo sem trovão nos modelos
#define RADAR_RAIO_PX 9             // olha a chuva até ~10 km da casa (círculo)
// "Chuva em X min" que vem só dos modelos: some se o radar não vê nada >= RADAR_ALGO_DBZ
// num círculo de ~20 km (chuva que chega em 30 min já aparece no radar).
#define RADAR_LONGE_PX 18
#define RADAR_KM_POR_PX 1.13f       // zoom 7 na latitude de SP
#define RADAR_VEM_MIN 20            // chuva por perto vale como "vem chuva" por mais 20 min
#define RADAR_PNG_MAX 49152
#define POLL_RAPIDO_MS 3000
#define POLL_LENTO_MS 10000
#define BIBLIOTECA_VALIDADE_MS (5UL * 60 * 1000)
#define TOQUE_ESCURECE_MS 150
#define TOQUE_ESCURECE_ALFA OP(14)
#define HEAP_LOG_MS 30000

// ---------- Brilho (PWM no GPIO21) ----------
#define BRILHO_CANAL 0
#define BRILHO_FREQ 5000
#define BRILHO_BITS 8
#define BRILHO_NORMAL 255  // 100%
#define BRILHO_DESCANSO 153  // 60%
#define BRILHO_NOITE 64  // 25%
#define SOL_INICIO_H 7   // frases que falam de sol: só das 7h às 18h
#define SOL_FIM_H 18
#define NOITE_INICIO_H 23
#define NOITE_FIM_H 7

// ---------- Cache de capas (LittleFS, partição "No OTA" de 1,875 MB) ----------
// Só capas de playlists e álbuns vão para o cache; a da música tocando é baixada na hora.
// Antes e depois de cada gravação, apaga as mais antigas até sobrar essa folga livre
// (JPG temporário de até 400 KB + imagem do radar).
#define CACHE_FOLGA_BYTES (500UL * 1024)
// Ajustes pelo celular
#define AP_NOME "Spotify-CYD"
#define AP_SEM_WIFI_MS 30000            // sem Wi-Fi por 30 s: liga a rede própria
#define AJUSTES_SEGURAR_MS 3000         // segurar o dedo 3 s em qualquer tela abre os ajustes
#define AJUSTES_FECHAR_MS (5UL * 60 * 1000)
// Página (GitHub Pages) para onde o Spotify volta depois do login; ela repassa o código à placa.
// Precisa estar cadastrada em "Redirect URIs" no painel do app do Spotify.
#define SPOTIFY_REDIRECT_PAGINA "https://leduqueiroz.github.io/spotify-player-esp32/callback.html"
#define SPOTIFY_ESCOPOS                                                                          \
  "user-read-playback-state user-modify-playback-state user-read-currently-playing "           \
  "user-read-recently-played playlist-read-private playlist-read-collaborative user-library-read"

#define CACHE_DIR "/c"

// ---------- Horário ----------
#define FUSO_HORARIO "<-03>3"
#define NTP_1 "pool.ntp.org"
#define NTP_2 "time.google.com"
