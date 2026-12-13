/*
 * Sistem de control al accesului cu autentificare RFID si monitorizare Wi-Fi
 * Firmware pentru ESP32 DevKit (ESP32-WROOM-32) - "decidentul"
 * -----------------------------------------------------------------------------
 * Rol:
 *   - citeste cardurile cu RC522 (SPI);
 *   - verifica LOCAL UID-ul in lista de carduri (carduri.*, administrata din pagina web);
 *   - trimite catre Arduino GRANT sau DENY prin UART si asteapta confirmarea;
 *   - jurnalizeaza evenimentele in flash (LittleFS);
 *   - ofera o pagina web de monitorizare prin Wi-Fi.
 * Accesul functioneaza si fara Wi-Fi: decizia nu depinde de retea.
 *
 * Fisierele schitei:
 *   esp32.ino       setup/loop, masina de stari a accesului, Wi-Fi, consola seriala
 *   config.h        setari (Wi-Fi, parola web, pini, temporizari, lista initiala de carduri)
 *   carduri.*       lista cardurilor si dreptul de acces, salvata in flash (/carduri.csv)
 *   protocol.h      formatul cadrelor UART (identic cu cel de pe Arduino)
 *   legatura.*      transmisie cu confirmare, retransmisii, heartbeat
 *   jurnal.*        jurnal in RAM + flash, contor de porniri
 *   server_web.*    rutele HTTP;  pagina_web.h  pagina HTML
 *   stare_sistem.h  contori afisati pe pagina
 *
 * Biblioteci: MFRC522 (GithubCommunity, din Library Manager); restul (WiFi, WebServer,
 * LittleFS, Preferences, ESPmDNS, SPI) vin cu pachetul "esp32 by Espressif Systems".
 *
 * Consola (Serial Monitor 115200 baud, terminator "Newline"): scrieti "ajutor".
 */

#include <Arduino.h>
#include <SPI.h>
#include <MFRC522.h>
#include <WiFi.h>
#include <ESPmDNS.h>
#include <esp_system.h>
#include <time.h>

#include "config.h"
#include "protocol.h"
#include "stare_sistem.h"
#include "legatura.h"
#include "jurnal.h"
#include "carduri.h"
#include "server_web.h"

#if MOD_WIFI != MOD_WIFI_AP && MOD_WIFI != MOD_WIFI_STA
#error "MOD_WIFI trebuie sa fie MOD_WIFI_AP sau MOD_WIFI_STA (config.h)"
#endif

// ============================ OBIECTE GLOBALE ============================
MFRC522 rfid(PIN_RFID_SS, PIN_RFID_RST);
LegaturaArduino legatura;
StareSistem sistem;

// ============================ MASINA DE STARI A ACCESULUI ============================
// VERIFICARE este o stare de trecere instantanee (cautarea in lista), tratata in
// aceeasi functie cu citirea cardului.
enum StareAcces : uint8_t { ASTEPTARE_CARD, ASTEPTARE_CONFIRMARE, PAUZA };
static StareAcces stareAcces = ASTEPTARE_CARD;
static unsigned long tStareAcces = 0;

// Contextul cererii curente. Numele si motivul se copiaza: lista de carduri se poate
// schimba din pagina web cat timp asteptam confirmarea de la Arduino.
static char uidCurent[CARD_LUNGIME_UID] = "";
static char numeCurent[CARD_LUNGIME_NUME] = "";
static char motivRefuz[80] = "";

// Anti-repetare: acelasi card ignorat PAUZA_ACELASI_CARD_MS
static char uidAnterior[32] = "";
static unsigned long tUidAnterior = 0;

static unsigned long tVerificareRc522 = 0;

// Wi-Fi
static bool wifiOpritManual = false;
static bool wifiConectatAnterior = false;
static bool mdnsPornit = false;
#if MOD_WIFI == MOD_WIFI_STA
static bool ntpPornit = false;
static unsigned long tVerificareWifi = 0;
static unsigned long tReconectareWifi = 0;
#endif

