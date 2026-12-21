// [BOX] Diario del box: vedi DiarioBox.h. Deciso il 21 dicembre 2026.
#include <Arduino.h>

#include "settings.h"

#include "DiarioBox.h"

#include "Common.h"
#include "Diario.h"
#include "Log.h"
#include "SdCard.h"
#include "System.h"
#include "boxversione.h"
#ifdef MEASURE_BATTERY_VOLTAGE
	#include "Battery.h"
#endif

#include <WiFi.h>
#include <atomic>
#include <esp_sleep.h>
#include <esp_system.h>
#include <nvs.h>
#include <time.h>

static_assert(ESP_RST_POWERON == 1 && ESP_RST_SW == 3 && ESP_RST_DEEPSLEEP == 8 && ESP_RST_BROWNOUT == 9,
	"Diario.cpp traduce i valori di esp_reset_reason_t: sono cambiati");
static_assert(ESP_SLEEP_WAKEUP_EXT0 == 2 && ESP_SLEEP_WAKEUP_TIMER == 4,
	"Diario.cpp traduce i valori di esp_sleep_wakeup_cause_t: sono cambiati");

extern std::atomic<bool> System_Rebooting; // System.cpp

namespace {

const char *DIARIO = "/sistema/diario.csv";
const char *DIARIO_VECCHIO = "/sistema/diario-vecchio.csv";
const char *SPAZIO_CONTATORI = "boxContatori"; // namespace NVS, chiave = codice della tessera

struct Contatore {
	uint32_t volte;
	int64_t ultima; // secondi dal 1970 (ora locale), 0 se l'ora non era affidabile
};

const char *SPAZIO_FASE = "boxDiario"; // namespace NVS del segnalino
constexpr uint32_t ACCENSIONE_ATTESA_MS = 8000; // al massimo, per l'ora del DS3231

SemaphoreHandle_t gMutex = nullptr;
int gFasePrecedente = box::FASE_NESSUNA;
bool gAccensioneDaScrivere = false;
uint32_t gAccensioneMs = 0;
std::string gMotivoAccensione;
const char *gMotivoRete = nullptr;
bool gReteAperta = false;

bool oraDelBox(box::DataOra &d, time_t &epoca) {
	epoca = time(nullptr);
	struct tm t;
	localtime_r(&epoca, &t);
	d.anno = t.tm_year + 1900;
	d.mese = t.tm_mon + 1;
	d.giorno = t.tm_mday;
	d.ore = t.tm_hour;
	d.minuti = t.tm_min;
	d.secondi = t.tm_sec;
	return d.anno >= 2024;
}

void scrivi(std::initializer_list<std::string> campi) {
	if (gMutex == nullptr) {
		gMutex = xSemaphoreCreateMutex();
	}
	box::DataOra d;
	time_t epoca;
	const bool affidabile = oraDelBox(d, epoca);
	const std::string riga = box::rigaDiario(d, affidabile, campi);

	xSemaphoreTake(gMutex, portMAX_DELAY);
	if (!gFSystem.exists("/sistema")) {
		gFSystem.mkdir("/sistema");
	}
	File f = gFSystem.open(DIARIO, FILE_READ);
	const long dimensione = f ? static_cast<long>(f.size()) : 0;
	if (f) {
		f.close();
	}
	if (box::diarioDaSvecchiare(dimensione)) {
		gFSystem.remove(DIARIO_VECCHIO);
		gFSystem.rename(DIARIO, DIARIO_VECCHIO);
	}
	f = gFSystem.open(DIARIO, FILE_APPEND, true);
	if (f) {
		f.print(riga.c_str());
		f.close();
	} else {
		Log_Println("[BOX] Diario: non riesco a scrivere sulla microSD", LOGLEVEL_ERROR);
	}
	xSemaphoreGive(gMutex);
}

// Cosa suona la tessera: il primo campo della voce NVS "#file#pos#modo#traccia".
std::string cosaSuona(const char *uid) {
	String voce = gPrefsRfid.getString(uid, "");
	if (voce.startsWith(stringDelimiter)) {
		voce = voce.substring(1);
	}
	const int fine = voce.indexOf(stringDelimiter);
	return std::string((fine >= 0 ? voce.substring(0, fine) : voce).c_str());
}

void conta(const char *uid) {
	if (uid == nullptr || strlen(uid) == 0 || strlen(uid) > 15) {
		return; // le chiavi NVS stanno in 15 caratteri
	}
	nvs_handle_t h;
	if (nvs_open(SPAZIO_CONTATORI, NVS_READWRITE, &h) != ESP_OK) {
		return;
	}
	Contatore c{0, 0};
	size_t lung = sizeof(c);
	if (nvs_get_blob(h, uid, &c, &lung) != ESP_OK || lung != sizeof(c)) {
		c = Contatore{0, 0};
	}
	c.volte++;
	box::DataOra d;
	time_t epoca;
	c.ultima = oraDelBox(d, epoca) ? static_cast<int64_t>(epoca) : 0;
	nvs_set_blob(h, uid, &c, sizeof(c));
	nvs_commit(h);
	nvs_close(h);
}

std::string volt() {
#ifdef MEASURE_BATTERY_VOLTAGE
	char t[24];
	snprintf(t, sizeof(t), "cella %.2f V", Battery_GetVoltage());
	return t;
#else
	return "";
#endif
}

void segnaFase(int fase) {
	nvs_handle_t h;
	if (nvs_open(SPAZIO_FASE, NVS_READWRITE, &h) == ESP_OK) {
		nvs_set_u8(h, "fase", static_cast<uint8_t>(fase));
		nvs_commit(h);
		nvs_close(h);
	}
}

} // namespace

