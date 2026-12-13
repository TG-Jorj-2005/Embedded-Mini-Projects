/*
 * Sistem de control al accesului cu autentificare RFID si monitorizare Wi-Fi
 * Firmware pentru Arduino Uno R3 (ATmega328P, 5 V) - "executantul"
 * -----------------------------------------------------------------------------
 * Rol: primeste comenzi de la ESP32 prin UART si comanda ecranul OLED (arata starea
 * "usii": BLOCAT / PERMIS cu secundele ramase / RESPINS), LED-urile si buzzerul.
 * Arduino NU decide cine are acces: decizia se ia pe ESP32, care are lista de carduri.
 *
 * Fisiere: arduino_uno.ino (acest fisier) + protocol.h (comun cu ESP32).
 * Biblioteci: U8g2 (din Library Manager; folosim partea U8x8, doar text),
 *             Wire si SoftwareSerial (incluse in nucleul AVR).
 *
 * Conexiuni (detalii in docs/conexiuni.md):
 *   D2  <- TX ESP32 (GPIO17) printr-o rezistenta de 1 kOhm in serie (recomandat).
 *          3,3 V este citit ca "1" logic: VIH min ATmega328P = 0,6 x 5 V = 3,0 V.
 *          Pull-up-ul intern pe D2 este DEZACTIVAT in setup() - vezi comentariul de acolo.
 *   D3  -> RX ESP32 (GPIO16) PRIN DIVIZOR 1 kOhm / 2 kOhm (5 V -> 3,33 V)
 *   D6  -> LED verde + rezistenta 220 Ohm
 *   D7  -> LED rosu  + rezistenta 220 Ohm
 *   D8  -> buzzer (direct doar daca I <= 20 mA; altfel prin tranzistor)
 *   A4  -> SDA ecran OLED 0,96" (I2C, 128x64, controler SSD1306)
 *   A5  -> SCL ecran OLED
 *   5V  -> VCC ecran, GND -> GND ecran
 *   D13 -> LED-ul "L" de pe placa (nu se monteaza nimic): clipeste cat lipseste legatura
 *   GND -> GND ESP32 (OBLIGATORIU)
 *   D9 a ramas liber (era pentru servo-ul folosit intr-o varianta anterioara).
 *
 * Semnalizare: culorile apar doar ca raspuns la un card. In repaus ambele LED-uri sunt
 * stinse; acces acordat = verde 3 s + un bip; acces refuzat = rosu 1,5 s + trei bipuri.
 * Buzzerul suna doar cand se apropie un card (sau la comenzile de test d / r).
 *
 * De ce SoftwareSerial pe D2/D3 si nu Serial pe D0/D1? Pinii D0/D1 sunt legati
 * si la convertorul USB al placii: ii folosim pentru incarcarea programului si
 * pentru Serial Monitor (depanare). Asa nu trebuie deconectat ESP32-ul la fiecare
 * incarcare.
 *
 * Comenzi de test din Serial Monitor (115200 baud), fara ESP32:
 *   d = deschide 3 s,  r = semnal de refuz,  s = afiseaza starea,  ? = ajutor
 */

#include <Wire.h>
#include <U8x8lib.h>
#include "protocol.h"

#if defined(ARDUINO_ARCH_AVR)
#include <SoftwareSerial.h>
#endif

// ============================ PINI ============================
const uint8_t PIN_LEGATURA_RX = 2;  // de la TX ESP32
const uint8_t PIN_LEGATURA_TX = 3;  // spre RX ESP32, prin divizor de tensiune
const uint8_t PIN_LED_VERDE   = 6;
const uint8_t PIN_LED_ROSU    = 7;
const uint8_t PIN_BUZZER      = 8;
const uint8_t PIN_LED_LEGATURA = 13;  // LED-ul "L" de pe placa Uno (are rezistenta proprie)

