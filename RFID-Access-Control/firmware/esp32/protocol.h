/*
 * protocol.h - protocolul UART dintre ESP32 si Arduino Uno
 * -----------------------------------------------------------------------------
 * ATENTIE: acest fisier exista IDENTIC in firmware/esp32/ si firmware/arduino_uno/
 * (Arduino IDE compileaza doar fisierele din folderul schitei). Daca il modificati,
 * copiati-l in ambele foldere.
 *
 * Fisierul nu depinde de Arduino.h, deci poate fi testat si pe PC
 * (vezi firmware/test_protocol_pc/).
 *
 * Format cadru (text ASCII, o linie):
 *
 *     $<TIP>,<SEQ>[,<PARAM>]*<CS>\n
 *
 *   TIP   GRANT, DENY, PING          (ESP32  -> Arduino)
 *         ACK, NAK, READY, DONE      (Arduino -> ESP32)
 *   SEQ   numar de secventa zecimal, 0..65535
 *   PARAM GRANT: durata deschiderii in ms (500..10000)
 *         NAK  : cod de eroare E1..E4
 *   CS    XOR pe toti octetii dintre '$' si '*' (exclusiv), doua cifre hexa majuscule
 *
 * Exemplu: $GRANT,17,3000*4B\n
 */
#ifndef PROTOCOL_H
#define PROTOCOL_H

#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdio.h>

#define PROTO_BAUD           9600UL  // 8 biti de date, fara paritate, 1 bit de stop (8N1)
#define PROTO_LUNGIME_MAX    40      // lungimea maxima a unui cadru, fara '\n'
#define PROTO_DURATA_MIN_MS  500U
#define PROTO_DURATA_MAX_MS  10000U

enum TipMesaj : uint8_t {
  TIP_NECUNOSCUT = 0,
  TIP_GRANT,   // ESP32 -> Arduino: deschide pentru <PARAM> ms
  TIP_DENY,    // ESP32 -> Arduino: semnalizeaza acces refuzat
  TIP_PING,    // ESP32 -> Arduino: verificare legatura (heartbeat)
  TIP_ACK,     // Arduino -> ESP32: comanda <SEQ> acceptata
  TIP_NAK,     // Arduino -> ESP32: comanda <SEQ> respinsa, cod <PARAM>
  TIP_READY,   // Arduino -> ESP32: Arduino tocmai a pornit
  TIP_DONE     // Arduino -> ESP32: usa s-a blocat la loc dupa GRANT-ul <SEQ>
};
#define PROTO_NR_TIPURI 8

enum RezultatDecodare : uint8_t {
  REZ_OK = 0,
  REZ_ERR_CHECKSUM,  // E1 - suma de control gresita
  REZ_ERR_FORMAT,    // E2 - cadru malformat (lipseste '$' / '*', campuri gresite, prea lung)
  REZ_ERR_COMANDA,   // E3 - tip de mesaj necunoscut sau nepermis in acest sens
  REZ_ERR_PARAM      // E4 - parametru in afara domeniului
};

struct Mesaj {
  TipMesaj tip;
  uint16_t seq;
  uint16_t valoare;  // GRANT: durata in ms
  char     cod[3];   // NAK: "E1".."E4"
};

static const char* const PROTO_NUME_TIP[PROTO_NR_TIPURI] = {
  "?", "GRANT", "DENY", "PING", "ACK", "NAK", "READY", "DONE"
};

inline const char* protoNumeTip(TipMesaj t) {
  return (t < PROTO_NR_TIPURI) ? PROTO_NUME_TIP[t] : "?";
}

inline const char* protoCodEroare(RezultatDecodare r) {
  switch (r) {
    case REZ_ERR_CHECKSUM: return "E1";
    case REZ_ERR_FORMAT:   return "E2";
    case REZ_ERR_COMANDA:  return "E3";
    case REZ_ERR_PARAM:    return "E4";
    default:               return "E0";
  }
}

// XOR pe n octeti
inline uint8_t protoChecksum(const char* s, size_t n) {
  uint8_t cs = 0;
  for (size_t i = 0; i < n; i++) cs ^= (uint8_t)s[i];
  return cs;
}

inline int protoValoareHexa(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  return -1;
}

// Numar zecimal fara semn, 1..5 cifre, <= 65535. Intoarce false la orice abatere.
inline bool protoCitesteNumar(const char* s, uint16_t& rezultat) {
  if (s == NULL || *s == '\0') return false;
  uint32_t v = 0;
  uint8_t cifre = 0;
  for (; *s; s++) {
    if (*s < '0' || *s > '9') return false;
    v = v * 10 + (uint32_t)(*s - '0');
    if (++cifre > 5 || v > 65535UL) return false;
  }
  rezultat = (uint16_t)v;
  return true;
}

/*
 * Construieste un cadru complet (inclusiv "*CS\n") in buf.
 * extra = al treilea camp (durata la GRANT, cod la NAK) sau NULL / "".
 * Intoarce numarul de caractere scrise (fara '\0') sau 0 daca nu incape.
 */
inline size_t protoConstruieste(char* buf, size_t cap, TipMesaj tip, uint16_t seq,
                                const char* extra) {
  if (tip == TIP_NECUNOSCUT || tip >= PROTO_NR_TIPURI || cap < 8) return 0;
  int n;
  if (extra != NULL && extra[0] != '\0') {
    n = snprintf(buf, cap, "$%s,%u,%s", PROTO_NUME_TIP[tip], (unsigned)seq, extra);
  } else {
    n = snprintf(buf, cap, "$%s,%u", PROTO_NUME_TIP[tip], (unsigned)seq);
  }
  // mai trebuie loc pentru "*XX\n" (4 caractere) + terminatorul '\0'
  if (n < 1 || (size_t)n + 5 > cap || n + 3 > PROTO_LUNGIME_MAX) return 0;
  uint8_t cs = protoChecksum(buf + 1, (size_t)n - 1);
  snprintf(buf + n, cap - (size_t)n, "*%02X\n", (unsigned)cs);
  return (size_t)n + 4;
}

