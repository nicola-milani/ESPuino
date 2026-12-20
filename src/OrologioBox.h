// [BOX] Orologio DS3231 della v0 (vedi OrologioBox.cpp).
#pragma once

// Da chiamare a ogni giro del loop: la prima volta prende l'ora dal DS3231,
// poi lo riallinea ogni volta che arriva l'ora dal WiFi.
void Orologio_Cyclic(void);
