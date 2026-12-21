#include <Arduino.h>

#include "settings.h"

#include "ControlloGenitoriBox.h"

#include <driver/rtc_io.h>

#include "AudioPlayer.h"
#include "DiarioBox.h"
#ifdef MEASURE_BATTERY_VOLTAGE
	#include "Battery.h"
#endif
#include "Log.h"
#include "OrologioBox.h"
#include "SdCard.h"
#include "System.h"

#include <esp_random.h>
#include <time.h>

// ============================================================
//  Innesto del controllo genitori (task 6).
//
//  Qui dentro ci sono solo i fili verso il box: l'ora, la NVS,
//  il volume, il messaggio della nanna. Le decisioni le prende
//  ControlloGenitori, che non sa niente di Arduino ed e' provato
//  sul Mac con ./firmware/prove.sh.
// ============================================================

namespace {

constexpr const char *CARTELLA_NANNA = "/nanna";
constexpr uint16_t VERSIONE_FORMATO = 1;

// Le struct vanno in NVS come blob: il numero di versione evita di
// rileggere spazzatura se un domani cambiamo i campi.
struct BloccoRegole {
	uint16_t versione;
	box::Regole regole;
};

struct BloccoStato {
	uint16_t versione;
	box::Stato stato;
};

box::Regole gRegole;
box::ControlloGenitori *gControllo = nullptr;
uint8_t gVolumeMassimoGenitori = 0; // quello impostato dai genitori, senza fasce
int gVolumeApplicato = -1;          // ultimo limite scritto nel player

// ------------------------------------------------------------------
// Ora del box
// ------------------------------------------------------------------
// ESPuino tiene l'ora nell'RTC interno dell'ESP32 e la sincronizza via NTP.
// Senza sincronizzazione l'anno resta il 1970: in quel caso l'ora non e'
// affidabile e il modulo applica la regola piu' restrittiva.
// Nella v0 il DS3231 (SDA 41, SCL 42) rimette l'ora di sistema a ogni
// accensione, anche senza WiFi: vedi OrologioBox.cpp.
box::Orario adesso() {
	box::Orario o;
	struct tm t;
	if (!getLocalTime(&t, 50)) {
		o.affidabile = false;
		return o;
	}
	const int anno = t.tm_year + 1900;
	o.minuti = t.tm_hour * 60 + t.tm_min;
	o.giornoSettimana = (t.tm_wday + 6) % 7; // tm_wday: 0 = domenica
	o.affidabile = (anno >= 2024);

	// Giorni dal 1970: serve solo a distinguere una fascia dall'altra.
	struct tm mezzanotte = t;
	mezzanotte.tm_hour = 0;
	mezzanotte.tm_min = 0;
	mezzanotte.tm_sec = 0;
	const time_t inizioGiorno = mktime(&mezzanotte);
	o.giornoEpoca = static_cast<int>(inizioGiorno / 86400);
	return o;
}

// ------------------------------------------------------------------
// Memoria non volatile
// ------------------------------------------------------------------
void salvaStato() {
	if (gControllo == nullptr) {
		return;
	}
	BloccoStato blocco {VERSIONE_FORMATO, gControllo->stato()};
	gPrefsSettings.putBytes("genStato", &blocco, sizeof(blocco));
}

box::Stato leggiStato() {
	BloccoStato blocco {};
	const size_t letti = gPrefsSettings.getBytes("genStato", &blocco, sizeof(blocco));
	if (letti != sizeof(blocco) || blocco.versione != VERSIONE_FORMATO) {
		return box::Stato {};
	}
	return blocco.stato;
}

box::Regole leggiRegole() {
	BloccoRegole blocco {};
	const size_t letti = gPrefsSettings.getBytes("genRegole", &blocco, sizeof(blocco));
	if (letti != sizeof(blocco) || blocco.versione != VERSIONE_FORMATO) {
		// Primo avvio: nessuna fascia, box libero. Le fasce si impostano
		// dalla pagina "Controllo genitori" della web UI.
		box::Regole predefinite;
		predefinite.volumeMassimoNormale = AudioPlayer_GetMaxVolumeSpeaker();
		return predefinite;
	}
	return blocco.regole;
}

// ------------------------------------------------------------------
// Volume
// ------------------------------------------------------------------
// Il cursore arriva al massimo impostato dai genitori; dentro una fascia
// arriva solo al limite ridotto. Non tocchiamo il valore salvato dei
// genitori: cambiamo solo il tetto che il player applica adesso.
void applicaVolume(int massimo) {
	if (massimo <= 0 || massimo == gVolumeApplicato) {
		return;
	}
	gVolumeApplicato = massimo;
	AudioPlayer_SetMaxVolume(static_cast<uint8_t>(massimo));
	if (AudioPlayer_GetCurrentVolume() > massimo) {
		AudioPlayer_SetCurrentVolume(static_cast<uint8_t>(massimo));
	}
	Log_Printf(LOGLEVEL_INFO, "Controllo genitori: volume massimo a %d", massimo);
}

// ------------------------------------------------------------------
// Messaggio della nanna: un file a caso da /nanna
// ------------------------------------------------------------------
bool riproduciMessaggioNanna() {
	File cartella = gFSystem.open(CARTELLA_NANNA);
	if (!cartella || !cartella.isDirectory()) {
		Log_Println("Controllo genitori: manca la cartella /nanna, blocco in silenzio", LOGLEVEL_ERROR);
		return false;
	}

	// Scelta a caso in un passaggio solo (campionamento del flusso): non
	// serve tenere in memoria l'elenco, che su una SD puo' essere lungo.
	char scelto[256] = "";
	uint32_t visti = 0;
	File file = cartella.openNextFile();
	while (file) {
		if (!file.isDirectory() && file.size() > 0 && box::eMessaggioNanna(file.name())) {
			visti++;
			if (esp_random() % visti == 0) {
				snprintf(scelto, sizeof(scelto), "%s", file.path());
			}
		}
		file = cartella.openNextFile();
	}

	if (scelto[0] == '\0') {
		Log_Println("Controllo genitori: nessun messaggio in /nanna", LOGLEVEL_ERROR);
		return false;
	}

	Log_Printf(LOGLEVEL_NOTICE, "Controllo genitori: riposo, riproduco %s", scelto);
	// Come il suono di accensione: un brano solo, che parte anche a box
	// fermo. L'annuncio di ESPuino suona solo sopra qualcosa che sta gia'
	// suonando, quindi a box fermo restava muto (21 dicembre).
	AudioPlayer_SetPlaylist(scelto, 0, SINGLE_TRACK, 0);
	return true;
}

// Il box si addormenta solo quando il messaggio e' finito: prima chiedeva
// il sonno subito e il messaggio non si sentiva. Lo controlla il Cyclic.
bool gDormiDopoMessaggio = false;
bool gSonnoPerNanna = false; // per il diario: perche' il box si addormenta
uint32_t gMessaggioIniziato = 0;
constexpr uint32_t MESSAGGIO_MAX_MS = 90000; // un messaggio lungo non tiene sveglio il box

void messaggioEPoiDormi() {
	if (gDormiDopoMessaggio) {
		return; // il messaggio sta gia' suonando: una tessera in piu' non lo ricomincia
	}
	if (riproduciMessaggioNanna()) {
		gDormiDopoMessaggio = true;
		gMessaggioIniziato = millis();
	} else {
		gSonnoPerNanna = true;
		System_RequestSleep();
	}
}

void controllaSonnoDopoMessaggio() {
	if (!gDormiDopoMessaggio) {
		return;
	}
	const uint32_t passati = millis() - gMessaggioIniziato;
	const bool finito = gPlayProperties.playlistFinished || gPlayProperties.playMode == NO_PLAYLIST;
	if ((passati > 1500 && finito) || passati > MESSAGGIO_MAX_MS) {
		gDormiDopoMessaggio = false;
		Log_Println("Controllo genitori: messaggio finito, il box riposa", LOGLEVEL_NOTICE);
		gSonnoPerNanna = true;
		System_RequestSleep();
	}
}

void applicaDecisione(const box::Decisione &d) {
	applicaVolume(d.volumeMassimo);
	salvaStato();
}

// ------------------------------------------------------------------
// Dissolvenza dell'ultima storia concessa
// ------------------------------------------------------------------
// La logica pura decide *se* sfumare (d.dissolvenzaFinale, una delle 47
// verifiche); qui si fa *come*. Fino al 29 ottobre nessuno leggeva quel
// campo: l'impostazione stava nella web UI, la decisione si calcolava, e
// il box non sfumava niente. Era una promessa fatta ai genitori e non
// mantenuta.
//
// L'idea e' che l'ultima storia prima del riposo non si interrompa di
// colpo - a un bambino di due anni il silenzio improvviso sembra un
// guasto - ma cali piano fino a spegnersi.
bool gDissolvenzaAttiva = false;
uint8_t gVolumePrimaDellaDissolvenza = 0;

void fermaDissolvenza() {
	if (!gDissolvenzaAttiva) {
		return;
	}
	// Il volume si rimette com'era: se si uscisse di qui con il volume a
	// zero, il box resterebbe muto per sempre e sembrerebbe rotto.
	AudioPlayer_SetCurrentVolume(gVolumePrimaDellaDissolvenza);
	gDissolvenzaAttiva = false;
}

} // namespace