// Consola seriala (incape "adauga <UID de 10 octeti> <nume de 40 de caractere>")
static char bufConsola[96];
static uint8_t lungConsola = 0;

// ============================ FUNCTII AJUTATOARE ============================
static const char* motivPornire() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON:   return "alimentare/EN";
    case ESP_RST_EXT:       return "reset_extern";
    case ESP_RST_SW:        return "software";
    case ESP_RST_PANIC:     return "eroare_fatala";
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT:       return "watchdog";
    case ESP_RST_BROWNOUT:  return "brownout";
    case ESP_RST_DEEPSLEEP: return "deep_sleep";
    default:                return "necunoscut";
  }
}

static void uidLaText(const MFRC522::Uid& uid, char* out, size_t cap) {
  size_t p = 0;
  out[0] = '\0';
  for (byte i = 0; i < uid.size && p + 3 < cap; i++) {
    p += snprintf(out + p, cap - p, i ? ":%02X" : "%02X", uid.uidByte[i]);
  }
}

static void seteazaUltim(const char* uid, const char* rezultat) {
  strlcpy(sistem.ultimUid, uid, sizeof(sistem.ultimUid));
  strlcpy(sistem.ultimRezultat, rezultat, sizeof(sistem.ultimRezultat));
}

// Citeste registrul VersionReg (37h) al MFRC522. Fisa NXP (Rev. 3.9, tabelele 131-132):
// 0x91 = versiunea 1.0, 0x92 = versiunea 2.0. Biblioteca MFRC522 recunoaste si 0x88
// ("clone") si 0x12 ("counterfeit chip"). 0x00 sau 0xFF = comunicatie SPI esuata.
static void verificaRc522(bool laPornire) {
  uint8_t v = rfid.PCD_ReadRegister(MFRC522::VersionReg);
  bool ok = (v != 0x00 && v != 0xFF);
  if (!ok) {  // incercam o reinitializare (ex. dupa un contact imperfect)
    rfid.PCD_Init();
    v = rfid.PCD_ReadRegister(MFRC522::VersionReg);
    ok = (v != 0x00 && v != 0xFF);
  }
  if (laPornire || ok != sistem.rc522Ok) {
    char d[48];
    snprintf(d, sizeof(d), "registru versiune = 0x%02X", v);
    jurnalAdauga(ok ? "RC522_OK" : "RC522_EROARE", nullptr, d);
  }
  sistem.rc522Ok = ok;
  sistem.rc522Versiune = v;
}

static void intraInPauza() {
  stareAcces = PAUZA;
  tStareAcces = millis();
}

// ============================ EVENIMENTE DE LA LEGATURA UART ============================
static void laEvenimentLegatura(EvenimentLegatura ev, TipMesaj tip, uint16_t seq) {
  char d[128];  // nume de card (40) sau motiv de refuz (79) + text explicativ
  switch (ev) {
    case EV_COMANDA_CONFIRMATA:
      if (stareAcces != ASTEPTARE_CONFIRMARE) break;
      if (tip == TIP_GRANT) {
        sistem.acordate++;
        seteazaUltim(uidCurent, "ACORDAT");
        jurnalAdauga("ACCES_ACORDAT", uidCurent, numeCurent);
      } else {
        sistem.refuzate++;
        seteazaUltim(uidCurent, "REFUZAT");
        jurnalAdauga("ACCES_REFUZAT", uidCurent, motivRefuz);
      }
      intraInPauza();
      break;

    case EV_COMANDA_ESUATA:
      if (stareAcces != ASTEPTARE_CONFIRMARE) break;
      if (tip == TIP_GRANT) {
        // Fail-secure: fara confirmare de la Arduino nu consideram usa deschisa.
        sistem.esuate++;
        seteazaUltim(uidCurent, "ESUAT");
        snprintf(d, sizeof(d), "%s - Arduino nu a confirmat, usa ramane blocata", numeCurent);
        jurnalAdauga("ACCES_ESUAT", uidCurent, d);
      } else {
        sistem.refuzate++;
        seteazaUltim(uidCurent, "REFUZAT");
        snprintf(d, sizeof(d), "%s, semnalizare neconfirmata", motivRefuz);
        jurnalAdauga("ACCES_REFUZAT", uidCurent, d);
      }
      intraInPauza();
      break;

    case EV_ARDUINO_PORNIT:
      jurnalAdauga("ARDUINO_PORNIT", nullptr, "mesaj READY primit");
      break;

    case EV_USA_BLOCATA:
      snprintf(d, sizeof(d), "dupa comanda seq=%u", (unsigned)seq);
      jurnalAdauga("USA_BLOCATA", nullptr, d);
      break;

    case EV_LEGATURA_PIERDUTA:
      jurnalAdauga("LEGATURA_PIERDUTA", nullptr, "Arduino nu raspunde pe UART");
      break;

    case EV_LEGATURA_OK:
      jurnalAdauga("LEGATURA_OK", nullptr, "Arduino raspunde pe UART");
      break;
  }
}

