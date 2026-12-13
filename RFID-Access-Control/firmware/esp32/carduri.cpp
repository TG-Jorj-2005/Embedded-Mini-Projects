/*
 * carduri.cpp - lista cardurilor in RAM + copie in /carduri.csv (LittleFS)
 *
 * Toate functiile sunt apelate din loop() (consola, server web, citirea cardului),
 * deci pe acelasi fir de executie: nu e nevoie de sincronizare.
 */
#include <LittleFS.h>
#include "config.h"
#include "jurnal.h"
#include "carduri.h"

static const char* const CALE_TEMPORARA = "/carduri.tmp";

static Card   lista[CARDURI_MAX];
static size_t numar   = 0;
static bool   salvate = false;

bool carduriNormalizeazaUid(const char* in, char* out, size_t cap) {
  if (in == nullptr) return false;
  uint8_t octeti[10];
  size_t n = 0;
  int primaCifra = -1;  // prima jumatate a octetului curent
  for (const char* p = in; *p; p++) {
    char c = *p;
    if (c == ':' || c == ' ' || c == '-') {
      if (primaCifra >= 0) return false;  // separator in mijlocul unui octet
      continue;
    }
    int v;
    if (c >= '0' && c <= '9') v = c - '0';
    else if (c >= 'a' && c <= 'f') v = c - 'a' + 10;
    else if (c >= 'A' && c <= 'F') v = c - 'A' + 10;
    else return false;
    if (primaCifra < 0) {
      primaCifra = v;
    } else {
      if (n >= sizeof(octeti)) return false;
      octeti[n++] = (uint8_t)((primaCifra << 4) | v);
      primaCifra = -1;
    }
  }
  if (primaCifra >= 0) return false;
  if (n != 4 && n != 7 && n != 10) return false;  // marimile UID din ISO/IEC 14443-3
  if (cap < n * 3) return false;
  size_t q = 0;
  for (size_t i = 0; i < n; i++) q += snprintf(out + q, cap - q, i ? ":%02X" : "%02X", octeti[i]);
  return true;
}

// Numele ajunge in CSV (separator ';'), in JSON si in jurnal: interzicem caracterele
// de control, ';', '"' si '\'. Literele cu diacritice (UTF-8) sunt permise.
static bool numeValid(const char* nume) {
  if (nume == nullptr) return false;
  size_t n = strlen(nume);
  if (n == 0 || n >= CARD_LUNGIME_NUME) return false;
  for (const unsigned char* p = (const unsigned char*)nume; *p; p++) {
    if (*p < 0x20 || *p == 0x7F || *p == ';' || *p == '"' || *p == '\\') return false;
  }
  return true;
}

static int cautaNormalizat(const char* uid) {
  for (size_t i = 0; i < numar; i++) {
    if (strcmp(lista[i].uid, uid) == 0) return (int)i;
  }
  return -1;
}

static bool salveaza() {
  salvate = false;
  if (!jurnalFlashDisponibil()) return false;
  File f = LittleFS.open(CALE_TEMPORARA, "w");
  if (!f) return false;
  bool ok = f.print("# uid;acces;nume\n") > 0;
  for (size_t i = 0; i < numar && ok; i++) {
    ok = f.printf("%s;%d;%s\n", lista[i].uid, lista[i].acces ? 1 : 0, lista[i].nume) > 0;
  }
  f.close();
  // Scriem intai fisierul temporar, apoi il redenumim: o pana de curent in timpul
  // scrierii nu lasa o lista pe jumatate.
  if (ok && !LittleFS.rename(CALE_TEMPORARA, CARDURI_CALE)) {
    LittleFS.remove(CARDURI_CALE);
    ok = LittleFS.rename(CALE_TEMPORARA, CARDURI_CALE);
  }
  if (!ok) LittleFS.remove(CALE_TEMPORARA);
  salvate = ok;
  return ok;
}

static bool incarca() {
  File f = LittleFS.open(CARDURI_CALE, "r");
  if (!f) return false;
  numar = 0;
  char linie[96];
  while (f.available()) {
    size_t n = f.readBytesUntil('\n', linie, sizeof(linie) - 1);
    linie[n] = '\0';
    if (n > 0 && linie[n - 1] == '\r') linie[--n] = '\0';
    if (linie[0] == '#' || linie[0] == '\0') continue;
    char* p1 = strchr(linie, ';');
    if (!p1) continue;
    *p1 = '\0';
    char* p2 = strchr(p1 + 1, ';');
    if (!p2) continue;
    *p2 = '\0';
    char uid[CARD_LUNGIME_UID];
    if (!carduriNormalizeazaUid(linie, uid, sizeof(uid))) continue;
    if (!numeValid(p2 + 1) || cautaNormalizat(uid) >= 0 || numar >= CARDURI_MAX) continue;
    strlcpy(lista[numar].uid, uid, sizeof(lista[numar].uid));
    strlcpy(lista[numar].nume, p2 + 1, sizeof(lista[numar].nume));
    lista[numar].acces = (strcmp(p1 + 1, "1") == 0);
    numar++;
  }
  f.close();
  return true;
}

