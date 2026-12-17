// Frases da tela de clima: linha 1 / linha 2 — legenda.
// Para mudar, edite o texto aqui. Cada clima pode ter quantas frases quiser.
// A linha 1 e a linha 2 usam Poppins Medium 30 px: cabem uns 230 px (~12 letras).
#pragma once

struct Frase {
  const char* l1;
  const char* l2;
  const char* legenda;
};

static const Frase FRASES_CALOR[] = {
    {"Que sol", "do cacete.", "Protetor solar e volume no talo."},
    {"Tá calor", "pra caralho.", "Liga o ventilador e solta o som."},
    {"Que mormaço", "filho da puta.", "Liga o ar e aumenta o volume."},
};

static const Frase FRASES_FRIO[] = {
    {"Tá frio", "pra caralho.", "Cobertor, chá e uma playlist boa."},
    {"Que frio", "do cacete.", "Ninguém sai dessa coberta hoje."},
    {"Congelando", "aqui, porra.", "Bota um som pra esquentar."},
};

static const Frase FRASES_NOITE[] = {
    {"Noite linda", "pra cacete.", "Céu limpo, bora de som tranquilo."},
    {"Tá pedindo", "uma breja.", "Noite limpa e som no capricho."},
    {"Abre a porra", "da cerveja.", "Céu estrelado e copo cheio."},
};

static const Frase FRASES_NUBLADO[] = {
    {"Cadê o sol,", "porra?", "Se ele não vem, vem o som."},
    {"Nublado", "pra cacete.", "Dia de ficar quieto ouvindo som."},
    {"Dia broxa", "do caralho.", "Bota um som pra levantar."},
};

// Nublado à noite (fora das 6h-19h): sem "dia" no texto.
static const Frase FRASES_NUBLADO_NOITE[] = {
    {"Nublado", "pra cacete.", "Noite de ficar quieto ouvindo som."},
    {"Noite broxa", "do caralho.", "Bota um som pra levantar."},
};

static const Frase FRASES_CHUVA[] = {
    {"Puta chuva,", "meu Deus.", "Nem pensa em sair de casa."},
    {"Choveu no", "churras, porra.", "Leva a grelha pra varanda."},
    {"Tá caindo", "o mundo, porra.", "Fica em casa e solta o som."},
};

// Garoa: o radar vê chuva fraca na casa (25 a 39 dBZ) e a maioria dos modelos vê chuva.
static const Frase FRASES_GAROA[] = {
    {"Garoinha", "de merda.", "Não molha, só enche o saco."},
    {"Tá garoando,", "porra.", "Nem chuva direito sabe ser."},
    {"Chuvinha", "de bosta.", "Nem precisa de guarda-chuva."},
};

// Chuva prevista para a próxima hora. A legenda dá lugar à estimativa
// ("Chuva em uns 45 min, 70% de chance"); a daqui só aparece se faltar a previsão.
static const Frase FRASES_VEM_CHUVA[] = {
    {"Vai chover,", "porra.", "Recolhe a roupa do varal."},
    {"A chuva vem,", "caralho.", "Recolhe a roupa do varal."},
    {"Porra,", "vai chover.", "Recolhe a roupa do varal."},
};

static const Frase FRASES_PARCIAL[] = {
    {"Céu indeciso", "do caralho.", "Decide aí, São Pedro."},
    {"Sol tímido", "pra caralho.", "Aparece e some. O som não."},
    {"Solzinho", "meia-bomba.", "Sol vai, sol vem. O som fica."},
};

static const Frase FRASES_TEMPESTADE[] = {
    {"Vai alagar", "a porra toda.", "Fica em casa e aumenta o som."},
    {"Que temporal", "do caralho.", "Tira tudo da tomada. Menos o som."},
    {"Fodeu, é o", "fim do mundo.", "Pelo menos com trilha sonora."},
};

static const Frase FRASES_NEBLINA[] = {
    {"Neblina", "da porra.", "Não dá pra ver nada lá fora."},
    {"Silent Hill", "do caralho.", "Só falta a sirene tocar."},
    {"Sumiu a", "porra da rua.", "Ninguém vê nada, todo mundo ouve."},
};

// Céu limpo de dia (códigos 0 e 1): só esta frase.
static const Frase FRASES_SO_SOL[] = {
    {"Que sol", "do cacete.", "Protetor solar e volume no talo."},
};
