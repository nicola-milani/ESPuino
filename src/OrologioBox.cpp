// [BOX] Orologio DS3231 della v0: i fili verso il bus I2C e verso l'ora
// di sistema. Le regole stanno in Orologio.cpp, provato sul Mac.
//
// All'accensione l'ora dal DS3231 diventa l'ora di sistema (UTC, col fuso
// del box), cosi' il controllo genitori sa che ora e' anche senza WiFi.
// Quando l'ora arriva dal WiFi (NTP), il DS3231 si riscrive se sbaglia di
// due secondi o piu', o se la sua ora non era affidabile.
#include <Arduino.h>

#include "settings.h"

#include "OrologioBox.h"

#include "Log.h"
#include "Orologio.h"
#include "System.h"

#include <esp_sntp.h>
#include <sys/time.h>
#include <time.h>

#if defined(BOX_V0) && defined(I2C_2_ENABLE)
	#include <Wire.h>

extern TwoWire i2cBusTwo;

namespace {

constexpr uint8_t DS3231 = 0x68;
constexpr uint8_t REG_ORA = 0x00;
constexpr uint8_t REG_STATO = 0x0F;

bool gLetto = false;
uint32_t gUltimoControlloNtp = 0;

bool leggi(uint8_t primo, uint8_t *dati, uint8_t quanti) {
	i2cBusTwo.beginTransmission(DS3231);
	i2cBusTwo.write(primo);
	if (i2cBusTwo.endTransmission(false) != 0) {
		return false;
	}
	if (i2cBusTwo.requestFrom(DS3231, quanti) != quanti) {
		return false;
	}
	for (uint8_t i = 0; i < quanti; i++) {
		dati[i] = i2cBusTwo.read();
	}
	return true;
}

bool scrivi(uint8_t primo, const uint8_t *dati, uint8_t quanti) {
	i2cBusTwo.beginTransmission(DS3231);
	i2cBusTwo.write(primo);
	i2cBusTwo.write(dati, quanti);
	return i2cBusTwo.endTransmission() == 0;
}

// Legge l'ora del DS3231. Falso se il modulo non risponde o se l'ora non
// e' affidabile.
bool leggiOra(long long &epoca) {
	uint8_t reg[7];
	uint8_t stato;
	if (!leggi(REG_ORA, reg, 7) || !leggi(REG_STATO, &stato, 1)) {
		return false;
	}
	box::DataOra d;
	if (!box::ds3231Decodifica(reg, stato, d)) {
		return false;
	}
	epoca = box::epocaDa(d);
	return true;
}

void ricaricaDalDs3231() {
	// Senza WiFi il fuso non lo mette nessuno: lo mettiamo noi, cosi'
	// l'ora locale e' giusta da subito.
	setenv("TZ", System_GetTimeZone(), 1);
	tzset();

	long long epoca;
	if (!leggiOra(epoca)) {
		Log_Println("[BOX] Orologio: DS3231 assente o con un'ora non affidabile", LOGLEVEL_NOTICE);
		return;
	}
	struct timeval tv = {static_cast<time_t>(epoca), 0};
	settimeofday(&tv, nullptr);
	struct tm t;
	localtime_r(&tv.tv_sec, &t);
	Log_Printf(LOGLEVEL_NOTICE, "[BOX] Orologio: ora dal DS3231 %02d/%02d/%04d %02d:%02d:%02d", t.tm_mday, t.tm_mon + 1, t.tm_year + 1900, t.tm_hour, t.tm_min, t.tm_sec);
}

void allineaDopoNtp() {
	const long long ntp = static_cast<long long>(time(nullptr));
	long long rtc = 0;
	const bool affidabile = leggiOra(rtc);
	if (!box::orologioDaCorreggere(affidabile, rtc, ntp)) {
		return;
	}
	uint8_t reg[7];
	box::ds3231Codifica(box::dataOraDa(ntp), reg);
	uint8_t stato = 0;
	leggi(REG_STATO, &stato, 1);
	stato &= static_cast<uint8_t>(~0x80); // l'ora adesso vale: si spegne OSF
	if (scrivi(REG_ORA, reg, 7) && scrivi(REG_STATO, &stato, 1)) {
		if (affidabile) {
			Log_Printf(LOGLEVEL_NOTICE, "[BOX] Orologio: DS3231 regolato dal WiFi (sbagliava di %lld s)", ntp - rtc);
		} else {
			Log_Println("[BOX] Orologio: DS3231 regolato dal WiFi (non aveva un'ora valida)", LOGLEVEL_NOTICE);
		}
	} else {
		Log_Println("[BOX] Orologio: DS3231 non risponde, non regolato", LOGLEVEL_ERROR);
	}
}

} // namespace

void Orologio_Cyclic(void) {
	if (!gLetto) {
		gLetto = true; // la prima volta, quando il bus I2C e' gia' aperto
		ricaricaDalDs3231();
	}
	if (millis() - gUltimoControlloNtp < 1000) {
		return;
	}
	gUltimoControlloNtp = millis();
	// In modo IMMED lo stato diventa COMPLETED a ogni sincronizzazione e
	// questa lettura lo riporta a RESET: un risveglio per ogni ora nuova.
	if (sntp_get_sync_status() == SNTP_SYNC_STATUS_COMPLETED) {
		allineaDopoNtp();
	}
}

#else

void Orologio_Cyclic(void) {
}

#endif
