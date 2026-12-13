/*
 * test_simulare.cpp - simularea pe PC a celor doua placi legate prin UART
 * -----------------------------------------------------------------------------
 * Ruleaza codul REAL al schitei Arduino (firmware/arduino_uno/arduino_uno.ino) si
 * modulul REAL de legatura al ESP32 (firmware/esp32/legatura.cpp), legate printr-un
 * "fir" UART simulat. Ceasul (millis) este simulat: avanseaza 1 ms la fiecare pas,
 * plus ~1,04 ms pentru fiecare octet transmis de SoftwareSerial (transmisia lui blocheaza).
 * Pe fir se pot injecta defecte: fir taiat, cadru pierdut, cadru corupt.
 *
 * Ce NU verifica: hardware-ul (tensiuni, RC522, ecranul real, Wi-Fi), temporizarea exacta
 * a placilor, codul RFID / Wi-Fi / jurnal / web al ESP32 (acela se testeaza pe placa).
 *
 * Compilare si rulare (din firmware/test_protocol_pc):
 *   g++ -std=gnu++11 -Wall -Wextra -DARDUINO_ARCH_AVR -Imock -I../esp32 \
 *       test_simulare.cpp simulare_arduino.cpp ../esp32/legatura.cpp -o test_simulare
 *   ./test_simulare        (adaugati -v pentru a vedea si mesajele din consola placilor)
 */
#include <Arduino.h>
#include <SoftwareSerial.h>
#include <U8x8lib.h>
#include <Wire.h>
#include <deque>
#include <string>
#include <vector>
#include "legatura.h"

// Functiile schitei Arduino (din simulare_arduino.cpp)
void setup();
void loop();
void pornesteEcran();

// ============================ Ceas simulat ============================
static uint64_t g_t_us = 0;
unsigned long millis() { return (unsigned long)(g_t_us / 1000); }
void delay(unsigned long ms) { g_t_us += (uint64_t)ms * 1000; }
void delayMicroseconds(unsigned int us) { g_t_us += us; }
long random(long minim, long maxim) { return minim + 4242 % (maxim - minim); }

// ============================ Pini ============================
static uint8_t g_mod[32];    // INPUT / OUTPUT
static uint8_t g_nivel[32];  // OUTPUT: nivelul; INPUT: 1 = pull-up activ (ca pe AVR)
static int g_impulsuri_scl = 0;  // de cate ori SCL a fost tras la masa (deblocarea I2C)
static int g_i2c_la_5v = 0;      // de cate ori SDA/SCL a fost CONDUS la 5 V (nu trebuie)
void pinMode(uint8_t p, uint8_t m) {
  if (p >= 32) return;
  if (m == OUTPUT && (p == SDA || p == SCL)) {
    if (g_nivel[p]) g_i2c_la_5v++;
    else if (p == SCL) g_impulsuri_scl++;
  }
  if (m == INPUT_PULLUP) {
    g_mod[p] = INPUT;
    g_nivel[p] = 1;
  } else {
    g_mod[p] = m;
    if (m == INPUT) g_nivel[p] = 0;  // pe AVR, pinMode(INPUT) dezactiveaza pull-up-ul
  }
}
static int g_porniri_buzzer = 0;  // de cate ori D8 (buzzer) a trecut din LOW in HIGH
void digitalWrite(uint8_t p, uint8_t v) {
  if (p >= 32) return;
  if (p == 8 && v && !g_nivel[8]) g_porniri_buzzer++;
  if ((p == SDA || p == SCL) && v && g_mod[p] == OUTPUT) g_i2c_la_5v++;
  g_nivel[p] = v ? 1 : 0;  // pe un pin INPUT: HIGH activeaza pull-up-ul (AVR)
}
// Tensiunea pe SDA/SCL fara pull-up intern: ~3300 mV cu ecranul alimentat
static int g_linii_i2c_mv = 3300;
int analogRead(uint8_t p) { return (p == SDA || p == SCL) ? g_linii_i2c_mv * 1023 / 5000 : 0; }
// Buzzer pasiv: fiecare pornire a tonului pe D8 conteaza ca un bip (vezi g_porniri_buzzer)
static bool g_ton_activ = false;
void tone(uint8_t p, unsigned int) {
  if (p == 8 && !g_ton_activ) g_porniri_buzzer++;
  if (p == 8) g_ton_activ = true;
}
void noTone(uint8_t p) {
  if (p == 8) g_ton_activ = false;
}

