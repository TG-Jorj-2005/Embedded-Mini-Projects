/*
 * carduri.h - lista cardurilor si dreptul lor de acces, administrate din pagina web
 *
 * - lista se pastreaza in fisierul /carduri.csv din LittleFS, deci ramane si dupa
 *   repornire, fara reincarcarea programului;
 * - la prima pornire (fisierul nu exista) se copiaza lista CARDURI_AUTORIZATE din config.h;
 * - fiecare card are un UID, un nume si un drept de acces (da / nu). Un card cu
 *   acces "nu" ramane in lista, dar este refuzat la cititor.
 *
 * Format fisier (o linie per card):  uid;acces(1/0);nume
 */
#ifndef CARDURI_H
#define CARDURI_H

#include <Arduino.h>

#define CARDURI_CALE "/carduri.csv"

static const size_t CARDURI_MAX       = 20;
static const size_t CARD_LUNGIME_UID  = 32;  // UID de 10 octeti = 29 caractere + '\0'
static const size_t CARD_LUNGIME_NUME = 41;  // cel mult 40 de octeti + '\0'

struct Card {
  char uid[CARD_LUNGIME_UID];
  char nume[CARD_LUNGIME_NUME];
  bool acces;
};

enum RezultatCard : uint8_t {
  CARD_OK,
  CARD_UID_INVALID,
  CARD_NUME_INVALID,
  CARD_LISTA_PLINA,
  CARD_INEXISTENT,
};

void   carduriInit();  // dupa jurnalInit(), care monteaza LittleFS
size_t carduriNumar();
size_t carduriCuAcces();
const Card* carduriLa(size_t i);           // nullptr daca i >= carduriNumar()
int    carduriCauta(const char* uid);      // indexul sau -1; accepta orice forma de UID
bool   carduriSalvate();                   // ultima scriere in flash a reusit

// Accepta "29:02:63:06", "29 02 63 06", "29026306", litere mici sau mari;
// UID de 4, 7 sau 10 octeti. Scrie forma standard "29:02:63:06" in out.
bool carduriNormalizeazaUid(const char* in, char* out, size_t cap);

// Card nou, cu acces. Daca exista deja, primeste acces si numele nou.
RezultatCard carduriAdauga(const char* uid, const char* nume);
RezultatCard carduriSeteazaAcces(const char* uid, bool acces);
RezultatCard carduriSterge(const char* uid);
const char*  carduriTextRezultat(RezultatCard r);

// Inlocuieste lista cu cea din config.h (dupa ce ati modificat CARDURI_AUTORIZATE).
void carduriReseteaza();

void carduriAfiseaza(Print& iesire);

#endif  // CARDURI_H