// ============================ PARAMETRI ============================
// Buzzer ACTIV (are oscilator intern, suna la nivel HIGH) = true
// Buzzer PASIV (are nevoie de semnal dreptunghiular, tone()) = false
// Pe montajul real (25.11.2026) buzzerul doar tacanea la nivel HIGH: e pasiv, deci tone().
// Un buzzer pasiv cu bobina (16-42 Ohm) se leaga prin 100 Ohm in serie (sau tranzistor).
const bool BUZZER_ACTIV = false;
// Frecventa tonului. Cel mai tare suna la rezonanta buzzerului (fara fisa tehnica nu o
// stim; de obicei intre 2000 si 4000 Hz) - incercati si alte valori din acest interval.
const unsigned int FRECVENTA_BUZZER_PASIV_HZ = 2000;

// Ecranul OLED: modul de 0,96" cu 4 pini (GND VCC SCL SDA), 128x64 puncte, I2C.
// Adresa I2C e aleasa de o rezistenta pe spatele modulului: de obicei 0x3C, rar 0x3D.
// Programul le incearca pe amandoua; fara ecran, restul sistemului merge normal.
const uint8_t ADRESE_ECRAN[] = {0x3C, 0x3D};
// Fara timeout, un fir SDA/SCL atins de masa ar bloca Arduino pentru totdeauna (Wire
// asteapta la nesfarsit). 25 ms acopera si intarzierea data de receptia SoftwareSerial,
// care opreste intreruperile ~1 ms pentru fiecare octet primit.
const uint32_t TIMEOUT_I2C_US = 25000;

const unsigned long DURATA_REFUZ_MS       = 1500;  // cat timp ramane aprins LED-ul rosu
const unsigned long TIMEOUT_LEGATURA_MS   = 6000;  // fara cadru valid -> FARA_LEGATURA
const unsigned long DURATA_TEST_LEDURI_MS = 1000;  // la pornire
const uint16_t      DURATA_TEST_DESCHIDERE_MS = 3000;
const bool          PERMITE_COMENZI_TEST_USB = true;  // puneti false la prezentarea finala daca doriti
const bool          AFISEAZA_PING = false;            // true = afiseaza si PING/ACK periodice
const unsigned long BAUD_DEPANARE = 115200;

// ============================ OBIECTE ============================
#if defined(ARDUINO_ARCH_AVR)
SoftwareSerial legatura(PIN_LEGATURA_RX, PIN_LEGATURA_TX);
#else
// Arduino Uno R4 Minima / WiFi: Serial1 este pe D0 (RX) / D1 (TX), separat de USB.
// Mutati firele de pe D2/D3 pe D0/D1. (Varianta R4 nu a fost compilata/testata.)
#define legatura Serial1
#endif

// U8x8 scrie text direct in memoria ecranului (16 coloane x 8 randuri de caractere
// 8x8), fara o copie a imaginii in RAM: Uno are doar 2 KB de RAM, iar o copie
// completa (biblioteca U8g2 sau Adafruit) ar ocupa 1 KB.
// Daca imaginea apare decalata cu 2 coloane sau are o dunga de puncte pe margine,
// modulul are controler SH1106 in loc de SSD1306: puneti 1.
#define ECRAN_SH1106 0
#if ECRAN_SH1106
U8X8_SH1106_128X64_NONAME_HW_I2C ecran;
#else
U8X8_SSD1306_128X64_NONAME_HW_I2C ecran;
#endif

CititorLinii cititor;

// ============================ MASINA DE STARI ============================
enum Stare : uint8_t { FARA_LEGATURA, BLOCAT, DESCHIS, REFUZAT };
const char* const NUME_STARE[] = {"FARA_LEGATURA", "BLOCAT", "DESCHIS", "REFUZAT"};

Stare stare = FARA_LEGATURA;
unsigned long tIntrareStare = 0;
unsigned long tUltimMesajValid = 0;
uint16_t durataDeschidereMs = DURATA_TEST_DESCHIDERE_MS;
uint16_t seqDeschidere = 0;              // GRANT-ul care a deschis (pentru DONE)
uint16_t ultimSeqExecutat = 0;           // detectarea retransmisiilor
TipMesaj ultimTipExecutat = TIP_NECUNOSCUT;

