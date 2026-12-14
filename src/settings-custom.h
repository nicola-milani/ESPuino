// clang-format off
// ============================================================
//  settings-custom.h — pin del nostro box (HAL 99)
// ------------------------------------------------------------
//  La copia buona sta in boxaudiobimbo/firmware/config/ e arriva nel fork
//  con ./firmware/applica-config.sh. Fonte dei numeri: hardware/pinout.md.
//  Scheda: ESP32-S3-DevKitC-1 N16R8 (la 1.0).
//
//  Con -DBOX_V0 (ambiente boxstorie-v0) i pin sono quelli della v0:
//  Freenove ESP32-S3 WROOM CAM N16R8, lettore RC522, volume su due tasti,
//  cuffie sul PJ-392, LED della Freenove. Le differenze stanno nei blocchi
//  #ifdef BOX_V0; tutto il resto vale per tutte e due.
//
//  Da evitare su questa scheda: 35-37 (PSRAM octal), 19-20 (USB nativa),
//  3/45/46 (strapping). GPIO0 e' strapping ma e' il tasto BOOT, e lo
//  usiamo apposta come tasto genitori.
// ============================================================

#ifndef __ESPUINO_SETTINGS_CUSTOM_H__
    #define __ESPUINO_SETTINGS_CUSTOM_H__
    #include "Arduino.h"

    // ---------------- microSD (SD_MMC 1 bit) ----------------
    // Sull'ESP32-S3 i pin di SD_MMC passano dalla matrice GPIO e il core
    // Arduino non ne assegna nessuno per la variante esp32s3: senza una
    // SD_MMC.setPins() la scheda non si monta e basta. Questi tre nomi
    // sono nostri e li legge SdCard.cpp (modifica marcata [BOX]).
    #define BOX_SD_CLK                      39
    #define BOX_SD_CMD                      38
    #define BOX_SD_D0                       40

    // ---------------- lettore NFC (SPI dedicato) ----------------
    // 1.0: PN5180. v0: RC522, stessi quattro fili SPI; il suo RST e' RST_PIN.
    #ifdef BOX_V0
        #define RST_PIN                     12          // RST dell'RC522
    #else
        #define RST_PIN                     99          // dummy, richiesto da ESPuino
    #endif
    #define RFID_CS                         11
    #define RFID_MOSI                        9
    #define RFID_MISO                       10
    #define RFID_SCK                         8

    #if defined(RFID_READER_TYPE_RUNTIME) && defined(BOX_V0)
        // L'RC522 non ha BUSY e senza LPCD l'IRQ non serve: non collegati.
        #define RFID_BUSY                   99
        #define RFID_RST                    99
        #define RFID_IRQ                    99
    #elif defined(RFID_READER_TYPE_RUNTIME)
        #define RFID_BUSY                   41
        #define RFID_RST                    48          // verificare il LED RGB sulla DevKitC-1
        #define RFID_IRQ                     1          // deve essere un GPIO RTC (0-21): sveglia dal deep sleep
    #endif

    // ---------------- audio I2S ----------------
    #define I2S_DOUT                         6
    #define I2S_BCLK                         4
    #define I2S_LRC                          5

    // Abilitazione dell'amplificatore: basso = ampli spento (niente "toc")
    #define GPIO_PA_EN                      18

    // ---------------- tasti ----------------
    // 99 = disabilitato. Nessuna azione lunga, nessuna combinazione:
    // le azioni sono in settings-override.h.
    // Fronte, da sinistra: "da capo" (blu), "il prossimo" (verde),
    // play/pausa (rosa, piu' grande). Retro: tasto genitori nel pozzetto.
    #define PAUSEPLAY_BUTTON                21          // play/pausa (GPIO RTC: sveglia il box)
    #define NEXT_BUTTON                     47          // "il prossimo"
    #define BUTTON_4                        17          // "da capo" (azione: CMD_FIRSTTRACK)
    #define BUTTON_5                         0          // tasto genitori (in parallelo a BOOT)
    #ifdef BOX_V0
        // Niente manopola: volume - e + sono due tasti ai lati
        // dell'altoparlante, sui pin che nella 1.0 sono dell'encoder.
        // Usano gli slot liberi 1 e 3 (azioni in settings-override.h).
        #define PREVIOUS_BUTTON             14          // volume -
        #define ROTARYENCODER_BUTTON        15          // volume +
    #else
        #define PREVIOUS_BUTTON             99
        #define ROTARYENCODER_BUTTON        99          // la pressione dell'encoder non e' collegata
    #endif

    // Risveglio dal deep sleep: play/pausa, che e' su un GPIO RTC ed e' il
    // tasto che un bambino preme per primo quando il box e' addormentato.
    // L'altro risveglio e' l'appoggio della tessera, via RFID_IRQ (LPCD).
    #define WAKEUP_BUTTON                   PAUSEPLAY_BUTTON

    // ---------------- I2C ----------------
    // ESPuino accende sempre il secondo bus I2C quando c'e' la selezione del
    // lettore a runtime (gli serve per l'MFRC522 via I2C), quindi questi due
    // nomi devono esistere. Ci attacchiamo il DS3231.
    // Sono i pin di UART0: i log escono dalla USB nativa.
    #if defined(I2C_2_ENABLE) && defined(BOX_V0)
        // Nella v0 non c'e' niente in I2C, ma il bus si apre lo stesso. Non
        // su 43/44: sulla Freenove sono la seriale del suo convertitore USB.
        #define ext_IIC_DATA                41         // SDA, non collegato
        #define ext_IIC_CLK                 42         // SCL, non collegato
    #elif defined(I2C_2_ENABLE)
        #define ext_IIC_DATA                43         // SDA
        #define ext_IIC_CLK                 44         // SCL
    #endif

    // ---------------- misura della batteria ----------------
    #ifdef MEASURE_BATTERY_VOLTAGE
        #define VOLTAGE_READ_PIN             7
        constexpr float s_offsetVoltage = 0.00;         // taratura vera dalla web UI, nel task 1
        #ifdef BOX_V0
            // Conta solo il rapporto: le due resistenze misurate il 13
            // dicembre, in centinaia di ohm (98,3 e 100,6 kOhm).
            constexpr uint16_t rdiv1 = 983;             // verso il + della cella, dopo l'interruttore
            constexpr uint16_t rdiv2 = 1006;            // verso massa
        #else
            constexpr uint16_t rdiv1 = 100;             // kOhm verso VBAT
            constexpr uint16_t rdiv2 = 100;             // kOhm verso massa
        #endif
        constexpr adc_attenuation_t inputAttenuation = ADC_11db;
    #endif

    // ---------------- manopola del volume ----------------
    // Encoder EC11 con scatti (25 ottobre): sostituisce il cursore a slitta,
    // che ESPuino non sapeva leggere e che teneva 330 uA sempre accesi.
    // Nomi di ESPuino: vanno insieme a USEROTARY_ENABLE in settings-override.h.
    #ifndef BOX_V0
        #define ROTARYENCODER_CLK           14
        #define ROTARYENCODER_DT            15
    #endif
    // ---------------- LED di stato ----------------
    // Un WS2812 dietro una finestrella sul fronte: batteria al risveglio,
    // WiFi, modalita' configurazione, conferma del tag. Quanti LED si
    // imposta dalla web UI; a noi ne basta uno.
    // L'alimentazione passa da un GPIO perche' un WS2812 assorbe ~1 mA
    // anche spento, e il deep sleep deve stare sotto il milliampere.
    #if defined(BOX_V0) && defined(BOX_BANCO)
        // Al banco il LED sotto il coperchio non c'e': quello della scheda.
        #define LED_PIN                     48
    #elif defined(BOX_V0)
        // Un WS2812 singolo sotto il coperchio, alimentato dal 3,3 V (cosi'
        // il segnale a 3,3 V basta). Quello della Freenove, sul 48, sta
        // dentro il box e non si vedrebbe: resta spento.
        #define LED_PIN                     13
    #else
        #define LED_PIN                     12
        #define BOX_LED_PWR                 13
    #endif

    // ---------------- cuffie (solo v0) ----------------
    // PCM5102A sugli stessi tre fili I2S del MAX98357, jack PJ-392 col suo
    // interruttore. Con la spina dentro il contatto si apre e il pin sale
    // (pull-up interno): DETECT_HP_ON_HIGH in settings-override.h. ESPuino
    // allora abbassa GPIO_PA_EN e l'altoparlante tace.
    #ifdef BOX_V0
        #define HP_DETECT                   16
    #endif

    // GPIO 2, 16 e 42 liberi: 2 e 42 erano del cursore a slitta (tolto il
    // 25 ottobre), 16 era del display. Uno dei tre diventa HP_DETECT se
    // un domani arriva il jack cuffie.
#endif
