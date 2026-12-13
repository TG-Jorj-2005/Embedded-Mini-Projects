/*
 * Test pentru legatura UART ESP32 <-> Arduino Uno (doar firele UART).
 * Pereche cu ../test_uart_uno.
 *
 * Aceiasi pini si aceeasi viteza ca programul proiectului:
 *   GPIO17 = TX2  (spre D2 Uno, prin 1 kOhm in serie)
 *   GPIO16 = RX2  (de la D3 Uno, prin divizorul 1 kOhm / 2 kOhm)
 *   9600 baud, 8N1. Monitorul serial: 115200.
 *
 * La fiecare secunda trimite "E>U <n>" si asteapta raspunsul "U>E <n>".
 * Daca Uno nu primeste nimic, trimite singur "U>E nimic"; mesajul acela
 * arata ca sensul Uno -> ESP32 merge, chiar daca sensul ESP32 -> Uno nu.
 */
#include <Arduino.h>
#include <string.h>
#include <stdlib.h>

static const int PIN_RX = 16;
static const int PIN_TX = 17;
static const unsigned long BAUD_LEGATURA = 9600;

char linie[32];
size_t lungime = 0;
unsigned long numar = 0;
unsigned long raspunsuriCorecte = 0;
unsigned long mesajeUno = 0;
unsigned long stricate = 0;
unsigned long ultimaTrimitere = 0;
unsigned long ultimulRezumat = 0;

static void afiseazaCurat(const char* s) {
  for (; *s; s++) Serial.write((*s >= 32 && *s < 127) ? *s : '?');
  Serial.println();
}

static void proceseazaLinie() {
  linie[lungime] = '\0';
  if (lungime == 0) return;
  if (strncmp(linie, "U>E ", 4) == 0) {
    mesajeUno++;
    const char* rest = linie + 4;
    if (strcmp(rest, "nimic") == 0) {
      Serial.println("primit de la Uno: U>E nimic (Uno spune ca nu primeste nimic de la ESP32)");
      return;
    }
    char* sfarsit = nullptr;
    unsigned long n = strtoul(rest, &sfarsit, 10);
    if (sfarsit != rest && *sfarsit == '\0' && n == numar) {
      raspunsuriCorecte++;
      Serial.printf("primit de la Uno: %s  (raspuns corect)\n", linie);
    } else {
      Serial.printf("primit de la Uno: %s  (asteptam %lu)\n", linie, numar);
    }
  } else {
    stricate++;
    Serial.print("mesaj stricat de la Uno: ");
    afiseazaCurat(linie);
  }
}

void setup() {
  Serial.begin(115200);
  Serial2.begin(BAUD_LEGATURA, SERIAL_8N1, PIN_RX, PIN_TX);
  delay(200);
  Serial.println();
  Serial.println("ESP32: test UART pornit (GPIO16=RX2, GPIO17=TX2, 9600)");
}

void loop() {
  while (Serial2.available()) {
    char c = (char)Serial2.read();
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
  if (acum - ultimaTrimitere >= 1000) {
    ultimaTrimitere = acum;
    numar++;
    Serial2.printf("E>U %lu\n", numar);
    Serial.printf("trimis spre Uno: E>U %lu\n", numar);
  }

  if (acum - ultimulRezumat >= 5000) {
    ultimulRezumat = acum;
    Serial.printf("REZUMAT ESP32: trimise %lu, raspunsuri corecte %lu, mesaje de la Uno %lu, stricate %lu\n",
                  numar, raspunsuriCorecte, mesajeUno, stricate);
  }
}