// Ecran
bool ecranGasit = false;
bool legaturaAvuta = false;     // a existat legatura cu ESP32 de la pornire (alt mesaj)
int8_t ecranStareAfisata = -1;  // starea desenata acum pe ecran (-1 = nimic)
uint8_t ecranSecundeAfisate = 0;

// Buzzer (secventa de bipuri fara delay)
uint8_t bipuriRamase = 0;
bool bipPornit = false;
unsigned long tBip = 0;
uint16_t bipDurataOn = 0, bipDurataOff = 0;

// ============================ FUNCTII AJUTATOARE ============================
void buzzer(bool pornit) {
  if (BUZZER_ACTIV) {
    digitalWrite(PIN_BUZZER, pornit ? HIGH : LOW);
  } else if (pornit) {
    tone(PIN_BUZZER, FRECVENTA_BUZZER_PASIV_HZ);
  } else {
    noTone(PIN_BUZZER);
  }
}

void pornesteBipuri(uint8_t numar, uint16_t durataOn, uint16_t durataOff) {
  if (numar == 0) return;
  bipuriRamase = numar;
  bipDurataOn = durataOn;
  bipDurataOff = durataOff;
  bipPornit = true;
  tBip = millis();
  buzzer(true);
}

void actualizeazaBuzzer(unsigned long acum) {
  if (bipuriRamase == 0) return;
  if (bipPornit) {
    if (acum - tBip >= bipDurataOn) {
      buzzer(false);
      bipPornit = false;
      tBip = acum;
      bipuriRamase--;
    }
  } else if (acum - tBip >= bipDurataOff) {
    buzzer(true);
    bipPornit = true;
    tBip = acum;
  }
}

bool ecranInRegula();

uint16_t tensiuneMv(uint8_t pin) { return (uint16_t)((uint32_t)analogRead(pin) * 5000UL / 1023); }

// Verificare inainte de Wire.begin() (care porneste pull-up-urile interne): modulul are
// propriile rezistente pull-up (de obicei 4,7 kOhm) spre VCC-ul lui, deci un ecran
// alimentat tine SDA si SCL la ~3,3-5 V. Daca liniile stau jos, ecranul nu primeste VCC
// (atunci se alimenteaza "pe furis" prin SDA/SCL, abia raspunde la adresa si apoi blocheaza
// magistrala; asa s-a intamplat pe montajul real, 26.11.2026: 0,5 V pe ambele linii).
// A4 si A5 sunt si intrari analogice, deci putem masura tensiunea direct.
void verificaLiniiI2C() {
  pinMode(SDA, INPUT);
  pinMode(SCL, INPUT);
  uint16_t sda = tensiuneMv(SDA), scl = tensiuneMv(SCL);
  if (sda >= 2500 && scl >= 2500) return;
  Serial.print(F("Ecran OLED: SDA = "));
  Serial.print(sda);
  Serial.print(F(" mV, SCL = "));
  Serial.print(scl);
  Serial.println(F(" mV (trebuie ~3300-5000): ecranul pare NEALIMENTAT - verificati VCC -> 5V si GND"));
}

// Un ecran oprit la mijlocul unui transfer (de ex. Uno resetat cat desena) poate tine SDA
// jos pana primeste restul impulsurilor de ceas; resetul lui Uno nu il elibereaza, fiindca
// ecranul ramane alimentat. 9 impulsuri pe SCL si o conditie STOP il elibereaza ("bus
// clear" din specificatia I2C). Liniile sunt doar trase la masa sau lasate libere, niciodata
// conduse la 5 V: intai LOW (cat pinul e intrare, asta opreste si pull-up-ul), apoi OUTPUT.
void elibereazaLinie(uint8_t pin) { pinMode(pin, INPUT); }
void trageLaMasa(uint8_t pin) {
  digitalWrite(pin, LOW);
  pinMode(pin, OUTPUT);
}
void deblocheazaI2C() {
  elibereazaLinie(SDA);
  for (uint8_t i = 0; i < 9; i++) {
    trageLaMasa(SCL);
    delayMicroseconds(10);
    elibereazaLinie(SCL);
    delayMicroseconds(10);
  }
  trageLaMasa(SDA);  // STOP: SDA urca in timp ce SCL e sus
  delayMicroseconds(10);
  elibereazaLinie(SDA);
  delayMicroseconds(10);
}