/*
 * Decodeaza o linie primita (FARA '\n'). Completeaza m cat de mult poate:
 * m.seq este valid si pentru REZ_ERR_COMANDA / REZ_ERR_PARAM, ca sa poata fi
 * trimis inapoi in NAK.
 */
inline RezultatDecodare protoDecodeaza(const char* linie, Mesaj& m) {
  m.tip = TIP_NECUNOSCUT;
  m.seq = 0;
  m.valoare = 0;
  m.cod[0] = '\0';

  size_t len = strlen(linie);
  if (len < 6 || len > PROTO_LUNGIME_MAX || linie[0] != '$') return REZ_ERR_FORMAT;

  const char* stea = strrchr(linie, '*');
  if (stea == NULL || (size_t)(linie + len - stea) != 3) return REZ_ERR_FORMAT;
  int h = protoValoareHexa(stea[1]);
  int l = protoValoareHexa(stea[2]);
  if (h < 0 || l < 0) return REZ_ERR_FORMAT;

  size_t lungimeCorp = (size_t)(stea - linie - 1);
  if (protoChecksum(linie + 1, lungimeCorp) != (uint8_t)(h * 16 + l)) return REZ_ERR_CHECKSUM;

  // Copiem corpul si il impartim in campuri dupa ','
  char corp[PROTO_LUNGIME_MAX + 1];
  memcpy(corp, linie + 1, lungimeCorp);
  corp[lungimeCorp] = '\0';

  char* campuri[3];
  uint8_t nr = 0;
  campuri[nr++] = corp;
  for (char* p = corp; *p; p++) {
    if (*p == ',') {
      if (nr >= 3) return REZ_ERR_FORMAT;  // prea multe campuri
      *p = '\0';
      campuri[nr++] = p + 1;
    }
  }
  if (nr < 2) return REZ_ERR_FORMAT;

  uint16_t seq;
  if (!protoCitesteNumar(campuri[1], seq)) return REZ_ERR_FORMAT;
  m.seq = seq;

  TipMesaj tip = TIP_NECUNOSCUT;
  for (uint8_t i = 1; i < PROTO_NR_TIPURI; i++) {
    if (strcmp(campuri[0], PROTO_NUME_TIP[i]) == 0) {
      tip = (TipMesaj)i;
      break;
    }
  }
  if (tip == TIP_NECUNOSCUT) return REZ_ERR_COMANDA;
  m.tip = tip;

  if (tip == TIP_GRANT) {
    if (nr != 3) return REZ_ERR_FORMAT;
    uint16_t durata;
    if (!protoCitesteNumar(campuri[2], durata)) return REZ_ERR_PARAM;
    if (durata < PROTO_DURATA_MIN_MS || durata > PROTO_DURATA_MAX_MS) return REZ_ERR_PARAM;
    m.valoare = durata;
  } else if (tip == TIP_NAK) {
    if (nr != 3 || strlen(campuri[2]) != 2 || campuri[2][0] != 'E' ||
        campuri[2][1] < '0' || campuri[2][1] > '9') {
      return REZ_ERR_FORMAT;
    }
    m.cod[0] = campuri[2][0];
    m.cod[1] = campuri[2][1];
    m.cod[2] = '\0';
  } else if (nr != 2) {
    return REZ_ERR_FORMAT;
  }

  // SEQ = 0 este rezervat pentru READY si pentru NAK la cadre ilizibile
  if (seq == 0 && tip != TIP_READY && tip != TIP_NAK) return REZ_ERR_PARAM;
  return REZ_OK;
}

/*
 * Asamblare de linii dintr-un flux de caractere (UART).
 * - '\r' este ignorat, '\n' incheie linia;
 * - '$' reporneste mereu bufferul (resincronizare dupa zgomot sau cadru taiat);
 * - o linie mai lunga de PROTO_LUNGIME_MAX este aruncata si raportata o data.
 */
enum RezultatCitire : uint8_t { CITIRE_NIMIC = 0, CITIRE_LINIE, CITIRE_PREA_LUNGA };

class CititorLinii {
 public:
  RezultatCitire adauga(char c) {
    if (c == '\r') return CITIRE_NIMIC;
    if (c == '\n') {
      if (_depasire) {
        _depasire = false;
        _n = 0;
        return CITIRE_PREA_LUNGA;
      }
      if (_n == 0) return CITIRE_NIMIC;
      _buf[_n] = '\0';
      _n = 0;
      return CITIRE_LINIE;
    }
    if (c == '$') {
      _n = 0;
      _depasire = false;
    }
    if (_depasire) return CITIRE_NIMIC;
    if (_n >= PROTO_LUNGIME_MAX) {
      _depasire = true;
      return CITIRE_NIMIC;
    }
    _buf[_n++] = c;
    return CITIRE_NIMIC;
  }
  // Valabil imediat dupa ce adauga() a intors CITIRE_LINIE
  const char* linie() const { return _buf; }

 private:
  char _buf[PROTO_LUNGIME_MAX + 1] = {0};
  uint8_t _n = 0;
  bool _depasire = false;
};

#endif  // PROTOCOL_H