// Lista initiala din config.h (toate cardurile cu acces), apoi salvarea in flash.
static void incarcaDinConfig() {
  numar = 0;
  for (size_t i = 0; i < NR_CARDURI_AUTORIZATE && numar < CARDURI_MAX; i++) {
    char uid[CARD_LUNGIME_UID];
    if (!carduriNormalizeazaUid(CARDURI_AUTORIZATE[i].uid, uid, sizeof(uid))) continue;
    if (cautaNormalizat(uid) >= 0) continue;
    strlcpy(lista[numar].uid, uid, sizeof(lista[numar].uid));
    const char* nume = numeValid(CARDURI_AUTORIZATE[i].nume) ? CARDURI_AUTORIZATE[i].nume : "Card";
    strlcpy(lista[numar].nume, nume, sizeof(lista[numar].nume));
    lista[numar].acces = true;
    numar++;
  }
  salveaza();
}

void carduriReseteaza() { incarcaDinConfig(); }

void carduriInit() {
  bool dinFisier = jurnalFlashDisponibil() && LittleFS.exists(CARDURI_CALE) && incarca();
  if (dinFisier) {
    salvate = true;
  } else {
    incarcaDinConfig();
  }
  Serial.printf("[CARDURI] %u carduri (%u cu acces), din %s%s\n", (unsigned)numar,
                (unsigned)carduriCuAcces(), dinFisier ? CARDURI_CALE : "config.h",
                salvate ? "" : " - ATENTIE: lista nu se poate salva in flash");
}

size_t carduriNumar() { return numar; }

size_t carduriCuAcces() {
  size_t n = 0;
  for (size_t i = 0; i < numar; i++) n += lista[i].acces ? 1 : 0;
  return n;
}

const Card* carduriLa(size_t i) { return i < numar ? &lista[i] : nullptr; }

int carduriCauta(const char* uid) {
  char u[CARD_LUNGIME_UID];
  if (!carduriNormalizeazaUid(uid, u, sizeof(u))) return -1;
  return cautaNormalizat(u);
}

bool carduriSalvate() { return salvate; }

RezultatCard carduriAdauga(const char* uidBrut, const char* nume) {
  char uid[CARD_LUNGIME_UID];
  if (!carduriNormalizeazaUid(uidBrut, uid, sizeof(uid))) return CARD_UID_INVALID;
  if (!numeValid(nume)) return CARD_NUME_INVALID;
  int i = cautaNormalizat(uid);
  if (i < 0) {
    if (numar >= CARDURI_MAX) return CARD_LISTA_PLINA;
    i = (int)numar++;
    strlcpy(lista[i].uid, uid, sizeof(lista[i].uid));
  }
  strlcpy(lista[i].nume, nume, sizeof(lista[i].nume));
  lista[i].acces = true;
  salveaza();
  return CARD_OK;
}

RezultatCard carduriSeteazaAcces(const char* uid, bool acces) {
  int i = carduriCauta(uid);
  if (i < 0) return CARD_INEXISTENT;
  lista[i].acces = acces;
  salveaza();
  return CARD_OK;
}

RezultatCard carduriSterge(const char* uid) {
  int i = carduriCauta(uid);
  if (i < 0) return CARD_INEXISTENT;
  for (size_t j = (size_t)i; j + 1 < numar; j++) lista[j] = lista[j + 1];
  numar--;
  salveaza();
  return CARD_OK;
}

const char* carduriTextRezultat(RezultatCard r) {
  switch (r) {
    case CARD_OK:           return "ok";
    case CARD_UID_INVALID:  return "UID invalid (4, 7 sau 10 octeti in hexa, ex. 29:02:63:06)";
    case CARD_NUME_INVALID: return "nume invalid (1-40 caractere, fara ; \" \\)";
    case CARD_LISTA_PLINA:  return "lista e plina (maxim 20 de carduri)";
    case CARD_INEXISTENT:   return "cardul nu e in lista";
  }
  return "eroare";
}

void carduriAfiseaza(Print& iesire) {
  for (size_t i = 0; i < numar; i++) {
    iesire.printf("  %-30s %-3s %s\n", lista[i].uid, lista[i].acces ? "DA" : "NU", lista[i].nume);
  }
  iesire.printf("  %u carduri, %u cu acces%s\n", (unsigned)numar, (unsigned)carduriCuAcces(),
                salvate ? "" : " (NESALVAT in flash)");
}
