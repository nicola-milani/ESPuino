// [BOX] Diario del box sulla microSD (/sistema/diario.csv) e contatori
// delle tessere (NVS). La parte senza Arduino sta in Diario.h.
#pragma once

#include <Arduino.h>
#include <functional>

// All'inizio del setup: legge fin dove era arrivata l'accensione precedente
// e mette il segnalino "avvio".
void Diario_FaseAvvio(void);
// A fine setup: segnalino "acceso". La riga (motivo, cella, versione, volta
// precedente) si scrive dal Cyclic appena c'e' l'ora del DS3231.
void Diario_Accensione(void);
// Prima del deep sleep: perche' il box si addormenta.
void Diario_Standby(const char *motivo);
// Una tessera appoggiata: codice, cosa suona, esito ("suona", "fermata
// dalla nanna"...). Se suona, conta anche l'ascolto.
void Diario_Tessera(const char *uid, const char *esito, bool suona);
// Chi ha chiesto la rete del box: il prossimo "rete del box aperta" lo dice.
void Diario_MotivoRete(const char *motivo);
// Dal loop: si accorge di quando la rete del box si apre e si chiude.
void Diario_Cyclic(void);

// Per la pagina: le ultime righe (al massimo `byteMax`, anche dal file
// vecchio se il nuovo e' corto) e i contatori delle tessere.
String Diario_Ultimi(size_t byteMax);
void Diario_PerOgniContatore(std::function<void(const char *id, uint32_t volte, long long ultima)> fai);