// ============================ ACCES (RFID) ============================
static void ruleazaAcces() {
  unsigned long acum = millis();
  switch (stareAcces) {
    case ASTEPTARE_CARD: {
      if (!sistem.rc522Ok) return;
      if (!rfid.PICC_IsNewCardPresent()) return;
      if (!rfid.PICC_ReadCardSerial()) return;

      char uid[32];
      uidLaText(rfid.uid, uid, sizeof(uid));
      rfid.PICC_HaltA();       // cardul nu mai raspunde pana iese din camp
      rfid.PCD_StopCrypto1();

      if (strcmp(uid, uidAnterior) == 0 && acum - tUidAnterior < PAUZA_ACELASI_CARD_MS) {
        return;  // acelasi card, prea repede: ignorat
      }
      strlcpy(uidAnterior, uid, sizeof(uidAnterior));
      tUidAnterior = acum;

      // --- VERIFICARE (instantanee, locala, fara retea) ---
      // Trei cazuri: card cu acces, card din lista fara acces (blocat), card necunoscut.
      int idx = carduriCauta(uid);
      const Card* card = (idx >= 0) ? carduriLa((size_t)idx) : nullptr;
      bool autorizat = card && card->acces;
      strlcpy(uidCurent, uid, sizeof(uidCurent));
      strlcpy(numeCurent, card ? card->nume : "", sizeof(numeCurent));
      if (card) {
        snprintf(motivRefuz, sizeof(motivRefuz), "card fara acces: %s", card->nume);
      } else {
        strlcpy(motivRefuz, "card neautorizat", sizeof(motivRefuz));
      }
      if (!autorizat) strlcpy(sistem.ultimRefuzat, uid, sizeof(sistem.ultimRefuzat));
      Serial.printf("[RFID] Card %s -> %s%s%s\n", uid,
                    autorizat ? "AUTORIZAT (" : (card ? "FARA ACCES (" : "NECUNOSCUT"),
                    numeCurent, card ? ")" : "");

      bool trimis = autorizat ? legatura.trimiteComanda(TIP_GRANT, DURATA_DESCHIDERE_MS)
                              : legatura.trimiteComanda(TIP_DENY, 0);
      if (!trimis) {
        jurnalAdauga("EROARE_INTERNA", uid, "o comanda anterioara asteapta confirmare");
        intraInPauza();
        return;
      }
      stareAcces = ASTEPTARE_CONFIRMARE;
      tStareAcces = acum;
      break;
    }

    case ASTEPTARE_CONFIRMARE:
      // Iesirea din aceasta stare se face in laEvenimentLegatura(): legatura
      // garanteaza un raspuns (ACK sau esec) in cel mult NR_MAX_INCERCARI x TIMEOUT_ACK_MS.
      break;

    case PAUZA:
      if (acum - tStareAcces >= PAUZA_DUPA_CARD_MS) stareAcces = ASTEPTARE_CARD;
      break;
  }
}

