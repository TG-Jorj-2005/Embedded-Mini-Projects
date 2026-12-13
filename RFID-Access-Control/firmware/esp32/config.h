/*
 * config.h - toate setarile care se pot modifica fara a umbla in logica programului
 * -----------------------------------------------------------------------------
 * Placa presupusa: ESP32 DevKit cu modul ESP32-WROOM-32 / WROOM-32E
 * (ESP32-DevKitC V4 sau "DOIT ESP32 DEVKIT V1"). In Arduino IDE: "ESP32 Dev Module".
 * Pentru alte variante (WROVER, S2, S3, C3) cititi docs/conexiuni.md, sectiunea
 * "Adaptari pentru alte placi".
 */
#ifndef CONFIG_H
#define CONFIG_H

#include <Arduino.h>

// ============================ 1. WI-FI ============================
// MOD_WIFI_AP : ESP32 isi creeaza propria retea Wi-Fi. Merge oriunde, fara router
//               (recomandat la laborator / prezentare). Pagina: http://192.168.4.1
// MOD_WIFI_STA: ESP32 se conecteaza la un router sau la hotspotul telefonului.
//               Adresa IP se vede in Serial Monitor. Ora se ia automat prin NTP.
//               Atentie: retelele WPA2-Enterprise (ex. eduroam) NU sunt suportate aici.
#define MOD_WIFI_AP  1
#define MOD_WIFI_STA 2
#define MOD_WIFI     MOD_WIFI_AP

// Reteaua creata de ESP32 in modul AP (parola WPA2: minim 8 caractere)
static const char* const AP_SSID   = "Acces-RFID-Demo";
static const char* const AP_PAROLA = "rfid-demo-2026";
static const uint8_t     AP_CANAL  = 6;

// Reteaua la care se conecteaza ESP32 in modul STA (folosite doar daca MOD_WIFI == MOD_WIFI_STA)
static const char* const STA_SSID   = "Hotspot-Telefon";
static const char* const STA_PAROLA = "parola-hotspot";

// Nume mDNS: http://acces-rfid.local (nu functioneaza pe toate sistemele; adresa IP merge mereu)
static const char* const NUME_MDNS = "acces-rfid";

// ============================ 2. INTERFATA WEB ============================
// Autentificare HTTP Basic. Schimbati parola inainte de prezentare.
// Atentie: prin HTTP simplu parola circula necriptata - vezi limitarile din docs.
static const char* const WEB_UTILIZATOR = "admin";
static const char* const WEB_PAROLA     = "rfid-admin-2026";

// ============================ 3. ORA ============================
// Fusul orar al Romaniei (EET/EEST, cu trecere la ora de vara) in format POSIX.
static const char* const FUS_ORAR     = "EET-2EEST,M3.5.0/3,M10.5.0/4";
static const char* const SERVER_NTP_1 = "ro.pool.ntp.org";
static const char* const SERVER_NTP_2 = "pool.ntp.org";

// ============================ 4. PINI ============================
// RC522 pe magistrala SPI implicita (VSPI) a ESP32. RC522 se alimenteaza la 3,3 V!
static const uint8_t PIN_RFID_SCK  = 18;
static const uint8_t PIN_RFID_MISO = 19;
static const uint8_t PIN_RFID_MOSI = 23;
static const uint8_t PIN_RFID_SS   = 5;   // pinul "SDA" de pe modulul RC522
static const uint8_t PIN_RFID_RST  = 22;

