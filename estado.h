// Estado compartilhado entre a tarefa de rede (núcleo 0) e a interface (núcleo 1).
// Todo acesso a g_estado deve acontecer com uma Trava ativa.
#pragma once
#include <Arduino.h>

enum class Clima : uint8_t { Calor, Frio, Noite, Nublado, Chuva, Tempestade, Neblina, VemChuva, Parcial, Garoa };
#define N_CLIMAS 10

struct ClimaEstado {
  bool valido;
  float temperatura;
  int codigo;
  bool dia;
  Clima tipo;
  bool soSol;  // céu limpo de dia: calor, mas só com a frase "Que sol / do cacete."
  int16_t chuvaEmMin;  // chuva prevista daqui a N min (na hora da consulta); -1 = nenhuma
  uint8_t chuvaChance;  // % de chance de chuva nessa hora
  int16_t chuvaKm;      // chuva vista no radar a N km (vem chuva pelo radar); -1 = não
  uint32_t consultaMs;  // millis() da consulta
  uint32_t versao;
};

struct Faixa {
  char id[24];
  char nome[100];
  char artista[64];
  char album[100];
  uint32_t duracaoMs;
  char capa300[200];  // URL da imagem de ~300 px (fonte de todas as capas)
};

struct PlayerEstado {
  bool temFaixa;
  bool tocando;
  bool aleatorio;
  bool semAparelho;
  uint32_t progressoMs;  // valor lido do Spotify...
  uint32_t lidoEm;  // ...neste millis()
  uint32_t pausadoDesde;
  char contexto[64];
  Faixa faixa;
  uint32_t versao;  // muda a cada alteração (rede ou interface)
  uint32_t versaoUi;  // muda só com ações do usuário (atualização otimista)
  // Controles travados entre um comando e a confirmação do Spotify (evita cliques repetidos).
  bool ocupado;
  uint32_t ocupadoEm;
  // Entre tocar uma capa no Início e o Spotify confirmar: o Player mostra o que foi escolhido.
  bool iniciando;
  uint32_t iniciandoEm;
  char pedidoUri[64];
  char pedidoNome[64];
  char pedidoCapa[200];
};

#define BIB_MAX 24
struct ItemBib {
  char uri[64];
  char nome[64];
  char capa[200];  // URL da imagem de ~300 px
};

struct Biblioteca {
  ItemBib playlists[BIB_MAX];
  uint8_t nPlaylists;
  ItemBib albuns[BIB_MAX];
  uint8_t nAlbuns;
  bool carregada;
  uint32_t carregadaEm;
  uint32_t versao;
};

struct RedeEstado {
  bool wifi;
  bool hora;
  bool pronto;  // Wi-Fi, hora e primeira carga feitos
};

// Tela de ajustes: Wi-Fi e conta do Spotify pelo celular.
struct AjustesEstado {
  volatile bool pedido;  // a interface abriu a tela de ajustes (liga a página na rede da casa)
  bool ap;               // rede própria "Spotify-CYD" ligada (sem Wi-Fi configurado ou alcançável)
  bool servidor;         // página no ar
  char ip[16];
  char chave[10];        // vai no link do QR: só quem lê a tela abre a página
  char apSenha[12];
  char conta[64];        // nome da conta do Spotify em uso
  char msg[80];          // último aviso (ex.: "Conta trocada")
  bool semConta;         // nenhuma conta do Spotify (depois de "Apagar tudo")
  uint32_t versao;
};

struct Estado {
  volatile bool pollRapido;  // a interface pede consulta do player a cada 3 s
  AjustesEstado ajustes;
  RedeEstado rede;
  ClimaEstado clima;
  PlayerEstado player;
  Biblioteca bib;
};

extern Estado g_estado;

void estado_iniciar();

struct Trava {
  Trava();
  ~Trava();
};

enum class Cmd : uint8_t { Tocar, Pausar, Retomar, Proxima, Anterior, Aleatorio, Biblioteca };
struct Comando {
  Cmd tipo;
  bool valor;
  char uri[64];
};

bool comando_enviar(const Comando& c);
bool comando_receber(Comando& c, uint32_t esperaMs);

// Funções abaixo: chamar com a Trava ativa.
uint32_t player_progresso(const PlayerEstado& p, uint32_t agora);
bool player_tem_musica(const PlayerEstado& p, uint32_t agora);  // falso após pausa longa
bool player_ocupado(const PlayerEstado& p, uint32_t agora);  // trava some sozinha após 6 s