// Cauta ecranul pe magistrala I2C si il porneste.
void pornesteEcran() {
  verificaLiniiI2C();
  deblocheazaI2C();
  Wire.begin();
  Wire.setWireTimeout(TIMEOUT_I2C_US, true);  // ramane valabil si dupa ecran.begin()
  for (uint8_t i = 0; i < sizeof(ADRESE_ECRAN); i++) {
    Wire.beginTransmission(ADRESE_ECRAN[i]);
    if (Wire.endTransmission() != 0) continue;  // nimeni nu a raspuns la adresa asta
    ecran.setI2CAddress(ADRESE_ECRAN[i] * 2);   // U8x8 vrea adresa deplasata cu un bit
    ecran.begin();  // initializare, golire, pornire
    ecran.setFont(u8x8_font_chroma48medium8_r);
    ecranGasit = true;
    Serial.print(F("Ecran OLED gasit la adresa 0x"));
    Serial.println(ADRESE_ECRAN[i], HEX);
    ecranInRegula();
    return;
  }
  Serial.println(F("Ecran OLED negasit (verificati SDA->A4, SCL->A5, VCC->5V, GND)"));
  Wire.clearWireTimeoutFlag();  // cautarea pe o magistrala blocata a expirat; nu mai conteaza
}

// Verificat dupa fiecare desen. Daca Wire a semnalat timeout (magistrala blocata, de
// ex. SDA atins de masa), renuntam la ecran: altfel fiecare transfer ar mai astepta
// 25 ms si ar intarzia confirmarile spre ESP32. Golim ecranul rand cu rand (~7
// transferuri I2C pe rand) si verificam dupa fiecare desen, deci o defectiune
// blocheaza programul o singura data, cateva sute de ms in cel mai rau caz.
bool ecranInRegula() {
  if (!Wire.getWireTimeoutFlag()) return true;
  Wire.clearWireTimeoutFlag();
  ecranGasit = false;
  Serial.println(F("Ecran OLED: eroare pe I2C, ecranul nu mai este folosit"));
  return false;
}

void golesteEcran() {
  for (uint8_t rand = 0; rand < 8 && ecranGasit; rand++) {
    ecran.clearLine(rand);
    ecranInRegula();
  }
}

void textCentrat(uint8_t rand, const char* text) {
  if (!ecranGasit) return;
  uint8_t n = strlen(text);
  ecran.drawString(n < 16 ? (16 - n) / 2 : 0, rand, text);
  ecranInRegula();
}

// Litere de 16x16 puncte (2 randuri, cel mult 8 caractere pe latime).
void textMareCentrat(uint8_t rand, const char* text) {
  if (!ecranGasit) return;
  uint8_t n = strlen(text);
  ecran.draw2x2String(n < 8 ? 8 - n : 0, rand, text);
  ecranInRegula();
}

// Secundele ramase pana se inchide usa, rotunjite in sus: 3, 2, 1.
uint8_t secundeRamase(unsigned long acum) {
  unsigned long trecut = acum - tIntrareStare;
  if (trecut >= durataDeschidereMs) return 0;
  return (uint8_t)((durataDeschidereMs - trecut + 999) / 1000);
}

