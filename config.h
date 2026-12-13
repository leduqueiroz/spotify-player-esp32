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
#define CLIMA_INTERVALO_MS (30UL * 60 * 1000)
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
#define NOITE_INICIO_H 23
#define NOITE_FIM_H 7

// ---------- Cache de capas (LittleFS, partição "No OTA" de 1,875 MB) ----------
#define CACHE_MAX_BYTES (1600UL * 1024)
#define CACHE_DIR "/c"

// ---------- Horário ----------
#define FUSO_HORARIO "<-03>3"
#define NTP_1 "pool.ntp.org"
#define NTP_2 "time.google.com"
