// [BOX] Diario del box: la parte senza Arduino. Vedi Diario.h.
#include "Diario.h"

#include <cstdio>

namespace box {

bool diarioDaSvecchiare(long dimensione) {
	return dimensione >= DIARIO_MAX_BYTE;
}

static std::string campo(const std::string &testo) {
	std::string pulito;
	pulito.reserve(testo.size());
	bool virgolette = false;
	for (char c : testo) {
		if (c == '\n' || c == '\r') {
			c = ' ';
		}
		if (c == ';') {
			virgolette = true;
		}
		if (c == '"') {
			virgolette = true;
			pulito += '"';
		}
		pulito += c;
	}
	return virgolette ? "\"" + pulito + "\"" : pulito;
}

std::string rigaDiario(const DataOra &quando, bool oraAffidabile, std::initializer_list<std::string> campi) {
	std::string riga;
	if (oraAffidabile) {
		char data[24];
		snprintf(data, sizeof(data), "%04d-%02d-%02d %02d:%02d:%02d", quando.anno, quando.mese, quando.giorno,
			quando.ore, quando.minuti, quando.secondi);
		riga = data;
	} else {
		riga = "ora?";
	}
	for (const std::string &c : campi) {
		riga += ';';
		riga += campo(c);
	}
	riga += '\n';
	return riga;
}

std::string fasePrecedente(int fase) {
	switch (fase) {
		case FASE_AVVIO:
			return "la volta prima si e' bloccato durante l'avvio";
		case FASE_ACCESO:
			return "la volta prima era acceso: spento con l'interruttore o bloccato";
		default:
			return "";
	}
}

std::string motivoAccensione(int resetReason, int wakeupCause) {
	switch (resetReason) {
		case 1:
			return "interruttore";
		case 3:
			return "riavvio (aggiornamento o comando)";
		case 4:
			return "errore del firmware";
		case 5:
		case 6:
		case 7:
			return "firmware bloccato (watchdog)";
		case 8:
			if (wakeupCause == 2) {
				return "risveglio con play";
			}
			if (wakeupCause == 4) {
				return "risveglio programmato";
			}
			return "risveglio";
		case 9:
			return "calo di tensione";
		case 11:
			return "riavvio dalla USB";
		case 14:
			return "disturbo sull'alimentazione";
		default:
			return "motivo sconosciuto (" + std::to_string(resetReason) + ")";
	}
}

} // namespace box
