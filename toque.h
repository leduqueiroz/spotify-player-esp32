// Touch XPT2046 com debounce.
#pragma once
#include <Arduino.h>

void toque_iniciar();
// Verdadeiro uma vez a cada toque novo (já estabilizado), com a posição em pixels.
bool toque_novo(int& x, int& y);