// ============================ Firul UART simulat ============================
struct Cadru {
  unsigned long t;
  std::string text;
};
static std::deque<uint8_t> g_e2a, g_a2e;  // ESP32 -> Arduino, Arduino -> ESP32
static std::vector<Cadru> g_cadre_e2a, g_cadre_a2e;
static bool g_taie_e2a = false, g_taie_a2e = false;
static int g_pierde_cadre_a2e = 0;  // urmatoarele N cadre Arduino -> ESP32 se pierd
static int g_corupe_cadre_e2a = 0;  // urmatoarele N cadre ESP32 -> Arduino se corup
static uint64_t g_t_done_us = 0;    // cand s-a terminat transmisia ultimului DONE
static int g_depasiri_rx = 0;       // octeti pierduti: bufferul SoftwareSerial era plin
static std::string g_consola;

static std::string faraNL(const char* b, size_t n) {
  std::string s(b, n);
  while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
  return s;
}

HardwareSerial Serial(0), Serial2(2);
void HardwareSerial::begin(unsigned long, uint32_t, int8_t, int8_t) {}
int HardwareSerial::available() { return _nr == 2 ? (int)g_a2e.size() : 0; }
int HardwareSerial::read() {
  if (_nr != 2 || g_a2e.empty()) return -1;
  uint8_t c = g_a2e.front();
  g_a2e.pop_front();
  return c;
}
size_t HardwareSerial::write(uint8_t c) { return write(&c, 1); }
size_t HardwareSerial::write(const uint8_t* buf, size_t n) {
  if (_nr == 0) {  // consola
    g_consola.append((const char*)buf, n);
    return n;
  }
  // ESP32 -> Arduino. legatura.cpp scrie un cadru intreg intr-un singur apel.
  std::string s((const char*)buf, n);
  if (g_corupe_cadre_e2a > 0 && s.size() > 3 && s[0] == '$') {
    g_corupe_cadre_e2a--;
    size_t stea = s.rfind('*');
    if (stea != std::string::npos && stea + 1 < s.size()) {
      s[stea + 1] = (s[stea + 1] == '0') ? '1' : '0';  // alteram suma de control
    }
  }
  g_cadre_e2a.push_back({millis(), faraNL(s.data(), s.size())});
  if (!g_taie_e2a) {
    for (char c : s) {
      if (g_e2a.size() >= 63) {  // ca _SS_MAX_RX_BUFF = 64: octetul se pierde
        g_depasiri_rx++;
        continue;
      }
      g_e2a.push_back((uint8_t)c);
    }
  }
  return n;
}

SoftwareSerial::SoftwareSerial(uint8_t rx, uint8_t tx) {
  pinMode(tx, OUTPUT);
  digitalWrite(tx, HIGH);
  pinMode(rx, INPUT);
  digitalWrite(rx, HIGH);  // ca SoftwareSerial::setRX: "pullup for normal logic!"
}
void SoftwareSerial::begin(long) {}
int SoftwareSerial::available() { return (int)g_e2a.size(); }
int SoftwareSerial::read() {
  if (g_e2a.empty()) return -1;
  uint8_t c = g_e2a.front();
  g_e2a.pop_front();
  return c;
}
size_t SoftwareSerial::write(uint8_t c) { return write(&c, 1); }
size_t SoftwareSerial::write(const uint8_t* buf, size_t n) {
  g_t_us += (uint64_t)n * 1042;  // transmisie blocanta: ~1,04 ms/octet la 9600 baud
  std::string text = faraNL((const char*)buf, n);
  if (text.compare(0, 5, "$DONE") == 0) g_t_done_us = g_t_us;
  g_cadre_a2e.push_back({millis(), text});
  if (g_pierde_cadre_a2e > 0) {
    g_pierde_cadre_a2e--;
    return n;
  }
  if (!g_taie_a2e) {
    for (size_t i = 0; i < n; i++) g_a2e.push_back(buf[i]);
  }
  return n;
}

