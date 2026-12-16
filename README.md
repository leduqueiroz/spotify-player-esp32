# Spotify CYD

Controle de Spotify com clima para a placa **ESP32-2432S028** ("Cheap Yellow Display", tela de 2,8" 320×240 com touch).

- **Tela de clima (descanso):** temperatura, ícone animado, frase do momento, hora grande e controles da música.
- **Início:** suas playlists e álbuns recentes, com capa. Toque para tocar.
- **Player:** capa, música, artista, progresso, voltar / tocar / pular e aleatório.
- **Ajustes pelo celular:** Wi-Fi e conta do Spotify por QR code, sem computador.

O Spotify precisa estar aberto em algum aparelho (celular, computador, caixa de som). A placa é o controle remoto.

---

## 1. O que instalar (uma vez, no computador)

| Item | Versão |
|---|---|
| [arduino-cli](https://arduino.github.io/arduino-cli/) | 1.x |
| Core `esp32:esp32` | **2.0.17** (não use 3.x) |
| TFT_eSPI | 2.5.43 |
| XPT2046_Touchscreen | 1.4.0 |
| ArduinoJson | 7.x |
| TJpg_Decoder | 1.1.0 |

```sh
arduino-cli config add board_manager.additional_urls https://espressif.github.io/arduino-esp32/package_esp32_index.json
arduino-cli core update-index
arduino-cli core install esp32:esp32@2.0.17
arduino-cli lib install "TFT_eSPI@2.5.43" "XPT2046_Touchscreen@1.4.0" "ArduinoJson" "TJpg_Decoder@1.1.0"
```

Copie `hardware/User_Setup_CYD.h` por cima do `User_Setup.h` da biblioteca TFT_eSPI
(`~/Documents/Arduino/libraries/TFT_eSPI/User_Setup.h`; guarde o original).

## 2. App no Spotify

1. Em <https://developer.spotify.com/dashboard>, crie um app (Web API).
2. Em **Redirect URIs**, cadastre os dois:
   - `http://127.0.0.1:8888/callback` (script do computador)
   - `https://leduqueiroz.github.io/spotify-player-esp32/callback.html` (login pelo celular)
3. Em **User Management**, adicione o e-mail de cada conta que vai usar a placa
   (enquanto o app estiver em modo de desenvolvimento, só essas contas conseguem entrar).

## 3. Credenciais (`secrets.h`)

```sh
cp secrets.example.h secrets.h
python3 tools/get_refresh_token.py
```

O script pede o Client ID e o Client Secret do app, abre o login do Spotify no navegador e grava
tudo no `secrets.h` (permissão 600). Preencha também `WIFI_SSID` / `WIFI_PASS` (opcional: dá
para escolher o Wi-Fi pelo celular depois) e `WEATHER_LAT` / `WEATHER_LON`.

**O `secrets.h` nunca vai para o git** (está no `.gitignore`).

## 4. Gravar na placa

Com a placa no USB:

```sh
arduino-cli compile --upload -p /dev/cu.usbserial-10 \
  --fqbn esp32:esp32:esp32:PartitionScheme=no_ota,UploadSpeed=460800 .
```

- No Windows a porta é algo como `COM3` (veja com `arduino-cli board list`).
- A partição **No OTA** dá 2 MB para o programa e ~1,9 MB para o cache de capas.
- Se travar em `Connecting...`, segure o botão **BOOT** da placa até começar a gravar.

## 5. Ajustes pelo celular (Wi-Fi e conta do Spotify)

**Abrir:** segure o dedo **3 segundos** em qualquer tela.

**Sem Wi-Fi** (casa nova, senha trocada): depois de 30 s sem conexão a placa cria a rede
**Spotify-CYD** e mostra um QR code.
1. Leia o QR com a câmera: o celular entra na rede da placa.
2. A página abre sozinha (ou leia o segundo QR / abra `192.168.4.1`). Escolha o Wi-Fi da casa e digite a senha.

**Trocar a conta do Spotify:** com a placa no Wi-Fi, abra os ajustes, leia o QR com o celular
(na mesma rede) e toque em **Entrar com uma conta do Spotify**. Depois do login a placa passa a
usar essa conta na hora. A conta precisa estar em **User Management** no painel do app.

Como funciona: o Spotify só devolve o login para endereços HTTPS cadastrados, e a placa não
tem HTTPS. Por isso o login volta para `docs/callback.html` (GitHub Pages), que só repassa o
código de uso único para a placa na rede local. A troca pelo token acontece na placa, com o
Client Secret dela; a página não guarda nada.

Para publicar a página: no GitHub, **Settings → Pages → Branch `main`, pasta `/docs`**.

## 6. Personalizar

| O quê | Onde |
|---|---|
| Frases da tela de clima | `frases.h` (uma lista por clima; `FRASES_SO_SOL` para céu limpo de dia) |
| Local do clima | `WEATHER_LAT` / `WEATHER_LON` no `secrets.h` |
| Tempos (descanso, pausa longa, consultas) | `config.h` |
| Brilho e horário noturno | `config.h` (`BRILHO_*`, `NOITE_INICIO_H`, `NOITE_FIM_H`) |
| Cores de cada clima | tabela de paletas em `clima.cpp` |

Dia e noite seguem o relógio: **dia das 6h às 19h**. Frases com "sol" só aparecem das 7h às 18h
e as de noite só à noite.

## 7. Detalhes técnicos

- **Núcleo 0:** tarefa de rede (Wi-Fi, clima, Spotify, capas, página de ajustes).
  **Núcleo 1:** interface. Estado compartilhado com mutex; comandos por fila; interface otimista.
- **HTTPS com certificados raiz embutidos** (`certs.h`) para Spotify, Open-Meteo e RainViewer.
  As capas vêm por HTTP simples (imagens públicas; o HTTPS dos servidores de imagem custava ~10 s por capa).
- API do Spotify numa conexão persistente (keep-alive).
- JSON lido em streaming com filtro (ArduinoJson); nada de respostas inteiras na memória.
- Capas: JPEG decodificado em faixas e redimensionado (bilinear) direto para 120 / 64 / 44 px,
  com cache no LittleFS só para playlists e álbuns (a capa da música tocando é baixada na hora),
  apagando as mais antigas para manter sempre **500 KB livres** (a partição tem 1,875 MB).
- Clima: votação de 6 modelos da Open-Meteo, com a chuva confirmada pelo radar do RainViewer
  (a cada 1 h; a cada 5 min quando há garoa ou chuva por perto). O PNG do radar é lido linha por linha com o descompressor da ROM do ESP32.
- Fontes Poppins com acentos geradas para `.vlw` (`tools/gerar_fontes.sh`, precisa de macOS).
- Certificados: `tools/gerar_certs.sh` regenera o `certs.h`.
- Log de memória na serial (115200) a cada 30 s.

## Licenças

Fontes Poppins: SIL Open Font License (`tools/fonts/poppins/OFL.txt`).

## Dados de clima

- Previsão: [Open-Meteo](https://open-meteo.com/) (CC BY 4.0).
- Radar de chuva: Weather data by [RainViewer](https://www.rainviewer.com/).