static void verificarePeriodicaRc522() {
  unsigned long interval = sistem.rc522Ok ? INTERVAL_RC522_OK_MS : INTERVAL_RC522_EROARE_MS;
  if (stareAcces == ASTEPTARE_CARD && millis() - tVerificareRc522 >= interval) {
    tVerificareRc522 = millis();
    verificaRc522(false);
  }
}

// ============================ WI-FI ============================
static void pornesteMdns() {
  if (mdnsPornit) return;
  if (MDNS.begin(NUME_MDNS)) {
    MDNS.addService("http", "tcp", 80);
    mdnsPornit = true;
    Serial.printf("[WIFI] mDNS: http://%s.local\n", NUME_MDNS);
  }
}

static void wifiPorneste() {
  wifiOpritManual = false;
#if MOD_WIFI == MOD_WIFI_AP
  WiFi.mode(WIFI_AP);
  bool ok = WiFi.softAP(AP_SSID, AP_PAROLA, AP_CANAL);
  char d[80];
  snprintf(d, sizeof(d), "AP '%s', IP %s", AP_SSID, WiFi.softAPIP().toString().c_str());
  jurnalAdauga(ok ? "WIFI_AP_PORNIT" : "WIFI_EROARE", nullptr, d);
  if (ok) pornesteMdns();
#else
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(STA_SSID, STA_PAROLA);  // neblocant: conectarea continua in fundal
  tReconectareWifi = millis();
  Serial.printf("[WIFI] Conectare la '%s'...\n", STA_SSID);
#endif
}

static void wifiOpreste() {
  if (mdnsPornit) {
    MDNS.end();
    mdnsPornit = false;
  }
  WiFi.mode(WIFI_OFF);
  wifiOpritManual = true;
  wifiConectatAnterior = false;
  jurnalAdauga("WIFI_OPRIT", nullptr, "comanda din consola (test)");
}

// Doar pentru modul STA: urmareste conectarea si reincearca periodic. Nu blocheaza.
static void wifiActualizeaza() {
#if MOD_WIFI == MOD_WIFI_STA
  if (wifiOpritManual) return;
  unsigned long acum = millis();
  if (acum - tVerificareWifi < 1000) return;
  tVerificareWifi = acum;

  bool conectat = (WiFi.status() == WL_CONNECTED);
  if (conectat && !wifiConectatAnterior) {
    char d[80];
    snprintf(d, sizeof(d), "retea '%s', IP %s, %d dBm", STA_SSID,
             WiFi.localIP().toString().c_str(), WiFi.RSSI());
    jurnalAdauga("WIFI_CONECTAT", nullptr, d);
    if (!ntpPornit) {  // pornim sincronizarea orei abia cand avem retea
      configTzTime(FUS_ORAR, SERVER_NTP_1, SERVER_NTP_2);
      ntpPornit = true;
    }
    pornesteMdns();
  } else if (!conectat && wifiConectatAnterior) {
    jurnalAdauga("WIFI_DECONECTAT", nullptr, "accesul RFID continua local");
    tReconectareWifi = acum;
  }
  wifiConectatAnterior = conectat;

  if (!conectat && acum - tReconectareWifi >= INTERVAL_RECONECTARE_WIFI_MS) {
    tReconectareWifi = acum;
    Serial.println("[WIFI] Reincercare conectare...");
    // In nucleul 3.3.x, WiFi.disconnect() asteapta cel mult 100 ms (timeoutLength implicit);
    // o data la 15 s, doar cat timp reteaua lipseste - acceptabil pentru citirea cardurilor.
    WiFi.disconnect();
    WiFi.begin(STA_SSID, STA_PAROLA);
  }
#endif
}

