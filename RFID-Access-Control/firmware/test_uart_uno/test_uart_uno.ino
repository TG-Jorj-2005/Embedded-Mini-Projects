/*
 * Test pentru legatura UART Arduino Uno <-> ESP32 (doar firele UART, fara
 * RC522, LED-uri externe sau ecran). Pereche cu ../test_uart_esp32.
 *
 * Aceiasi pini si aceeasi viteza ca programul proiectului:
 *   D2 = RX  (de la GPIO17 al ESP32, prin 1 kOhm in serie)
 *   D3 = TX  (spre GPIO16 al ESP32, prin divizorul 1 kOhm / 2 kOhm)
 *   9600 baud, 8N1. Monitorul serial: 115200.
 *
 * Ce face:
 *   1. La pornire verifica daca traseele lui D2 si D3 se ating pe breadboard.
 *   2. La fiecare mesaj "E>U <n>" primit de la ESP32 raspunde cu "U>E <n>".
 *   3. Daca nu primeste nimic timp de 2 s, trimite singur "U>E nimic", ca sa
 *      se poata verifica sensul Uno -> ESP32 si cand celalalt sens nu merge.
 *   4. LED-ul L de pe placa (D13) sta aprins cat timp vin mesaje corecte.
 */
#include <SoftwareSerial.h>
#include <string.h>

const uint8_t PIN_RX = 2;
const uint8_t PIN_TX = 3;
const uint8_t PIN_LED = LED_BUILTIN;
const unsigned long BAUD_LEGATURA = 9600;
const unsigned long BAUD_MONITOR = 115200;

SoftwareSerial legatura(PIN_RX, PIN_TX);

char linie[32];
uint8_t lungime = 0;
unsigned long ultimaPrimire = 0;
unsigned long ultimulSemn = 0;
unsigned long ultimulRezumat = 0;
unsigned long primite = 0;
unsigned long stricate = 0;
unsigned long trimise = 0;

// D3 iese, D2 asculta fara pull-up. Daca D2 copiaza de fiecare data starea
// lui D3, cele doua trasee sunt legate intre ele (fir sau rezistenta gresita).
// Uno conduce D3 direct, iar ESP32 ajunge la D2 doar prin 1 kOhm, deci la o
// atingere D2 urmeaza mereu D3, oricum ar fi linia ESP32.
static void verificaPinii() {
  pinMode(PIN_RX, INPUT);
  pinMode(PIN_TX, OUTPUT);
  uint8_t copiaza = 0;
  for (uint8_t i = 0; i < 20; i++) {
    digitalWrite(PIN_TX, LOW);
    delayMicroseconds(100);
    bool jos = digitalRead(PIN_RX) == LOW;
    digitalWrite(PIN_TX, HIGH);
    delayMicroseconds(100);
    bool sus = digitalRead(PIN_RX) == HIGH;
    if (jos && sus) copiaza++;
  }
  Serial.print(F("VERIFICARE D2-D3: "));
  if (copiaza == 20) {
    Serial.println(F("GRESIT - traseele lui D2 si D3 se ating"));
  } else {
    Serial.println(F("OK - D2 si D3 sunt separate"));
  }
}

static void afiseazaCurat(const char* s) {
  for (; *s; s++) Serial.write((*s >= 32 && *s < 127) ? *s : '?');
  Serial.println();
}

static void proceseazaLinie() {
  linie[lungime] = '\0';
  if (lungime == 0) return;
  if (strncmp(linie, "E>U ", 4) == 0) {
    primite++;
    ultimaPrimire = millis();
    legatura.print(F("U>E "));
    legatura.print(linie + 4);
    legatura.print('\n');
    trimise++;
    Serial.print(F("primit de la ESP32: "));
    Serial.print(linie);
    Serial.print(F("  -> raspuns: U>E "));
    Serial.println(linie + 4);
  } else {
    stricate++;
    Serial.print(F("mesaj stricat de la ESP32: "));
    afiseazaCurat(linie);
  }
}

void setup() {
  Serial.begin(BAUD_MONITOR);
  pinMode(PIN_LED, OUTPUT);
  Serial.println();
  Serial.println(F("UNO: test UART pornit (D2=RX, D3=TX, 9600)"));
  verificaPinii();

  legatura.begin(BAUD_LEGATURA);
  // Constructorul SoftwareSerial pune pull-up spre 5 V pe RX; D2 e legat la
  // ESP32 (3,3 V), deci il scoatem, ca in programul proiectului.
  pinMode(PIN_RX, INPUT);
}

void loop() {
  while (legatura.available()) {
    char c = (char)legatura.read();
    if (c == '\r') continue;
    if (c == '\n') {
      proceseazaLinie();
      lungime = 0;
    } else if (lungime < sizeof(linie) - 1) {
      linie[lungime++] = c;
    } else {
      lungime = 0;
      stricate++;
    }
  }

  unsigned long acum = millis();
  bool vinMesaje = primite > 0 && acum - ultimaPrimire < 1500;
  digitalWrite(PIN_LED, vinMesaje ? HIGH : LOW);

  if (acum - ultimaPrimire > 2000 && acum - ultimulSemn > 2000) {
    ultimulSemn = acum;
    legatura.print(F("U>E nimic\n"));
    trimise++;
    Serial.println(F("nu primesc nimic de la ESP32; trimit U>E nimic"));
  }

  if (acum - ultimulRezumat >= 5000) {
    ultimulRezumat = acum;
    Serial.print(F("REZUMAT UNO: primite corect "));
    Serial.print(primite);
    Serial.print(F(", stricate "));
    Serial.print(stricate);
    Serial.print(F(", trimise "));
    Serial.println(trimise);
  }
}