// ============================ Ecran OLED si I2C simulate ============================
// Costul unui transfer, ca la U8x8 + Wire la 400 kHz: ~22,5 us pe octet (9 biti) plus
// ~50 us pentru START/adresa/STOP. U8x8 trimite comanda de pozitionare separat de date,
// iar datele in bucati de cel mult 24 de octeti.
static bool g_ecran_conectat = true;  // un modul raspunde la adresa 0x3C
static bool g_i2c_blocat = false;     // magistrala blocata: fiecare transfer expira (25 ms)
static bool g_i2c_timeout = false;    // indicatorul citit cu Wire.getWireTimeoutFlag()
static uint8_t g_adresa_tx = 0;
static uint8_t g_ecran_adresa = 0;    // adresa data lui setI2CAddress (deplasata cu un bit)
static char g_ecran[8][17];           // textul mic, rand cu rand
static std::string g_mare[8];         // textul mare (draw2x2String) inceput pe randul y
static int g_transferuri = 0;
static int g_ecrane_permis = 0;       // de cate ori s-a desenat PERMIS (= deschideri)
static uint64_t g_t_desen_blocat_us = 0;

TwoWire Wire;
void TwoWire::begin() {}
void TwoWire::setWireTimeout(uint32_t, bool) {}
bool TwoWire::getWireTimeoutFlag() { return g_i2c_timeout; }
void TwoWire::clearWireTimeoutFlag() { g_i2c_timeout = false; }
void TwoWire::beginTransmission(uint8_t a) { g_adresa_tx = a; }
uint8_t TwoWire::endTransmission() {
  g_t_us += 50;
  return (g_ecran_conectat && !g_i2c_blocat && g_adresa_tx == 0x3C) ? 0 : 2;
}

const uint8_t u8x8_font_chroma48medium8_r[] = {0};

static void avanseazaCuEsp32(uint64_t us);  // definita dupa obiectul esp
static void transfer(int tranzactii, int octeti) {
  uint64_t d = (uint64_t)tranzactii * 50 + (uint64_t)octeti * 23;
  if (g_i2c_blocat) {
    d += (uint64_t)tranzactii * 25000;  // fiecare tranzactie asteapta timeout-ul
    g_i2c_timeout = true;
  }
  avanseazaCuEsp32(d);
  g_transferuri += tranzactii;
}
static void golesteRand(uint8_t y) {
  memset(g_ecran[y], ' ', 16);
  g_ecran[y][16] = '\0';
  g_mare[y].clear();
}
void U8X8::setI2CAddress(uint8_t a) { g_ecran_adresa = a; }
bool U8X8::begin() {
  for (uint8_t y = 0; y < 8; y++) golesteRand(y);
  transfer(8 * 7 + 1, 8 * 138 + 30);  // initializare + golire
  return true;
}
void U8X8::setFont(const uint8_t*) {}
void U8X8::clearLine(uint8_t y) {
  if (y < 8) golesteRand(y);
  transfer(7, 138);  // 16 dale x 8 octeti, in 6 bucati, + comanda de pozitionare
}
void U8X8::drawString(uint8_t x, uint8_t y, const char* s) {
  int n = 0;
  for (; s[n] && x + n < 16; n++) g_ecran[y][x + n] = s[n];
  transfer(2 * n, 14 * n);  // fiecare caracter: comanda + 8 octeti
}
void U8X8::draw2x2String(uint8_t x, uint8_t y, const char* s) {
  int n = (int)strlen(s);
  if (x + 2 * n > 16) n = (16 - x) / 2;  // ce nu incape pe latime nu se deseneaza
  g_mare[y].assign(s, (size_t)n);
  if (g_mare[y] == "PERMIS") g_ecrane_permis++;
  transfer(4 * n, 40 * n);  // fiecare caracter: 2 randuri x (comanda + 16 octeti)
  if (g_mare[y] == "BLOCAT") g_t_desen_blocat_us = g_t_us;
}
static std::string randEcran(uint8_t y) {  // textul mic de pe randul y, fara spatii la capete
  std::string r(g_ecran[y]);
  size_t a = r.find_first_not_of(' ');
  if (a == std::string::npos) return "";
  return r.substr(a, r.find_last_not_of(' ') - a + 1);
}