// Ecranul se redeseneaza DOAR cand se schimba ceva: un ecran intreg inseamna ~1,5 KB
// pe I2C (cateva zeci de ms la 400 kHz), timp in care loop() nu citeste UART-ul. Octetii primiti
// intre timp asteapta in bufferul SoftwareSerial (64 de octeti), iar ACK-ul a plecat
// deja (proceseazaLinie confirma inainte de a executa).
void actualizeazaEcran(unsigned long acum) {
  if (!ecranGasit) return;
  if (ecranStareAfisata != (int8_t)stare) {
    ecranStareAfisata = (int8_t)stare;
    golesteEcran();
    textCentrat(0, "Acces RFID");
    switch (stare) {
      case BLOCAT:
        textMareCentrat(2, "BLOCAT");
        textCentrat(5, "Apropiati");
        textCentrat(6, "cardul");
        break;
      case DESCHIS:
        textMareCentrat(2, "PERMIS");
        textCentrat(5, "Usa deschisa");
        ecranSecundeAfisate = 0;  // secundele se deseneaza imediat mai jos
        break;
      case REFUZAT:
        textMareCentrat(2, "RESPINS");
        textCentrat(5, "Acces refuzat");
        break;
      case FARA_LEGATURA:
        textMareCentrat(2, legaturaAvuta ? "EROARE" : "PORNIRE");
        textCentrat(5, legaturaAvuta ? "Fara legatura" : "Se asteapta");
        textCentrat(6, legaturaAvuta ? "cu ESP32" : "ESP32");
        break;
    }
  }
  if (stare == DESCHIS) {
    uint8_t s = secundeRamase(acum);
    if (s != 0 && s != ecranSecundeAfisate) {
      ecranSecundeAfisate = s;
      char text[6];
      snprintf(text, sizeof(text), "%2u s", (unsigned)s);  // mereu 4 caractere
      textMareCentrat(6, text);
    }
  }
}

// Culorile apar doar ca raspuns la un card:
//   BLOCAT (repaus) -> ambele LED-uri stinse
//   DESCHIS         -> verde aprins (acces acordat)
//   REFUZAT         -> rosu aprins (acces refuzat)
//   FARA_LEGATURA   -> LED-urile externe stinse; LED-ul "L" de pe placa clipeste 1 Hz
void actualizeazaLeduri(unsigned long acum) {
  bool verde = (stare == DESCHIS);
  bool rosu = (stare == REFUZAT);
  bool ledLegatura = (stare == FARA_LEGATURA) && ((acum / 500) % 2 == 0);
  digitalWrite(PIN_LED_VERDE, verde ? HIGH : LOW);
  digitalWrite(PIN_LED_ROSU, rosu ? HIGH : LOW);
  digitalWrite(PIN_LED_LEGATURA, ledLegatura ? HIGH : LOW);
}

void schimbaStare(Stare noua) {
  if (noua != stare) {
    Serial.print(F("STARE: "));
    Serial.print(NUME_STARE[stare]);
    Serial.print(F(" -> "));
    Serial.println(NUME_STARE[noua]);
  }
  stare = noua;
  tIntrareStare = millis();
}

void trimite(TipMesaj tip, uint16_t seq, const char* extra, bool afiseaza) {
  char buf[PROTO_LUNGIME_MAX + 2];
  size_t n = protoConstruieste(buf, sizeof(buf), tip, seq, extra);
  if (n == 0) return;
  legatura.write((const uint8_t*)buf, n);
  if (afiseaza) {
    Serial.print(F("-> "));
    Serial.print(buf);  // buf contine deja '\n'
  }
}

// ============================ ACTIUNI ============================
void deschide(uint16_t durataMs, uint16_t seq) {
  durataDeschidereMs = durataMs;
  seqDeschidere = seq;
  schimbaStare(DESCHIS);       // reporneste temporizarea (si daca era deja deschis)
  pornesteBipuri(1, 150, 0);   // un bip scurt = acces permis
}

void refuza() {
  if (stare == DESCHIS) {
    // Usa este deja deschisa de un card valid: doar semnalizam, nu inchidem brusc.
    pornesteBipuri(3, 80, 80);
    return;
  }
  schimbaStare(REFUZAT);
  pornesteBipuri(3, 150, 100);  // trei bipuri = acces refuzat
}

