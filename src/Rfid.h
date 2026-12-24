#pragma once

constexpr uint8_t cardIdSize = 4u;
constexpr uint8_t cardIdStringSize = (cardIdSize * 3u) + 1u;

extern char gCurrentRfidTagId[cardIdStringSize];

// [BOX] Quante tessere il box ha letto dall'accensione, compresa la stessa
// tessera riappoggiata mentre suona (che non passa dalla coda). La pagina
// "casa" lo usa per aprire la scheda della tessera appoggiata.
uint32_t Rfid_Letture(void);
void Rfid_ContaLettura(void);

// [BOX] task 4: conferma sonora della lettura di una tessera.
void Box_SuonoTessera(bool riconosciuta);

void Rfid_ResetOldRfid(void);
void Rfid_ResetLastTag(void);
// Reader-task internal: returns true once after Rfid_ResetLastTag() was called.
bool Rfid_ConsumeLastTagReset(void);
void Rfid_Init(void);
void Rfid_WakeupHandling(void);
void Rfid_StartTask(void);
void Rfid_Cyclic(void);
void Rfid_Exit(void);
void Rfid_TaskPause(void);
void Rfid_TaskResume(void);
void Rfid_TaskReset(void);
void Rfid_WakeupCheck(void);
void Rfid_PreferenceLookupHandler(void);