void Diario_FaseAvvio(void) {
	nvs_handle_t h;
	if (nvs_open(SPAZIO_FASE, NVS_READONLY, &h) == ESP_OK) {
		uint8_t f = 0;
		if (nvs_get_u8(h, "fase", &f) == ESP_OK) {
			gFasePrecedente = f;
		}
		nvs_close(h);
	}
	segnaFase(box::FASE_AVVIO);
}

void Diario_Accensione(void) {
	segnaFase(box::FASE_ACCESO);
	gMotivoAccensione = box::motivoAccensione(static_cast<int>(esp_reset_reason()),
		static_cast<int>(esp_sleep_get_wakeup_cause()));
	gAccensioneMs = millis();
	gAccensioneDaScrivere = true;
}

void Diario_Standby(const char *motivo) {
	segnaFase(box::FASE_SPEGNIMENTO);
	if (System_Rebooting) {
		scrivi({"riavvio", volt()});
	} else {
		scrivi({"standby", motivo ? motivo : "", volt()});
	}
}

void Diario_Tessera(const char *uid, const char *esito, bool suona) {
	scrivi({"tessera", uid ? uid : "", cosaSuona(uid ? uid : ""), esito ? esito : ""});
	if (suona) {
		conta(uid);
	}
}

void Diario_MotivoRete(const char *motivo) {
	gMotivoRete = motivo;
}

void Diario_Cyclic(void) {
	if (gAccensioneDaScrivere) {
		box::DataOra d;
		time_t epoca;
		if (oraDelBox(d, epoca) || millis() - gAccensioneMs > ACCENSIONE_ATTESA_MS) {
			gAccensioneDaScrivere = false;
			scrivi({"accensione", gMotivoAccensione, volt(), std::string("firmware ") + boxVersione,
				box::fasePrecedente(gFasePrecedente)});
		}
	}
	static uint32_t ultimoControllo = 0;
	if (millis() - ultimoControllo < 1000) {
		return;
	}
	ultimoControllo = millis();
	const bool aperta = (WiFi.getMode() & WIFI_AP) != 0;
	if (aperta == gReteAperta) {
		return;
	}
	gReteAperta = aperta;
	if (aperta) {
		scrivi({"rete del box aperta", gMotivoRete ? gMotivoRete : "nessun WiFi conosciuto"});
	} else {
		scrivi({"rete del box chiusa"});
	}
	gMotivoRete = nullptr;
}

String Diario_Ultimi(size_t byteMax) {
	String risultato;
	if (gMutex != nullptr) {
		xSemaphoreTake(gMutex, portMAX_DELAY);
	}
	File nuovo = gFSystem.open(DIARIO, FILE_READ);
	const size_t dimNuovo = nuovo ? nuovo.size() : 0;
	// Se il diario nuovo e' corto, l'inizio lo prende dal vecchio.
	if (dimNuovo < byteMax) {
		File vecchio = gFSystem.open(DIARIO_VECCHIO, FILE_READ);
		if (vecchio) {
			const size_t quanti = std::min(vecchio.size(), byteMax - dimNuovo);
			vecchio.seek(vecchio.size() - quanti);
			risultato += vecchio.readString();
			vecchio.close();
		}
	}
	if (nuovo) {
		const size_t quanti = std::min(dimNuovo, byteMax);
		nuovo.seek(dimNuovo - quanti);
		risultato += nuovo.readString();
		nuovo.close();
	}
	if (gMutex != nullptr) {
		xSemaphoreGive(gMutex);
	}
	// Il primo pezzo puo' cominciare a meta' riga: si butta.
	if (risultato.length() >= byteMax) {
		const int a = risultato.indexOf('\n');
		if (a >= 0) {
			risultato = risultato.substring(a + 1);
		}
	}
	return risultato;
}

void Diario_PerOgniContatore(std::function<void(const char *id, uint32_t volte, long long ultima)> fai) {
	nvs_iterator_t it = nullptr;
	esp_err_t res = nvs_entry_find("nvs", SPAZIO_CONTATORI, NVS_TYPE_BLOB, &it);
	nvs_handle_t h;
	const bool aperto = (nvs_open(SPAZIO_CONTATORI, NVS_READONLY, &h) == ESP_OK);
	while (res == ESP_OK) {
		nvs_entry_info_t info;
		nvs_entry_info(it, &info);
		Contatore c{0, 0};
		size_t lung = sizeof(c);
		if (aperto && nvs_get_blob(h, info.key, &c, &lung) == ESP_OK && lung == sizeof(c)) {
			fai(info.key, c.volte, c.ultima);
		}
		res = nvs_entry_next(&it);
	}
	nvs_release_iterator(it);
	if (aperto) {
		nvs_close(h);
	}
}