// ------------------------------------------------------------------
// Interfaccia verso il resto del firmware
// ------------------------------------------------------------------
// [BOX] Il WS2812 assorbe ~1 mA anche a LED spento: la sua alimentazione
// passa da un GPIO, che va acceso all'avvio e spento prima del deep sleep,
// se no il box non scende sotto il milliampere richiesto dal task 1.
void Box_AlimentaLed(bool acceso) {
#ifdef BOX_LED_PWR
	pinMode(BOX_LED_PWR, OUTPUT);
	digitalWrite(BOX_LED_PWR, acceso ? HIGH : LOW);
#else
	(void) acceso;
#endif
}

// [BOX] Nel deep sleep il pull-up digitale del tasto play (pin che sveglia,
// ext0 a livello basso) si spegne: il pin galleggia, legge basso e il box si
// risveglia da solo appena addormentato (21 dicembre 2026, dopo la nanna).
// Il pull-up del dominio RTC invece resta acceso nel sonno.
void Box_PrimaDelSonno(void) {
#ifdef MEASURE_BATTERY_VOLTAGE
	const bool scarica = Battery_IsCritical();
#else
	const bool scarica = false;
#endif
	Diario_Standby(gSonnoPerNanna ? "nanna" : (scarica ? "batteria scarica" : "inattivita' o timer"));
	Box_AlimentaLed(false);
#if defined(WAKEUP_BUTTON) && (WAKEUP_BUTTON >= 0)
	if (rtc_gpio_is_valid_gpio((gpio_num_t) WAKEUP_BUTTON)) {
		rtc_gpio_pullup_en((gpio_num_t) WAKEUP_BUTTON);
		rtc_gpio_pulldown_dis((gpio_num_t) WAKEUP_BUTTON);
	}
#endif
}

