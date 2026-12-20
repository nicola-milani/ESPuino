// [BOX] Orologio DS3231 della v0: la parte senza Arduino.
//
// Converte i registri del DS3231 in una data e ora (UTC) e viceversa, e
// dice quando un'ora letta non e' affidabile. La parte che parla col bus
// I2C e col sistema sta in OrologioBox.cpp. Verifiche:
// firmware/moduli/prove/prove-orologio.cpp (./firmware/prove.sh).
#pragma once

#include <cstdint>

namespace box {

struct DataOra {
	int anno = 0;    // 2024..2099
	int mese = 0;    // 1..12
	int giorno = 0;  // 1..31
	int ore = 0;     // 0..23
	int minuti = 0;  // 0..59
	int secondi = 0; // 0..59
};

// reg: i sette registri da 0x00 (secondi) a 0x06 (anno); stato: il
// registro 0x0F. Falso se l'ora non e' affidabile: oscillatore fermo,
// cifre impossibili, data inesistente, anno fuori da 2024..2099.
bool ds3231Decodifica(const uint8_t reg[7], uint8_t stato, DataOra &out);

// Riempie i sette registri: 24 ore, giorno della settimana 1 = lunedi'.
void ds3231Codifica(const DataOra &d, uint8_t reg[7]);

// Secondi dal 1/1/1970 UTC, e il contrario.
long long epocaDa(const DataOra &d);
DataOra dataOraDa(long long epoca);

// 1 = lunedi' ... 7 = domenica.
int giornoSettimana(const DataOra &d);

// Arrivata l'ora dal WiFi: il DS3231 va riscritto?
bool orologioDaCorreggere(bool rtcAffidabile, long long epocaRtc, long long epocaNtp);

} // namespace box