// ============================ CONSOLA SERIALA ============================
static void afiseazaAjutor() {
  Serial.println();
  Serial.println("Comenzi (Serial Monitor, terminator 'Newline'):");
  Serial.println("  ajutor          aceasta lista");
  Serial.println("  stare           starea sistemului");
  Serial.println("  carduri         lista cardurilor si dreptul de acces");
  Serial.println("  acces <UID> da|nu       da sau ia accesul unui card din lista");
  Serial.println("  adauga <UID> <nume>     adauga un card (cu acces)");
  Serial.println("  sterge-card <UID>       scoate cardul din lista");
  Serial.println("  reseteaza-carduri       lista revine la CARDURI_AUTORIZATE din config.h");
  Serial.println("  jurnal          ultimele evenimente");
  Serial.println("  sterge-jurnal   sterge jurnalul din flash");
  Serial.println("  wifi off        opreste Wi-Fi (test: accesul trebuie sa mearga in continuare)");
  Serial.println("  wifi on         reporneste Wi-Fi");
  Serial.println("  raw <text>      trimite text brut catre Arduino (test cadre invalide)");
  Serial.println();
}

static void afiseazaStare() {
  const StatisticiLegatura& st = legatura.statistici();
  char ora[24];
  jurnalOraCurenta(ora, sizeof(ora));
  Serial.printf("Pornire #%lu (%s), functioneaza de %lu s, ora: %s\n",
                (unsigned long)jurnalNumarPornire(), sistem.motivPornire,
                (unsigned long)(millis() / 1000), ora);
  Serial.printf("RC522: %s (0x%02X) | Legatura Arduino: %s\n", sistem.rc522Ok ? "OK" : "EROARE",
                sistem.rc522Versiune, legatura.conectat() ? "OK" : "PIERDUTA");
#if MOD_WIFI == MOD_WIFI_AP
  Serial.printf("Wi-Fi: AP '%s' %s, IP %s, clienti: %d\n", AP_SSID,
                wifiOpritManual ? "OPRIT" : "activ", WiFi.softAPIP().toString().c_str(),
                wifiOpritManual ? 0 : WiFi.softAPgetStationNum());
#else
  Serial.printf("Wi-Fi: STA '%s' %s, IP %s\n", STA_SSID,
                WiFi.status() == WL_CONNECTED ? "conectat" : (wifiOpritManual ? "OPRIT" : "neconectat"),
                WiFi.localIP().toString().c_str());
#endif
  Serial.printf("Acces: %lu acordate, %lu refuzate, %lu esuate\n", (unsigned long)sistem.acordate,
                (unsigned long)sistem.refuzate, (unsigned long)sistem.esuate);
  Serial.printf("UART: %lu cadre trimise, %lu retransmisii, %lu comenzi esuate, %lu NAK, %lu invalide\n",
                (unsigned long)st.cadreTrimise, (unsigned long)st.retransmisii,
                (unsigned long)st.comenziEsuate, (unsigned long)st.nakPrimite,
                (unsigned long)st.cadreInvalide);
  Serial.printf("Jurnal in flash: %s, %u / %u octeti\n", jurnalFlashDisponibil() ? "da" : "NU",
                (unsigned)jurnalFlashFolosit(), (unsigned)jurnalFlashTotal());
}

