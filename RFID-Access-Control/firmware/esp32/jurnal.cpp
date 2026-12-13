/*
 * jurnal.cpp - jurnal persistent in LittleFS + tampon circular in RAM
 */
#include <LittleFS.h>
#include <Preferences.h>
#include <time.h>
#include "config.h"
#include "jurnal.h"

static const char* const ANTET_CSV = "pornire;secunde;data_ora;eveniment;uid;detalii";
static const time_t ORA_MINIMA_VALIDA = 1700000000;  // nov. 2023: sub asta ceasul nu e setat

static bool flashOk = false;
static uint32_t nrPornire = 0;

static char inel[JURNAL_LINII_RAM][JURNAL_LUNGIME_LINIE];
static uint8_t inelInceput = 0;
static uint8_t inelNr = 0;

static void inelAdauga(const char* linie) {
  uint8_t poz = (inelInceput + inelNr) % JURNAL_LINII_RAM;
  strlcpy(inel[poz], linie, JURNAL_LUNGIME_LINIE);
  if (inelNr < JURNAL_LINII_RAM) {
    inelNr++;
  } else {
    inelInceput = (inelInceput + 1) % JURNAL_LINII_RAM;  // suprascriem cea mai veche linie
  }
}

static void incarcaDinFisier(const char* cale) {
  File f = LittleFS.open(cale, "r");
  if (!f) return;
  f.setTimeout(0);  // nu asteptam la sfarsitul fisierului
  char linie[JURNAL_LUNGIME_LINIE];
  while (f.available()) {
    size_t n = f.readBytesUntil('\n', linie, sizeof(linie) - 1);
    linie[n] = '\0';
    if (n > 0 && linie[n - 1] == '\r') linie[--n] = '\0';
    if (n == 0 || strncmp(linie, "pornire;", 8) == 0) continue;  // antetul CSV
    inelAdauga(linie);
  }
  f.close();
}

// Copiaza textul inlocuind ';' (separatorul CSV) si caracterele de control.
static void curata(char* dest, size_t cap, const char* sursa) {
  if (sursa == nullptr || *sursa == '\0') sursa = "-";
  size_t i = 0;
  for (; *sursa && i + 1 < cap; sursa++) {
    char c = *sursa;
    if (c == ';') c = ',';
    else if ((uint8_t)c < 32) c = ' ';
    dest[i++] = c;
  }
  dest[i] = '\0';
}

static void rotesteDacaEsteNevoie() {
  if (!LittleFS.exists(JURNAL_CALE)) return;
  File f = LittleFS.open(JURNAL_CALE, "r");
  size_t dim = f ? f.size() : 0;
  if (f) f.close();
  if (dim < JURNAL_DIMENSIUNE_MAX) return;
  if (LittleFS.exists(JURNAL_CALE_VECHI)) LittleFS.remove(JURNAL_CALE_VECHI);
  LittleFS.rename(JURNAL_CALE, JURNAL_CALE_VECHI);
  Serial.println("[JURNAL] Fisier plin: /jurnal.csv -> /jurnal_vechi.csv");
}

void jurnalInit() {
  Preferences pref;
  if (pref.begin("acces-rfid", false)) {
    nrPornire = pref.getUInt("pornire", 0) + 1;
    pref.putUInt("pornire", nrPornire);
    pref.end();
  }

  // true = formateaza partitia la prima utilizare (sau daca e corupta)
  flashOk = LittleFS.begin(true);
  if (!flashOk) {
    Serial.println("[JURNAL] LittleFS indisponibil - jurnalul se pastreaza doar in RAM");
    return;
  }
  if (LittleFS.exists(JURNAL_CALE_VECHI)) incarcaDinFisier(JURNAL_CALE_VECHI);
  if (LittleFS.exists(JURNAL_CALE)) incarcaDinFisier(JURNAL_CALE);
  Serial.printf("[JURNAL] LittleFS: %u / %u octeti folositi, %u linii recuperate\n",
                (unsigned)LittleFS.usedBytes(), (unsigned)LittleFS.totalBytes(),
                (unsigned)inelNr);
}