void proceseazaLinie(const char* linie) {
  bool ePing = strncmp(linie, "$PING,", 6) == 0;
  if (!ePing || AFISEAZA_PING) {
    Serial.print(F("<- "));
    Serial.println(linie);
  }

  Mesaj m;
  RezultatDecodare r = protoDecodeaza(linie, m);
  if (r != REZ_OK) {
    // La checksum/format gresit nu avem incredere in SEQ, raspundem cu SEQ = 0.
    uint16_t seq = (r == REZ_ERR_COMANDA || r == REZ_ERR_PARAM) ? m.seq : 0;
    trimite(TIP_NAK, seq, protoCodEroare(r), true);
    return;
  }

  // Orice cadru valid dovedeste ca ESP32 functioneaza si legatura e buna.
  tUltimMesajValid = millis();
  if (stare == FARA_LEGATURA) {
    legaturaAvuta = true;
    schimbaStare(BLOCAT);
  }

  switch (m.tip) {
    case TIP_PING:
      trimite(TIP_ACK, m.seq, NULL, AFISEAZA_PING);
      // ESP32 trimite PING doar cand nu are nicio comanda neconfirmata, iar pe un fir
      // UART cadrele ajung in ordine. Deci dupa un PING nu mai poate veni o retransmisie
      // a comenzii anterioare: putem "uita" ultimul SEQ executat. Astfel, o comanda noua
      // nu poate fi confundata cu un duplicat (de ex. dupa ce contorul SEQ se reia de la 1).
      ultimSeqExecutat = 0;
      ultimTipExecutat = TIP_NECUNOSCUT;
      break;

    case TIP_GRANT:
    case TIP_DENY:
      trimite(TIP_ACK, m.seq, NULL, true);  // confirmam intai, apoi executam
      if (m.seq == ultimSeqExecutat && m.tip == ultimTipExecutat) {
        // ESP32 a retransmis pentru ca nu a primit ACK-ul nostru: nu executam de doua ori.
        Serial.println(F("   (retransmisie - deja executata)"));
        break;
      }
      ultimSeqExecutat = m.seq;
      ultimTipExecutat = m.tip;
      if (m.tip == TIP_GRANT) {
        deschide(m.valoare, m.seq);
      } else {
        refuza();
      }
      break;

    default:
      // ACK/NAK/READY/DONE circula doar Arduino -> ESP32; invers nu au sens.
      trimite(TIP_NAK, m.seq, protoCodEroare(REZ_ERR_COMANDA), true);
      break;
  }
}

void afiseazaStare() {
  Serial.print(F("Stare: "));
  Serial.print(NUME_STARE[stare]);
  Serial.print(F(" | ultim cadru valid acum "));
  Serial.print((millis() - tUltimMesajValid) / 1000);
  Serial.print(F(" s | ultim SEQ executat: "));
  Serial.println(ultimSeqExecutat);
}

void afiseazaAjutor() {
  Serial.println(F("Comenzi test: d = deschide 3 s, r = refuz, s = stare, ? = ajutor"));
}

void proceseazaConsolaUsb() {
  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c == '\r' || c == '\n' || c == ' ') continue;
    if (c == 's') {
      afiseazaStare();
    } else if (c == '?') {
      afiseazaAjutor();
    } else if (!PERMITE_COMENZI_TEST_USB) {
      Serial.println(F("Comenzile de test sunt dezactivate (PERMITE_COMENZI_TEST_USB)."));
    } else if (c == 'd') {
      Serial.println(F("TEST local: deschidere"));
      deschide(DURATA_TEST_DESCHIDERE_MS, 0);  // SEQ 0 = test local, nu se trimite DONE
    } else if (c == 'r') {
      Serial.println(F("TEST local: refuz"));
      refuza();
    } else {
      afiseazaAjutor();
    }
  }
}

