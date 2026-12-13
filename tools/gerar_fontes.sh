#!/bin/sh
# Regera as fontes suaves (.vlw em PROGMEM) em src/fontes/.
# Uso: sh tools/gerar_fontes.sh   (a partir da pasta do projeto)
set -e
cd "$(dirname "$0")/.."
OUT=src/fontes
mkdir -p "$OUT"
R=tools/fonts/poppins/Poppins-Regular.ttf
M=tools/fonts/poppins/Poppins-Medium.ttf

gen() { swift tools/fontgen.swift "$1" "$2" "$3" "$4" "$OUT/$5"; }

gen "$R" 11 full  POPPINS_R11 poppins_r11.h
gen "$R" 12 full  POPPINS_R12 poppins_r12.h
gen "$R" 13 full  POPPINS_R13 poppins_r13.h
gen "$M" 11 full  POPPINS_M11 poppins_m11.h
gen "$M" 13 full  POPPINS_M13 poppins_m13.h
gen "$M" 15 full  POPPINS_M15 poppins_m15.h
gen "$M" 20 full  POPPINS_M20 poppins_m20.h
gen "$M" 22 full  POPPINS_M22 poppins_m22.h
gen "$M" 30 full  POPPINS_M30 poppins_m30.h
gen "$M" 40 clock POPPINS_M40 poppins_m40.h