void Box_RegistroSenzaAttesa(void) {
	Diario_FaseAvvio(); // [BOX] primo passo del setup: segnalino per il diario
#if ARDUINO_USB_CDC_ON_BOOT && ARDUINO_USB_MODE
	Serial.setTxTimeoutMs(0);
#endif
}

void Box_SuonoAccensione(void) {
	Diario_Accensione(); // [BOX] SD e orologio pronti: prima riga del diario
	static const char *suono = "/sistema/accensione.mp3";
	// Senza il file si tace: non e' un errore, e' un box senza suono di avvio.
	if (!gFSystem.exists(suono)) {
		return;
	}
	// Come una tessera di un brano solo: parte, finisce, il lettore torna fermo.
	AudioPlayer_SetPlaylist(suono, 0, SINGLE_TRACK, 0);
}

void Box_SuonaAvviso(const char *percorso) {
	if (percorso == nullptr || !gFSystem.exists(percorso)) {
		return;
	}
	// L'annuncio di ESPuino suona solo sopra qualcosa in riproduzione: a box
	// fermo resterebbe muto, quindi si parte come brano singolo.
	if (!AudioPlayer_PlayAnnouncement(percorso)) {
		AudioPlayer_SetPlaylist(percorso, 0, SINGLE_TRACK, 0);
	}
}

void ControlloGenitoriBox_Init(void) {
	Box_AlimentaLed(true);
	gVolumeMassimoGenitori = AudioPlayer_GetMaxVolumeSpeaker();
	gRegole = leggiRegole();
	static box::ControlloGenitori controllo(gRegole, leggiStato());
	gControllo = &controllo;
	Log_Println("Controllo genitori pronto", LOGLEVEL_NOTICE);
}

bool ControlloGenitoriBox_PuoPartire(const char *uid) {
	if (gControllo == nullptr) {
		Diario_Tessera(uid, "suona", true);
		return true;
	}
	const box::Decisione d = gControllo->tagAppoggiato(adesso(), uid, box::Tipo::Storia);
	applicaDecisione(d);

	if (d.esito != box::Esito::SoloMessaggio) {
		// Una storia nuova parte sempre a volume pieno: se la precedente era
		// stata sfumata, quel volume non se lo porta dietro.
		fermaDissolvenza();
		gDissolvenzaAttiva = d.dissolvenzaFinale && (gRegole.dissolvenzaSecondi > 0);
		if (gDissolvenzaAttiva) {
			gVolumePrimaDellaDissolvenza = AudioPlayer_GetCurrentVolume();
			Log_Printf(LOGLEVEL_NOTICE, "Controllo genitori: ultima storia concessa, sfumo gli ultimi %d s",
				gRegole.dissolvenzaSecondi);
		}
		Diario_Tessera(uid, d.dissolvenzaFinale ? "suona (ultima concessa)" : "suona", true);
		return true;
	}

	// Riposo: messaggio a volume basso, poi il box si addormenta.
	Diario_Tessera(uid, "fermata dalla nanna", false);
	applicaVolume(d.volumeMassimo);
	messaggioEPoiDormi();
	return false;
}

