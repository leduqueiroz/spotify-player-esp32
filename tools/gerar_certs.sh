#!/bin/sh
# Gera certs.h com as autoridades raiz de cada grupo de hosts, tiradas do
# repositório de raízes do macOS, e confere cada host com openssl.
# Uso: sh tools/gerar_certs.sh   (a partir da pasta do projeto)
set -e
cd "$(dirname "$0")/.."
KC=/System/Library/Keychains/SystemRootCertificates.keychain
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT

raiz() {  # raiz "<CN para busca>" "<trecho exato do subject>"
  security find-certificate -a -c "$1" -p "$KC" > "$TMP/busca.pem"
  awk -v d="$TMP/c_" '/BEGIN CERT/{n++} {print > (d n ".pem")}' "$TMP/busca.pem"
  achou=0
  for f in "$TMP"/c_*.pem; do
    if openssl x509 -in "$f" -noout -subject | grep -qF "$2"; then cat "$f"; achou=1; fi
  done
  rm -f "$TMP"/c_*.pem
  [ $achou = 1 ] || { echo "raiz não encontrada: $2" >&2; exit 1; }
}

raiz "Starfield Root Certificate Authority - G2" "Starfield Root Certificate Authority - G2" > "$TMP/accounts.pem"
raiz "Certainly Root R1" "Certainly Root R1" >> "$TMP/accounts.pem"
raiz "DigiCert Global Root G2" "DigiCert Global Root G2" > "$TMP/api.pem"
raiz "ISRG Root X1" "ISRG Root X1" > "$TMP/meteo.pem"
raiz "ISRG Root X2" "ISRG Root X2" >> "$TMP/meteo.pem"
raiz "DigiCert Global Root G3" "DigiCert Global Root G3" > "$TMP/imagens.pem"
raiz "DigiCert TLS ECC P384 Root G5" "DigiCert TLS ECC P384 Root G5" >> "$TMP/imagens.pem"
raiz "GlobalSign Root R46" "GlobalSign Root R46" >> "$TMP/imagens.pem"
raiz "GlobalSign" "GlobalSign Root CA - R3" >> "$TMP/imagens.pem"

confere() {
  r=$(echo | openssl s_client -connect "$1:443" -servername "$1" -CAfile "$2" -verify_return_error 2>&1 | grep -m1 "Verify return code" || true)
  echo "$1: $r"
  echo "$r" | grep -q "0 (ok)" || { echo "FALHOU: $1" >&2; exit 1; }
}
confere accounts.spotify.com "$TMP/accounts.pem"
confere api.spotify.com "$TMP/api.pem"
confere api.open-meteo.com "$TMP/meteo.pem"
for h in i.scdn.co mosaic.scdn.co image-cdn-ak.spotifycdn.com image-cdn-fa.spotifycdn.com; do
  confere "$h" "$TMP/imagens.pem"
done

emite() {  # emite NOME arquivo.pem
  printf 'static const char %s[] PROGMEM =\n' "$1"
  sed 's/^/  "/; s/$/\\n"/' "$2"
  printf ';\n\n'
}
{
  echo "// Gerado por tools/gerar_certs.sh em $(date +%Y-%m-%d). Não edite à mão."
  echo "// Raízes conferidas com openssl s_client para cada host."
  echo "#pragma once"
  echo "#include <pgmspace.h>"
  echo
  echo "// accounts.spotify.com: Starfield Root G2, Certainly Root R1"
  emite CA_ACCOUNTS "$TMP/accounts.pem"
  echo "// api.spotify.com: DigiCert Global Root G2"
  emite CA_API "$TMP/api.pem"
  echo "// api.open-meteo.com: ISRG Root X1, ISRG Root X2"
  emite CA_METEO "$TMP/meteo.pem"
  echo "// i.scdn.co, mosaic.scdn.co, image-cdn-ak/fa.spotifycdn.com:"
  echo "// DigiCert Global Root G3, DigiCert TLS ECC P384 Root G5, GlobalSign Root R46, GlobalSign Root CA - R3"
  emite CA_IMAGENS "$TMP/imagens.pem"
} > certs.h
echo "certs.h gerado."
