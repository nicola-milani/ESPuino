// [BOX] Diario del box: la parte senza Arduino.
//
// Compone le righe di /sistema/diario.csv, dice quando il file va
// svecchiato e traduce il motivo dell'accensione. Scrivere sulla microSD e
// contare le tessere sta in DiarioBox.cpp. Verifiche:
// firmware/moduli/prove/prove-diario.cpp (./firmware/prove.sh).
#pragma once

#include "Orologio.h"

#include <initializer_list>
#include <string>

namespace box {

// Un file non supera 1 MB; con il "vecchio" il diario non supera 2 MB.
constexpr long DIARIO_MAX_BYTE = 1024L * 1024L;

// Vero se il diario, grande `dimensione` byte, va svecchiato prima di
// scriverci ancora.
bool diarioDaSvecchiare(long dimensione);

// "AAAA-MM-GG hh:mm:ss;campo;campo...\n", oppure "ora?;..." se l'ora non e'
// affidabile. Un campo con ; o virgolette va fra virgolette; un a capo
// diventa uno spazio.
std::string rigaDiario(const DataOra &quando, bool oraAffidabile, std::initializer_list<std::string> campi);

// Fin dove e' arrivata l'accensione: un segnalino nella NVS, letto alla
// accensione successiva.
constexpr int FASE_NESSUNA = 0;     // mai scritto
constexpr int FASE_AVVIO = 1;       // setup cominciato
constexpr int FASE_ACCESO = 2;      // setup finito, box acceso
constexpr int FASE_SPEGNIMENTO = 3; // standby o riavvio cominciati

// Cosa dire nel diario della volta precedente ("" se non c'e' niente da dire).
std::string fasePrecedente(int fase);

// resetReason: esp_reset_reason_t; wakeupCause: esp_sleep_wakeup_cause_t.
std::string motivoAccensione(int resetReason, int wakeupCause);

} // namespace box
