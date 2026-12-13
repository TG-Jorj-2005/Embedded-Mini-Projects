/*
 * test_protocol.cpp - teste automate pentru protocol.h, rulate pe PC (nu pe placi)
 *
 * Compilare si rulare (Linux / macOS / Windows cu MinGW):
 *   g++ -std=c++11 -Wall -Wextra -o test_protocol test_protocol.cpp && ./test_protocol
 *
 * Verifica: construirea cadrelor, suma de control, toate codurile de eroare,
 * resincronizarea dupa zgomot si identitatea celor doua copii ale protocol.h.
 */
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include "../esp32/protocol.h"

static int esecuri = 0, total = 0;

#define VERIFICA(cond)                                                    \
  do {                                                                    \
    total++;                                                              \
    if (!(cond)) {                                                        \
      esecuri++;                                                          \
      std::printf("ESEC linia %d: %s\n", __LINE__, #cond);                \
    }                                                                     \
  } while (0)

// Elimina '\n' de la final (decodorul primeste linia fara terminator)
static std::string faraNL(const char* s) {
  std::string r(s);
  if (!r.empty() && r.back() == '\n') r.pop_back();
  return r;
}

static RezultatDecodare decodeaza(const char* linie, Mesaj& m) {
  return protoDecodeaza(linie, m);
}

static std::string citesteFisier(const char* cale) {
  std::ifstream f(cale, std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

int main() {
  char buf[64];
  Mesaj m;

  // --- 1. Construire + exemple din documentatie ---
  VERIFICA(protoConstruieste(buf, sizeof buf, TIP_GRANT, 17, "3000") == 18);
  VERIFICA(std::strcmp(buf, "$GRANT,17,3000*4B\n") == 0);
  protoConstruieste(buf, sizeof buf, TIP_PING, 18, nullptr);
  VERIFICA(std::strcmp(buf, "$PING,18*35\n") == 0);
  protoConstruieste(buf, sizeof buf, TIP_ACK, 17, "");
  VERIFICA(std::strcmp(buf, "$ACK,17*63\n") == 0);
  protoConstruieste(buf, sizeof buf, TIP_NAK, 0, "E1");
  VERIFICA(std::strcmp(buf, "$NAK,0,E1*00\n") == 0);
  protoConstruieste(buf, sizeof buf, TIP_READY, 0, nullptr);
  VERIFICA(std::strcmp(buf, "$READY,0*57\n") == 0);
  VERIFICA(protoConstruieste(buf, 10, TIP_GRANT, 17, "3000") == 0);   // nu incape
  VERIFICA(protoConstruieste(buf, sizeof buf, TIP_NECUNOSCUT, 1, nullptr) == 0);

  // --- 2. Dus-intors pentru toate tipurile ---
  const TipMesaj tipuri[] = {TIP_GRANT, TIP_DENY, TIP_PING, TIP_ACK, TIP_NAK, TIP_READY, TIP_DONE};
  for (TipMesaj t : tipuri) {
    const char* extra = (t == TIP_GRANT) ? "10000" : (t == TIP_NAK) ? "E4" : nullptr;
    uint16_t seq = (t == TIP_READY) ? 0 : 65535;
    VERIFICA(protoConstruieste(buf, sizeof buf, t, seq, extra) > 0);
    std::string l = faraNL(buf);
    VERIFICA(decodeaza(l.c_str(), m) == REZ_OK);
    VERIFICA(m.tip == t && m.seq == seq);
    if (t == TIP_GRANT) VERIFICA(m.valoare == 10000);
    if (t == TIP_NAK) VERIFICA(std::strcmp(m.cod, "E4") == 0);
  }

  // --- 3. Erori ---
  VERIFICA(decodeaza("$GRANT,17,3000*4C", m) == REZ_ERR_CHECKSUM);         // E1
  VERIFICA(decodeaza("GRANT,17,3000*4B", m) == REZ_ERR_FORMAT);           // fara '$'
  VERIFICA(decodeaza("$GRANT,17,3000", m) == REZ_ERR_FORMAT);             // fara '*'
  VERIFICA(decodeaza("$GRANT,17,3000*4", m) == REZ_ERR_FORMAT);           // CS scurt
  VERIFICA(decodeaza("$GRANT,17,3000*ZZ", m) == REZ_ERR_FORMAT);          // CS nehexa
  VERIFICA(decodeaza("$PING,1a*6C", m) == REZ_ERR_FORMAT);                // SEQ nenumeric
  VERIFICA(decodeaza("$OPEN,7*0F", m) == REZ_ERR_COMANDA && m.seq == 7);  // E3, SEQ recuperat
  VERIFICA(decodeaza("$GRANT,6,99999*41", m) == REZ_ERR_PARAM && m.seq == 6);  // >65535
  VERIFICA(decodeaza("$GRANT,8,200*44", m) == REZ_ERR_PARAM && m.seq == 8);    // < 500 ms
  VERIFICA(decodeaza("$GRANT,5,3000*78", m) == REZ_OK && m.valoare == 3000);

  // GRANT fara durata, PING cu camp in plus, SEQ 0 la comanda
  protoConstruieste(buf, sizeof buf, TIP_PING, 3, "9");  // construim un PING cu camp in plus
  VERIFICA(decodeaza(faraNL(buf).c_str(), m) == REZ_ERR_FORMAT);
  protoConstruieste(buf, sizeof buf, TIP_GRANT, 3, nullptr);
  VERIFICA(decodeaza(faraNL(buf).c_str(), m) == REZ_ERR_FORMAT);
  protoConstruieste(buf, sizeof buf, TIP_DENY, 0, nullptr);
  VERIFICA(decodeaza(faraNL(buf).c_str(), m) == REZ_ERR_PARAM);
  // linie prea lunga
  std::string lunga = "$" + std::string(45, 'A') + "*00";
  VERIFICA(decodeaza(lunga.c_str(), m) == REZ_ERR_FORMAT);

  VERIFICA(std::strcmp(protoCodEroare(REZ_ERR_CHECKSUM), "E1") == 0);
  VERIFICA(std::strcmp(protoCodEroare(REZ_ERR_PARAM), "E4") == 0);

  // --- 4. Cititorul de linii: zgomot, resincronizare, CRLF, depasire ---
  {
    CititorLinii c;
    const char* flux = "zgomot$PI$GRANT,17,3000*4B\r\n";
    int linii = 0;
    for (const char* p = flux; *p; p++) {
      if (c.adauga(*p) == CITIRE_LINIE) {
        linii++;
        VERIFICA(std::strcmp(c.linie(), "$GRANT,17,3000*4B") == 0);
        VERIFICA(decodeaza(c.linie(), m) == REZ_OK);
      }
    }
    VERIFICA(linii == 1);

    std::string prea = std::string(60, 'x') + "\n";
    RezultatCitire ultim = CITIRE_NIMIC;
    for (char ch : prea) ultim = c.adauga(ch);
    VERIFICA(ultim == CITIRE_PREA_LUNGA);

    // dupa depasire, urmatorul cadru e citit corect
    const char* bun = "$ACK,17*63\n";
    RezultatCitire r = CITIRE_NIMIC;
    for (const char* p = bun; *p; p++) r = c.adauga(*p);
    VERIFICA(r == CITIRE_LINIE && std::strcmp(c.linie(), "$ACK,17*63") == 0);

    VERIFICA(c.adauga('\n') == CITIRE_NIMIC);  // linie goala ignorata
  }

  // --- 5. Cele doua copii ale protocol.h trebuie sa fie identice ---
  std::string a = citesteFisier("../esp32/protocol.h");
  std::string b = citesteFisier("../arduino_uno/protocol.h");
  VERIFICA(!a.empty() && a == b);

  std::printf("%d teste, %d esecuri\n", total, esecuri);
  return esecuri == 0 ? 0 : 1;
}