// Chiamata dal loop: guarda quanto manca alla fine e cala il volume.
void ControlloGenitoriBox_Cyclic(void) {
	Orologio_Cyclic(); // [BOX] ora dal DS3231, e DS3231 riallineato dal WiFi
	Diario_Cyclic();   // [BOX] rete del box aperta o chiusa
	controllaSonnoDopoMessaggio();
	if (!gDissolvenzaAttiva) {
		return;
	}
	const uint32_t durata = AudioPlayer_GetFileDuration();
	const uint32_t adessoSec = AudioPlayer_GetCurrentTime();
	// Durata sconosciuta (stream, file senza intestazione utile): non si
	// sfuma al buio, si lascia suonare.
	if (durata == 0 || adessoSec > durata) {
		return;
	}
	const uint32_t restano = durata - adessoSec;
	const uint32_t finestra = (uint32_t) gRegole.dissolvenzaSecondi;
	if (restano > finestra) {
		return;
	}
	// Lineare sul numero di passi del volume: basta, e si sente.
	const uint16_t voluto = (uint16_t) ((gVolumePrimaDellaDissolvenza * restano + finestra / 2) / finestra);
	if (voluto != AudioPlayer_GetCurrentVolume()) {
		AudioPlayer_SetCurrentVolume((uint8_t) voluto);
	}
}

bool ControlloGenitoriBox_PuoComandare(void) {
	if (gControllo == nullptr) {
		return true;
	}
	const box::Decisione d = gControllo->tastoPremuto(adesso());
	applicaDecisione(d);
	if (d.esito != box::Esito::SoloMessaggio) {
		// Una storia nuova parte sempre a volume pieno: se la precedente era
		// stata sfumata, quel volume non se lo porta dietro.
		fermaDissolvenza();
		gDissolvenzaAttiva = d.dissolvenzaFinale && (gRegole.dissolvenzaSecondi > 0);
		if (gDissolvenzaAttiva) {
			gVolumePrimaDellaDissolvenza = AudioPlayer_GetCurrentVolume();
			Log_Printf(LOGLEVEL_NOTICE, "Controllo genitori: ultima storia concessa, sfumo gli ultimi %d s",
				gRegole.dissolvenzaSecondi);
		}
		return true;
	}
	messaggioEPoiDormi();
	return false;
}

void ControlloGenitoriBox_TagTolto(const char *uid) {
	if (gControllo == nullptr) {
		return;
	}
	gControllo->tagTolto(adesso(), uid);
	salvaStato();
}

void ControlloGenitoriBox_StoriaFinita(void) {
	fermaDissolvenza();
	if (gControllo == nullptr) {
		return;
	}
	gControllo->storiaFinita(adesso());
	salvaStato();
}

// [BOX] C'e' almeno un MP3 in /nanna? Senza, la nanna non si attiva.
bool ControlloGenitoriBox_MessaggioNannaPronto(void) {
	File cartella = gFSystem.open(CARTELLA_NANNA);
	if (!cartella || !cartella.isDirectory()) {
		return false;
	}
	File file = cartella.openNextFile();
	while (file) {
		if (!file.isDirectory() && file.size() > 0 && box::eMessaggioNanna(file.name())) {
			return true;
		}
		file = cartella.openNextFile();
	}
	return false;
}

bool ControlloGenitoriBox_RiposoBloccato(void) {
	return gControllo != nullptr && gControllo->riposoBloccato(adesso());
}

bool ControlloGenitoriBox_OraNonAffidabile(void) {
	return !adesso().affidabile;
}

void ControlloGenitoriBox_NannaAdesso(int minuti) {
	if (gControllo == nullptr) {
		return;
	}
	gControllo->nannaAdesso(adesso(), minuti);
	salvaStato();
	Log_Printf(LOGLEVEL_NOTICE, "Controllo genitori: nanna per %d minuti (0 = fino al mattino)", minuti);
}

void ControlloGenitoriBox_AnnullaNanna(void) {
	if (gControllo == nullptr) {
		return;
	}
	gControllo->annullaNanna();
	salvaStato();
}

void ControlloGenitoriBox_SalvaRegole(const box::Regole &regole) {
	gRegole = regole;
	BloccoRegole blocco {VERSIONE_FORMATO, regole};
	gPrefsSettings.putBytes("genRegole", &blocco, sizeof(blocco));
	if (gControllo != nullptr) {
		gControllo->aggiornaRegole(gRegole);
	}
	// Il tetto del volume torna quello dei genitori finche' una fascia non
	// dice altro: la prossima decisione lo riallinea.
	gVolumeApplicato = -1;
	applicaVolume(gVolumeMassimoGenitori);
}

const box::Regole &ControlloGenitoriBox_Regole(void) {
	return gRegole;
}