// Capacitatea campurilor text ale unei linii (cu tot cu terminatorul '\0').
static const size_t CAP_ORA = 24, CAP_EVENIMENT = 24, CAP_UID = 32, CAP_DETALII = 100;
// Cea mai lunga linie: 2 numere (cel mult 10 cifre fiecare) + cele 4 texte
// + 5 separatori ';' + '\0' = 202. Daca cineva mareste un camp fara sa mareasca
// JURNAL_LUNGIME_LINIE, compilarea se opreste aici in loc sa taie liniile pe ascuns.
static_assert(JURNAL_LUNGIME_LINIE >= 10 + 10 + (CAP_ORA - 1) + (CAP_EVENIMENT - 1) +
                                          (CAP_UID - 1) + (CAP_DETALII - 1) + 5 + 1,
              "JURNAL_LUNGIME_LINIE (config.h) e prea mic pentru cea mai lunga linie de jurnal");

void jurnalAdauga(const char* eveniment, const char* uid, const char* detalii) {
  char ora[CAP_ORA];
  jurnalOraCurenta(ora, sizeof(ora));
  char ev[CAP_EVENIMENT], u[CAP_UID], d[CAP_DETALII];
  curata(ev, sizeof(ev), eveniment);
  curata(u, sizeof(u), uid);
  curata(d, sizeof(d), detalii);

  char linie[JURNAL_LUNGIME_LINIE];
  snprintf(linie, sizeof(linie), "%lu;%lu;%s;%s;%s;%s", (unsigned long)nrPornire,
           (unsigned long)(millis() / 1000), ora, ev, u, d);

  Serial.printf("[JURNAL] %s\n", linie);
  inelAdauga(linie);

  if (!flashOk) return;
  rotesteDacaEsteNevoie();
  bool fisierNou = !LittleFS.exists(JURNAL_CALE);
  File f = LittleFS.open(JURNAL_CALE, FILE_APPEND);
  if (!f) {
    Serial.println("[JURNAL] Eroare la scrierea in flash");
    return;
  }
  if (fisierNou) f.println(ANTET_CSV);
  f.println(linie);
  // Inchiderea scrie efectiv datele in flash (LittleFS confirma modificarile la close/sync).
  // Daca trebuie sters un sector de 4 KB, operatia poate dura tipic 70 ms, maximum 500 ms
  // (fisa ESP32-WROOM-32E, tabelul "Flash Specifications"). Octetii UART primiti intre timp
  // raman in bufferul driverului si sunt procesati imediat dupa.
  f.close();
}

void jurnalSterge() {
  if (flashOk) {
    if (LittleFS.exists(JURNAL_CALE)) LittleFS.remove(JURNAL_CALE);
    if (LittleFS.exists(JURNAL_CALE_VECHI)) LittleFS.remove(JURNAL_CALE_VECHI);
  }
  inelInceput = 0;
  inelNr = 0;
}

void jurnalTextRecent(String& rezultat) {
  rezultat = "";
  rezultat.reserve((size_t)inelNr * 90);
  for (uint8_t i = 0; i < inelNr; i++) {
    rezultat += inel[(inelInceput + i) % JURNAL_LINII_RAM];
    rezultat += '\n';
  }
}

void jurnalAfiseaza(Print& iesire) {
  iesire.println(ANTET_CSV);
  for (uint8_t i = 0; i < inelNr; i++) {
    iesire.println(inel[(inelInceput + i) % JURNAL_LINII_RAM]);
  }
}

bool jurnalFlashDisponibil() { return flashOk; }
size_t jurnalFlashFolosit() { return flashOk ? LittleFS.usedBytes() : 0; }
size_t jurnalFlashTotal() { return flashOk ? LittleFS.totalBytes() : 0; }
uint32_t jurnalNumarPornire() { return nrPornire; }

bool jurnalOraValida() { return time(nullptr) > ORA_MINIMA_VALIDA; }

void jurnalOraCurenta(char* buf, size_t cap) {
  time_t t = time(nullptr);
  if (t <= ORA_MINIMA_VALIDA) {
    strlcpy(buf, "-", cap);
    return;
  }
  struct tm tm;
  localtime_r(&t, &tm);
  strftime(buf, cap, "%Y-%m-%d %H:%M:%S", &tm);
}