// ============================ ESP32 (modulul real de legatura) ============================
struct Ev {
  unsigned long t;
  EvenimentLegatura ev;
  TipMesaj tip;
  uint16_t seq;
};
static std::vector<Ev> g_ev;
static void laEveniment(EvenimentLegatura ev, TipMesaj tip, uint16_t seq) {
  g_ev.push_back({millis(), ev, tip, seq});
}
static LegaturaArduino esp;

// Cat timp Arduino e ocupat cu ecranul, ESP32 (alt procesor) merge mai departe.
static void avanseazaCuEsp32(uint64_t us) {
  uint64_t tinta = g_t_us + us;
  while (g_t_us + 1000 <= tinta) {
    g_t_us += 1000;
    esp.actualizeaza();
  }
  g_t_us = tinta;
}

// ============================ Utilitare de test ============================
static int g_total = 0, g_esecuri = 0;
#define VERIFICA(cond)                                         \
  do {                                                         \
    g_total++;                                                 \
    if (!(cond)) {                                             \
      g_esecuri++;                                             \
      printf("   ESEC (linia %d): %s\n", __LINE__, #cond);     \
    }                                                          \
  } while (0)

static uint64_t g_loop_max_us = 0;  // cel mai lung loop() al Arduino-ului
static void pas() {
  uint64_t t = g_t_us;
  loop();
  if (g_t_us - t > g_loop_max_us) g_loop_max_us = g_t_us - t;
  esp.actualizeaza();
  g_t_us += 1000;
}
static void ruleaza(unsigned long ms) {
  unsigned long tinta = millis() + ms;
  while (millis() < tinta) pas();
}
// Numarul de schimbari de nivel ale unui pin intr-un interval
static int comutari(uint8_t pin, unsigned long ms) {
  int n = 0;
  uint8_t anterior = g_nivel[pin];
  unsigned long tinta = millis() + ms;
  while (millis() < tinta) {
    pas();
    if (g_nivel[pin] != anterior) {
      n++;
      anterior = g_nivel[pin];
    }
  }
  return n;
}
static const Ev* primul(EvenimentLegatura e, unsigned long dupa) {
  for (const Ev& x : g_ev) {
    if (x.ev == e && x.t >= dupa) return &x;
  }
  return nullptr;
}
static int aparitii(const char* sub) {
  int n = 0;
  for (size_t p = g_consola.find(sub); p != std::string::npos; p = g_consola.find(sub, p + 1)) n++;
  return n;
}
static int cadreCu(const std::vector<Cadru>& v, const char* prefix, unsigned long de_la,
                   unsigned long pana_la) {
  int n = 0;
  for (const Cadru& c : v) {
    if (c.t >= de_la && c.t <= pana_la && c.text.compare(0, strlen(prefix), prefix) == 0) n++;
  }
  return n;
}
static void asteaptaPing() {  // ruleaza pana cand ESP32 trimite un PING, apoi inca 50 ms
  size_t n0 = g_cadre_e2a.size();
  for (int i = 0; i < 3000; i++) {
    pas();
    for (size_t k = n0; k < g_cadre_e2a.size(); k++) {
      if (g_cadre_e2a[k].text.compare(0, 5, "$PING") == 0) {
        ruleaza(50);
        return;
      }
    }
  }
}

// ============================ Scenarii ============================
int main(int argc, char** argv) {
  bool detaliat = (argc > 1 && strcmp(argv[1], "-v") == 0);
  printf("Simulare ESP32 <-> Arduino (cod real: arduino_uno.ino + esp32/legatura.cpp)\n");

  printf("S0 pornire\n");
  esp.begin(Serial2, 16, 17, laEveniment);
  setup();
  VERIFICA(g_mod[2] == INPUT && g_nivel[2] == 0);                      // pull-up D2 dezactivat
  VERIFICA(aparitii("Ecran OLED gasit la adresa 0x3C") == 1 && g_ecran_adresa == 0x78);
  VERIFICA(aparitii("NEALIMENTAT") == 0);
  VERIFICA(g_impulsuri_scl == 9 && g_i2c_la_5v == 0);  // deblocarea: 9 impulsuri, fara 5 V
  VERIFICA(g_mare[2] == "PORNIRE" && randEcran(5) == "Se asteapta");  // pana la primul cadru
  VERIFICA(!g_cadre_a2e.empty() && g_cadre_a2e.back().text == "$READY,0*57");
  ruleaza(2500);
  VERIFICA(primul(EV_ARDUINO_PORNIT, 0) != nullptr && primul(EV_LEGATURA_OK, 0) != nullptr);
  VERIFICA(esp.conectat());
  VERIFICA(comutari(7, 1000) == 0 && g_nivel[7] == LOW && g_nivel[6] == LOW);  // repaus: stinse
  VERIFICA(g_nivel[13] == LOW);     // legatura OK: LED-ul L de pe placa stins
  VERIFICA(g_porniri_buzzer == 0);  // niciun bip la pornire
  VERIFICA(g_mare[2] == "BLOCAT" && randEcran(5) == "Apropiati" && randEcran(0) == "Acces RFID");

  printf("S1 card autorizat: GRANT -> ACK -> deschis 3 s -> DONE\n");
  unsigned long t0 = millis();
  int p0 = g_ecrane_permis;
  int b0 = g_porniri_buzzer;
  VERIFICA(esp.trimiteComanda(TIP_GRANT, 3000));
  ruleaza(100);
  const Ev* c = primul(EV_COMANDA_CONFIRMATA, t0);
  VERIFICA(c != nullptr && c->tip == TIP_GRANT && c->t - t0 < 100);
  uint16_t seqGrant = c ? c->seq : 0;
  if (c) printf("   confirmare primita dupa %lu ms\n", c->t - t0);
  VERIFICA(g_ecrane_permis == p0 + 1 && g_mare[2] == "PERMIS" && g_mare[6] == " 3 s");
  VERIFICA(randEcran(5) == "Usa deschisa");
  VERIFICA(g_nivel[6] == HIGH && g_nivel[7] == LOW);  // verde
  ruleaza(1000);
  VERIFICA(g_mare[6] == " 2 s");  // numaratoarea inversa
  ruleaza(1000);
  VERIFICA(g_mare[6] == " 1 s" && g_ecrane_permis == p0 + 1);  // fara redesenare completa
  ruleaza(1000);
  const Ev* d = primul(EV_USA_BLOCATA, t0);
  VERIFICA(d != nullptr && d->seq == seqGrant && d->t - t0 >= 3000 && d->t - t0 <= 3100);
  if (d) printf("   DONE primit la %lu ms dupa GRANT\n", d->t - t0);
  VERIFICA(g_mare[2] == "BLOCAT" && g_mare[6].empty());
  VERIFICA(g_t_desen_blocat_us >= g_t_done_us);  // DONE pleaca inaintea redesenarii
  VERIFICA(g_nivel[7] == LOW && g_nivel[6] == LOW);  // inapoi in repaus: ambele stinse
  VERIFICA(cadreCu(g_cadre_e2a, "$PING", t0, t0 + 1900) == 0);  // PING doar dupa 2 s de liniste
  ruleaza(1000);
  VERIFICA(g_porniri_buzzer == b0 + 1);  // un singur bip pentru acces acordat

  printf("S2 card neautorizat: DENY\n");
  t0 = millis();
  p0 = g_ecrane_permis;
  b0 = g_porniri_buzzer;
  VERIFICA(esp.trimiteComanda(TIP_DENY, 0));
  ruleaza(50);
  c = primul(EV_COMANDA_CONFIRMATA, t0);
  VERIFICA(c != nullptr && c->tip == TIP_DENY);
  VERIFICA(g_nivel[7] == HIGH && g_nivel[6] == LOW);  // rosu aprins
  VERIFICA(comutari(7, 1000) == 0);                   // ...continuu, fara clipire
  VERIFICA(g_ecrane_permis == p0 && g_mare[2] == "RESPINS" && randEcran(5) == "Acces refuzat");
  ruleaza(600);
  VERIFICA(comutari(7, 1000) == 0 && g_nivel[7] == LOW && g_nivel[6] == LOW);  // repaus: stinse
  VERIFICA(g_mare[2] == "BLOCAT");
  VERIFICA(g_porniri_buzzer == b0 + 3);               // trei bipuri pentru acces refuzat

  printf("S3 ACK pierdut -> retransmisie, fara dubla executie\n");
  t0 = millis();
  p0 = g_ecrane_permis;
  uint32_t retr0 = esp.statistici().retransmisii;
  int dup0 = aparitii("retransmisie - deja executata");
  g_pierde_cadre_a2e = 1;
  VERIFICA(esp.trimiteComanda(TIP_GRANT, 3000));
  ruleaza(500);
  c = primul(EV_COMANDA_CONFIRMATA, t0);
  VERIFICA(c != nullptr && c->tip == TIP_GRANT && c->t - t0 >= 300 && c->t - t0 < 400);
  VERIFICA(esp.statistici().retransmisii == retr0 + 1);
  VERIFICA(aparitii("retransmisie - deja executata") == dup0 + 1);
  VERIFICA(g_ecrane_permis == p0 + 1);  // o singura deschidere
  ruleaza(4000);

  printf("S4 cadru corupt -> NAK E1 -> retransmisie imediata\n");
  t0 = millis();
  uint32_t nak0 = esp.statistici().nakPrimite;
  g_corupe_cadre_e2a = 1;
  VERIFICA(esp.trimiteComanda(TIP_GRANT, 3000));
  ruleaza(200);
  VERIFICA(esp.statistici().nakPrimite == nak0 + 1);
  VERIFICA(cadreCu(g_cadre_a2e, "$NAK,0,E1*00", t0, millis()) == 1);
  c = primul(EV_COMANDA_CONFIRMATA, t0);
  VERIFICA(c != nullptr && c->t - t0 < 200);  // nu a mai asteptat timeout-ul de 300 ms
  ruleaza(4000);

  printf("S5 fir ESP32 -> Arduino intrerupt\n");
  t0 = millis();
  b0 = g_porniri_buzzer;
  g_taie_e2a = true;
  ruleaza(8000);
  const Ev* p = primul(EV_LEGATURA_PIERDUTA, t0);
  VERIFICA(p != nullptr && p->t - t0 >= 4000 && p->t - t0 <= 7000);
  if (p) printf("   ESP32: LEGATURA_PIERDUTA dupa %lu ms\n", p->t - t0);
  VERIFICA(comutari(13, 2000) >= 3 && g_nivel[7] == LOW);  // FARA_LEGATURA: clipeste LED-ul L, rosu stins
  VERIFICA(g_mare[2] == "EROARE" && randEcran(5) == "Fara legatura");
  unsigned long t1 = millis();
  p0 = g_ecrane_permis;
  VERIFICA(esp.trimiteComanda(TIP_GRANT, 3000));
  ruleaza(1200);
  const Ev* e = primul(EV_COMANDA_ESUATA, t1);
  VERIFICA(e != nullptr && e->t - t1 >= 850 && e->t - t1 <= 1000);
  if (e) printf("   ESP32: comanda esuata dupa %lu ms (3 incercari)\n", e->t - t1);
  VERIFICA(g_ecrane_permis == p0);  // usa ramane blocata
  VERIFICA(g_porniri_buzzer == b0);  // fara bip: nicio comanda nu a ajuns la Arduino
  g_taie_e2a = false;
  unsigned long t2 = millis();
  ruleaza(3000);
  const Ev* o = primul(EV_LEGATURA_OK, t2);
  VERIFICA(o != nullptr && o->t - t2 <= 2400);
  if (o) printf("   ESP32: LEGATURA_OK la %lu ms dupa refacerea firului\n", o->t - t2);
  VERIFICA(comutari(13, 1000) == 0 && g_nivel[13] == LOW && g_nivel[7] == LOW);  // inapoi in BLOCAT: L stins
  VERIFICA(g_mare[2] == "BLOCAT");

  printf("S6 fir Arduino -> ESP32 intrerupt\n");
  t0 = millis();
  p0 = g_ecrane_permis;
  dup0 = aparitii("retransmisie - deja executata");
  g_taie_a2e = true;
  VERIFICA(esp.trimiteComanda(TIP_GRANT, 3000));
  ruleaza(1200);
  VERIFICA(primul(EV_COMANDA_ESUATA, t0) != nullptr);
  VERIFICA(g_ecrane_permis == p0 + 1);  // Arduino a deschis o singura data
  VERIFICA(aparitii("retransmisie - deja executata") == dup0 + 2);
  g_taie_a2e = false;
  ruleaza(6000);
  VERIFICA(primul(EV_LEGATURA_OK, t0) != nullptr);

  printf("S7 dupa un PING, acelasi SEQ este tratat ca o comanda noua\n");
  asteaptaPing();
  dup0 = aparitii("retransmisie - deja executata");
  p0 = g_ecrane_permis;
  esp.trimiteBrut("$GRANT,5,3000*78");
  ruleaza(100);
  VERIFICA(g_ecrane_permis == p0 + 1);
  esp.trimiteBrut("$GRANT,5,3000*78");  // repetat imediat: duplicat
  ruleaza(100);
  VERIFICA(aparitii("retransmisie - deja executata") == dup0 + 1);
  t0 = millis();
  ruleaza(5000);  // usa se inchide, iar ESP32 trimite PING
  VERIFICA(cadreCu(g_cadre_e2a, "$PING", t0, millis()) >= 1);
  p0 = g_ecrane_permis;
  esp.trimiteBrut("$GRANT,5,3000*78");
  ruleaza(100);
  VERIFICA(g_ecrane_permis == p0 + 1);  // executat din nou
  VERIFICA(aparitii("retransmisie - deja executata") == dup0 + 1);
  ruleaza(4000);

  printf("S8 heartbeat in repaus\n");
  t0 = millis();
  ruleaza(10000);
  int pinguri = cadreCu(g_cadre_e2a, "$PING", t0, millis());
  printf("   %d PING-uri in 10 s\n", pinguri);
  VERIFICA(pinguri >= 4 && pinguri <= 6);
  VERIFICA(esp.conectat());
  VERIFICA(comutari(7, 500) == 0);
  printf("   cel mai lung loop() Arduino (cu redesenarea ecranului): %.1f ms\n",
         g_loop_max_us / 1000.0);
  VERIFICA(g_loop_max_us < 100000);  // mult sub timeout-ul ACK de 300 ms
  VERIFICA(g_depasiri_rx == 0);

  printf("S9 magistrala I2C blocata -> renuntam la ecran, accesul merge mai departe\n");
  t0 = millis();
  b0 = g_porniri_buzzer;
  g_i2c_blocat = true;
  VERIFICA(esp.trimiteComanda(TIP_GRANT, 3000));
  ruleaza(1000);
  c = primul(EV_COMANDA_CONFIRMATA, t0);
  VERIFICA(c != nullptr && c->t - t0 < 300);  // ACK-ul pleaca inaintea desenului
  VERIFICA(aparitii("eroare pe I2C, ecranul nu mai este folosit") == 1);
  int tr0 = g_transferuri;
  unsigned long tBlocat = millis();
  ruleaza(3000);
  d = primul(EV_USA_BLOCATA, t0);
  VERIFICA(d != nullptr && d->t - t0 >= 3000 && d->t - t0 <= 3300);
  if (d) printf("   DONE primit la %lu ms dupa GRANT\n", d->t - t0);
  VERIFICA(g_transferuri == tr0);  // dupa eroare, niciun transfer spre ecran
  VERIFICA(g_porniri_buzzer == b0 + 1 && g_nivel[6] == LOW);  // bip si verde ca de obicei
  VERIFICA(primul(EV_COMANDA_ESUATA, t0) == nullptr);
  ruleaza(5000);
  VERIFICA(esp.conectat() && primul(EV_LEGATURA_PIERDUTA, tBlocat) == nullptr);

  printf("S10 ecran fara VCC: liniile I2C stau la 0,5 V -> mesaj clar, accesul merge\n");
  g_i2c_blocat = false;
  g_ecran_conectat = false;
  g_linii_i2c_mv = 500;
  pornesteEcran();
  VERIFICA(aparitii("SDA = 49") == 1);  // ~500 mV, rotunjit de conversia ADC
  VERIFICA(aparitii("NEALIMENTAT") == 1 && aparitii("Ecran OLED negasit") == 1);
  VERIFICA(g_i2c_la_5v == 0);
  t0 = millis();
  VERIFICA(esp.trimiteComanda(TIP_GRANT, 3000));
  ruleaza(3500);
  VERIFICA(primul(EV_USA_BLOCATA, t0) != nullptr);

  if (detaliat) printf("\n----- consola placilor -----\n%s\n", g_consola.c_str());
  printf("%d verificari, %d esecuri\n", g_total, g_esecuri);
  return g_esecuri == 0 ? 0 : 1;
}