// Legatura UART cu Arduino (UART2 al ESP32). Pinii sunt dati EXPLICIT la begin():
// in nucleul 3.3.x, pinii impliciti ai Serial2 pe ESP32 sunt GPIO4/GPIO25, nu 16/17.
// GPIO16/17 sunt functiile U2RXD/U2TXD din tabelul IO_MUX (fisa ESP32) si sunt liberi
// doar pe modulele WROOM / SOLO-1 (pe WROVER sunt ocupati de PSRAM).
static const int8_t PIN_LEGATURA_RX = 16;  // <- D3 Arduino, PRIN DIVIZOR 1k/2k
static const int8_t PIN_LEGATURA_TX = 17;  // -> D2 Arduino (prin 1 kOhm in serie)
// ESP32 clasic are UART0 (USB), UART1, UART2. Pe ESP32-C3 (doar 2 UART) folositi Serial1.
// Nota: nucleul 3.3.x activeaza implicit pull-up-ul intern (~45 kOhm) pe pinul RX;
// cu divizorul 1k/2k nivelul LOW ramane ~0,05 V (vezi docs/conexiuni.md, sectiunea 4).
#define PORT_LEGATURA Serial2

// ============================ 5. TEMPORIZARI ============================
static const uint16_t      DURATA_DESCHIDERE_MS  = 3000;  // cat sta "usa" deschisa (500..10000)
static const unsigned long PAUZA_DUPA_CARD_MS    = 1000;  // nu citim alt card imediat dupa decizie
static const unsigned long PAUZA_ACELASI_CARD_MS = 3000;  // acelasi UID este ignorat atat timp
static const unsigned long INTERVAL_PING_MS      = 2000;  // PING dupa 2 s fara alta transmisie
static const unsigned long TIMEOUT_ACK_MS        = 300;   // asteptare confirmare per incercare
static const uint8_t       NR_MAX_INCERCARI      = 3;     // 1 transmisie + 2 retransmisii
static const uint8_t       PING_RATATE_MAX       = 3;     // apoi legatura e declarata pierduta
static const unsigned long INTERVAL_RC522_OK_MS     = 30000;  // verificare periodica cititor
static const unsigned long INTERVAL_RC522_EROARE_MS = 5000;   // reincercare cand cititorul lipseste
static const unsigned long INTERVAL_RECONECTARE_WIFI_MS = 15000;
static const bool          AFISEAZA_PING = false;  // true = afiseaza PING/ACK in Serial Monitor

// ============================ 6. JURNAL ============================
// Fisierul /jurnal.csv din LittleFS; la depasire devine /jurnal_vechi.csv (rotatie).
static const size_t  JURNAL_DIMENSIUNE_MAX = 32 * 1024;  // octeti per fisier
static const uint8_t JURNAL_LINII_RAM      = 40;         // ultimele evenimente afisate pe pagina
// Cel putin cat cea mai lunga linie posibila (202 caractere cu '\0'; calculul si
// verificarea la compilare sunt in jurnal.cpp). Cu 160, compilatorul ESP32 a semnalat
// -Wformat-truncation: sfarsitul campului "detalii" putea fi taiat.
static const size_t  JURNAL_LUNGIME_LINIE  = 208;

// ============================ 7. LISTA INITIALA DE CARDURI ============================
// Formatul UID: octeti hexa separati prin ':' (ca in Serial Monitor / pagina web).
// Primul card e cel inrolat pe montajul real; al doilea e doar un EXEMPLU de format
// (UID de 7 octeti).
// Lista de mai jos se copiaza O SINGURA DATA, la prima pornire, in fisierul
// /carduri.csv din flash. De atunci cardurile se administreaza din pagina web
// (sectiunea "Carduri si acces": Da acces / Ia accesul / Sterge) sau din consola
// (comenzile acces, adauga, sterge-card). Daca modificati lista de aici dupa prima
// pornire, scrieti "reseteaza-carduri" in Serial Monitor ca sa o aplicati.
struct CardAutorizat {
  const char* uid;
  const char* nume;
};

static const CardAutorizat CARDURI_AUTORIZATE[] = {
  {"29:02:63:06", "Card autorizat 1 (inrolat 25.11.2026)"},
  {"04:11:22:33:44:55:66", "Breloc exemplu 2 (UID de 7 octeti)"},
};
static const size_t NR_CARDURI_AUTORIZATE =
    sizeof(CARDURI_AUTORIZATE) / sizeof(CARDURI_AUTORIZATE[0]);

#endif  // CONFIG_H