// ============================ SETUP / LOOP ============================
void setup() {
  Serial.begin(BAUD_DEPANARE);
  legatura.begin(PROTO_BAUD);
#if defined(ARDUINO_ARCH_AVR)
  // IMPORTANT (compatibilitate 3,3 V / 5 V): constructorul SoftwareSerial activeaza
  // pull-up-ul intern (20-50 kOhm spre 5 V) pe pinul RX (SoftwareSerial.cpp, setRX:
  // "pullup for normal logic!"). D2 este legat la GPIO17 al ESP32, care NU tolereaza 5 V;
  // cand ESP32 e in reset sau nealimentat, pull-up-ul ar trage pinul lui spre 5 V.
  // Il dezactivam: linia este oricum condusa activ (push-pull) de TX-ul ESP32.
  // begin()/listen() nu mai modifica modul pinului, deci setarea ramane valabila.
  pinMode(PIN_LEGATURA_RX, INPUT);
#endif

  pinMode(PIN_LED_VERDE, OUTPUT);
  pinMode(PIN_LED_ROSU, OUTPUT);
  pinMode(PIN_LED_LEGATURA, OUTPUT);
  pinMode(PIN_BUZZER, OUTPUT);
  buzzer(false);

  // Fail-secure: la orice pornire usa (simulata) este inchisa; pana la primul cadru
  // valid de la ESP32 ecranul arata PORNIRE / "Se asteapta ESP32".
  pornesteEcran();
  actualizeazaEcran(millis());

  // Test vizual la pornire: ambele LED-uri aprinse 1 s, ca sa se vada ca sunt legate.
  // Fara bip: buzzerul suna doar cand se apropie un card de cititor.
  digitalWrite(PIN_LED_VERDE, HIGH);
  digitalWrite(PIN_LED_ROSU, HIGH);
  delay(DURATA_TEST_LEDURI_MS);
  digitalWrite(PIN_LED_VERDE, LOW);
  digitalWrite(PIN_LED_ROSU, LOW);

  Serial.println(F("=== Acces RFID - Arduino Uno pornit ==="));
  afiseazaAjutor();

  trimite(TIP_READY, 0, NULL, true);  // anuntam ESP32 ca am (re)pornit
  tUltimMesajValid = millis();
  schimbaStare(FARA_LEGATURA);  // pana la primul cadru valid de la ESP32
}

void loop() {
  // 1. Receptia UART: asamblam linii si le procesam
  while (legatura.available()) {
    RezultatCitire r = cititor.adauga((char)legatura.read());
    if (r == CITIRE_LINIE) {
      proceseazaLinie(cititor.linie());
    } else if (r == CITIRE_PREA_LUNGA) {
      Serial.println(F("<- (linie prea lunga, ignorata)"));
      trimite(TIP_NAK, 0, protoCodEroare(REZ_ERR_FORMAT), true);
    }
  }

  proceseazaConsolaUsb();

  // 2. Tranzitiile temporizate ale masinii de stari
  unsigned long acum = millis();
  switch (stare) {
    case DESCHIS:
      if (acum - tIntrareStare >= durataDeschidereMs) {
        // DONE pleaca inaintea redesenarii ecranului (pasul 3), ca ESP32 sa afle
        // imediat ca usa s-a inchis.
        if (seqDeschidere != 0) trimite(TIP_DONE, seqDeschidere, NULL, true);
        schimbaStare(BLOCAT);
      }
      break;
    case REFUZAT:
      if (acum - tIntrareStare >= DURATA_REFUZ_MS) schimbaStare(BLOCAT);
      break;
    case BLOCAT:
      if (acum - tUltimMesajValid >= TIMEOUT_LEGATURA_MS) {
        Serial.println(F("ESP32 nu mai trimite nimic - legatura pierduta"));
        schimbaStare(FARA_LEGATURA);
      }
      break;
    case FARA_LEGATURA:
      break;  // iesirea se face la primul cadru valid (in proceseazaLinie)
  }

  // 3. Iesirile. Recitim timpul: pasul 2 poate fi setat tIntrareStare DUPA citirea
  // de mai sus, iar "acum - t" (fara semn) ar deveni un numar urias.
  acum = millis();
  actualizeazaBuzzer(acum);
  actualizeazaLeduri(acum);
  actualizeazaEcran(acum);  // ultimul: o redesenare dureaza cateva zeci de ms
}
