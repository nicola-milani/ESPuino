// [BOX] Orologio DS3231 della v0: la parte senza Arduino. Vedi Orologio.h.
#include "Orologio.h"

namespace box {

namespace {

// BCD -> numero; -1 se una delle due cifre supera 9.
int daBcd(uint8_t v) {
	const int alta = v >> 4;
	const int bassa = v & 0x0F;
	if (alta > 9 || bassa > 9) {
		return -1;
	}
	return alta * 10 + bassa;
}

uint8_t inBcd(int n) {
	return static_cast<uint8_t>(((n / 10) << 4) | (n % 10));
}

bool bisestile(int anno) {
	return (anno % 4 == 0 && anno % 100 != 0) || anno % 400 == 0;
}

int giorniNelMese(int anno, int mese) {
	static const int g[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
	return (mese == 2 && bisestile(anno)) ? 29 : g[mese - 1];
}

// Giorni dal 1/1/1970 (algoritmo dei giorni civili di H. Hinnant).
long long giorniDaCivile(int y, int m, int d) {
	y -= m <= 2;
	const long long era = (y >= 0 ? y : y - 399) / 400;
	const unsigned yoe = static_cast<unsigned>(y - era * 400);
	const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
	const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
	return era * 146097 + static_cast<long long>(doe) - 719468;
}

void civileDaGiorni(long long z, int &y, int &m, int &d) {
	z += 719468;
	const long long era = (z >= 0 ? z : z - 146096) / 146097;
	const unsigned doe = static_cast<unsigned>(z - era * 146097);
	const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
	const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
	const unsigned mp = (5 * doy + 2) / 153;
	d = static_cast<int>(doy - (153 * mp + 2) / 5 + 1);
	m = static_cast<int>(mp < 10 ? mp + 3 : mp - 9);
	y = static_cast<int>(static_cast<long long>(yoe) + era * 400 + (m <= 2));
}

} // namespace

bool ds3231Decodifica(const uint8_t reg[7], uint8_t stato, DataOra &out) {
	if (stato & 0x80) { // OSF: l'oscillatore si e' fermato, l'ora non vale
		return false;
	}
	const int secondi = daBcd(reg[0] & 0x7F);
	const int minuti = daBcd(reg[1] & 0x7F);
	int ore;
	if (reg[2] & 0x40) { // formato a 12 ore
		const int h = daBcd(reg[2] & 0x1F);
		if (h < 1 || h > 12) {
			return false;
		}
		const bool pomeriggio = reg[2] & 0x20;
		ore = (h % 12) + (pomeriggio ? 12 : 0);
	} else {
		ore = daBcd(reg[2] & 0x3F);
	}
	const int giorno = daBcd(reg[4] & 0x3F);
	if (reg[5] & 0x80) { // secolo: dopo il 2099
		return false;
	}
	const int mese = daBcd(reg[5] & 0x1F);
	const int anno2 = daBcd(reg[6]);
	if (secondi < 0 || secondi > 59 || minuti < 0 || minuti > 59 || ore < 0 || ore > 23 || mese < 1 || mese > 12 || anno2 < 0) {
		return false;
	}
	const int anno = 2000 + anno2;
	if (anno < 2024 || giorno < 1 || giorno > giorniNelMese(anno, mese)) {
		return false;
	}
	out.anno = anno;
	out.mese = mese;
	out.giorno = giorno;
	out.ore = ore;
	out.minuti = minuti;
	out.secondi = secondi;
	return true;
}

void ds3231Codifica(const DataOra &d, uint8_t reg[7]) {
	reg[0] = inBcd(d.secondi);
	reg[1] = inBcd(d.minuti);
	reg[2] = inBcd(d.ore); // bit 6 spento: 24 ore
	reg[3] = static_cast<uint8_t>(giornoSettimana(d));
	reg[4] = inBcd(d.giorno);
	reg[5] = inBcd(d.mese); // bit 7 (secolo) spento: 2000..2099
	reg[6] = inBcd(d.anno % 100);
}

long long epocaDa(const DataOra &d) {
	return giorniDaCivile(d.anno, d.mese, d.giorno) * 86400LL + d.ore * 3600LL + d.minuti * 60LL + d.secondi;
}

DataOra dataOraDa(long long epoca) {
	long long giorni = epoca / 86400;
	long long resto = epoca % 86400;
	if (resto < 0) {
		resto += 86400;
		giorni--;
	}
	DataOra o;
	civileDaGiorni(giorni, o.anno, o.mese, o.giorno);
	o.ore = static_cast<int>(resto / 3600);
	o.minuti = static_cast<int>((resto % 3600) / 60);
	o.secondi = static_cast<int>(resto % 60);
	return o;
}

int giornoSettimana(const DataOra &d) {
	// 1/1/1970 era giovedi' (4).
	const long long g = giorniDaCivile(d.anno, d.mese, d.giorno);
	const long long w = ((g % 7) + 7 + 3) % 7; // 0 = lunedi'
	return static_cast<int>(w) + 1;
}

bool orologioDaCorreggere(bool rtcAffidabile, long long epocaRtc, long long epocaNtp) {
	if (!rtcAffidabile) {
		return true;
	}
	const long long diff = epocaRtc > epocaNtp ? epocaRtc - epocaNtp : epocaNtp - epocaRtc;
	return diff >= 2;
}

} // namespace box