static void executaComanda(char* cmd) {
  while (*cmd == ' ') cmd++;
  if (*cmd == '\0') return;

  if (strcmp(cmd, "ajutor") == 0 || strcmp(cmd, "help") == 0) {
    afiseazaAjutor();
  } else if (strcmp(cmd, "stare") == 0) {
    afiseazaStare();
  } else if (strcmp(cmd, "carduri") == 0) {
    carduriAfiseaza(Serial);
  } else if (strncmp(cmd, "acces ", 6) == 0) {
    char* uid = cmd + 6;
    char* val = strrchr(uid, ' ');
    if (!val || (strcmp(val + 1, "da") != 0 && strcmp(val + 1, "nu") != 0)) {
      Serial.println("Folosire: acces <UID> da|nu");
      return;
    }
    *val = '\0';
    bool acces = strcmp(val + 1, "da") == 0;
    RezultatCard r = carduriSeteazaAcces(uid, acces);
    if (r == CARD_OK) jurnalAdauga(acces ? "CARD_ACCES_DAT" : "CARD_ACCES_LUAT", uid, "din consola seriala");
    Serial.printf("acces %s: %s\n", acces ? "da" : "nu", carduriTextRezultat(r));
  } else if (strncmp(cmd, "adauga ", 7) == 0) {
    char* uid = cmd + 7;
    char* nume = strchr(uid, ' ');
    if (!nume) {
      Serial.println("Folosire: adauga <UID> <nume>");
      return;
    }
    *nume++ = '\0';
    RezultatCard r = carduriAdauga(uid, nume);
    if (r == CARD_OK) jurnalAdauga("CARD_ADAUGAT", uid, nume);
    Serial.printf("adauga: %s\n", carduriTextRezultat(r));
  } else if (strncmp(cmd, "sterge-card ", 12) == 0) {
    RezultatCard r = carduriSterge(cmd + 12);
    if (r == CARD_OK) jurnalAdauga("CARD_STERS", cmd + 12, "din consola seriala");
    Serial.printf("sterge-card: %s\n", carduriTextRezultat(r));
  } else if (strcmp(cmd, "reseteaza-carduri") == 0) {
    carduriReseteaza();
    jurnalAdauga("CARDURI_RESETATE", nullptr, "lista din config.h (consola seriala)");
    carduriAfiseaza(Serial);
  } else if (strcmp(cmd, "jurnal") == 0) {
    jurnalAfiseaza(Serial);
  } else if (strcmp(cmd, "sterge-jurnal") == 0) {
    jurnalSterge();
    jurnalAdauga("JURNAL_STERS", nullptr, "din consola seriala");
  } else if (strcmp(cmd, "wifi off") == 0) {
    if (!wifiOpritManual) wifiOpreste();
  } else if (strcmp(cmd, "wifi on") == 0) {
    if (wifiOpritManual) wifiPorneste();
  } else if (strncmp(cmd, "raw ", 4) == 0) {
    legatura.trimiteBrut(cmd + 4);
  } else {
    Serial.printf("Comanda necunoscuta: '%s'. Scrieti 'ajutor'.\n", cmd);
  }
}

static void consolaActualizeaza() {
  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c == '\r') continue;
    if (c == '\n') {
      bufConsola[lungConsola] = '\0';
      lungConsola = 0;
      executaComanda(bufConsola);
    } else if (lungConsola < sizeof(bufConsola) - 1) {
      bufConsola[lungConsola++] = c;
    }
  }
}

// ============================ SETUP / LOOP ============================
void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println();
  Serial.println("=== Sistem de control al accesului RFID - ESP32 ===");

  // Fusul orar trebuie setat inainte de orice afisare a orei (NTP sau ora din browser).
  setenv("TZ", FUS_ORAR, 1);
  tzset();

  jurnalInit();
  carduriInit();  // dupa jurnalInit(): lista se citeste din LittleFS
  strlcpy(sistem.motivPornire, motivPornire(), sizeof(sistem.motivPornire));
  char d[80];
  snprintf(d, sizeof(d), "motiv: %s, carduri cu acces: %u din %u", sistem.motivPornire,
           (unsigned)carduriCuAcces(), (unsigned)carduriNumar());
  jurnalAdauga("PORNIRE", nullptr, d);

  // RC522 pe SPI
  SPI.begin(PIN_RFID_SCK, PIN_RFID_MISO, PIN_RFID_MOSI, PIN_RFID_SS);
  rfid.PCD_Init();
  delay(10);
  verificaRc522(true);
  tVerificareRc522 = millis();

  // UART spre Arduino (accesul RFID depinde doar de RC522 + UART, nu de Wi-Fi)
  legatura.begin(PORT_LEGATURA, PIN_LEGATURA_RX, PIN_LEGATURA_TX, laEvenimentLegatura);

  // Wi-Fi + server web (neblocante)
  wifiPorneste();
  webInit();

  afiseazaAjutor();
}

void loop() {
  legatura.actualizeaza();     // UART: receptie, confirmari, retransmisii, PING
  ruleazaAcces();              // RFID + masina de stari a accesului
  verificarePeriodicaRc522();
  wifiActualizeaza();
  webActualizeaza();
  consolaActualizeaza();
}
