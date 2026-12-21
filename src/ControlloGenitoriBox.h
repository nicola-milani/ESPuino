// ============================================================
//  ControlloGenitoriBox.h — innesto del task 6 in ESPuino
// ------------------------------------------------------------
//  Strato sottile fra ControlloGenitori (logica pura, provata
//  sul Mac) e il box vero: legge l'ora, salva lo stato in NVS,
//  limita il volume, riproduce il messaggio della nanna.
//
//  Tutto quello che si puo' decidere senza hardware sta
//  nell'altro file. Qui ci sono solo i fili.
// ============================================================
#pragma once

#include "ControlloGenitori.h"

// Accende o spegne l'alimentazione del LED di stato (va spenta prima del
// deep sleep: un WS2812 assorbe ~1 mA anche spento).
void Box_AlimentaLed(bool acceso);

// [BOX] Da chiamare subito prima del deep sleep: spegne il LED e tiene alto,
// col pull-up RTC, il tasto che sveglia (altrimenti galleggia e il box si
// risveglia da solo).
void Box_PrimaDelSonno(void);

// [BOX] Il registro esce dalla USB nativa (HWCDC). Se la USB e' collegata a
// un computer ma nessuno legge la porta, ogni scrittura aspettava fino a
// 100 ms e il box finiva per bloccarsi del tutto (16 dicembre 2026, al
// banco). Con attesa zero i messaggi che non trovano posto si perdono.
void Box_RegistroSenzaAttesa(void);

// [BOX] Suono di accensione: /sistema/accensione.mp3, se c'e', a fine avvio.
// ESPuino non ne ha uno, e PlayAnnouncement suona solo interrompendo un brano.
void Box_SuonoAccensione(void);

// [BOX] Suona un avviso di sistema: sopra quello che sta suonando (annuncio)
// oppure, a box fermo, come brano singolo. Senza il file si tace.
void Box_SuonaAvviso(const char *percorso);

// Carica regole e stato dalla memoria non volatile. Da chiamare in setup().
void ControlloGenitoriBox_Init(void);

// [BOX] Da chiamare nel loop: sfuma l'ultima storia concessa prima del
// riposo. La decisione se sfumare la prende la logica pura; qui si fa.
void ControlloGenitoriBox_Cyclic(void);

// Una statuina o un vinile e' stato appoggiato: si puo' riprodurre?
// Se no, fa partire il messaggio della nanna e poi manda il box a dormire.
bool ControlloGenitoriBox_PuoPartire(const char *uid);

// E' stato premuto un tasto del bambino: si puo' eseguire il comando?
bool ControlloGenitoriBox_PuoComandare(void);

// La statuina e' stata tolta (la storia resta in pausa, non consumata).
void ControlloGenitoriBox_TagTolto(const char *uid);

// La scaletta e' finita: da qui in poi il tentativo successivo e' bloccato.
void ControlloGenitoriBox_StoriaFinita(void);

// Per il display (task 2): luna e "E' ora di dormire".
bool ControlloGenitoriBox_RiposoBloccato(void);

// Per la web UI: l'ora del box non e' attendibile, il blocco e' al massimo.
bool ControlloGenitoriBox_OraNonAffidabile(void);

// Per la web UI: c'e' almeno un MP3 in /nanna. Senza, la nanna non si attiva.
bool ControlloGenitoriBox_MessaggioNannaPronto(void);

// "Nanna adesso" dalla web UI: minuti = 30/60/90, 0 = fino al mattino.
void ControlloGenitoriBox_NannaAdesso(int minuti);
void ControlloGenitoriBox_AnnullaNanna(void);

// Regole aggiornate dalla web UI: valgono dal tentativo successivo.
void ControlloGenitoriBox_SalvaRegole(const box::Regole &regole);
const box::Regole &ControlloGenitoriBox_Regole(void);
