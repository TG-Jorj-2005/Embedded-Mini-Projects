/*
 * Test pentru LED-uri si buzzer pe Arduino Uno (fara ESP32).
 * Pinii proiectului: LED verde = D6, LED rosu = D7, buzzer pasiv = D8.
 * Fiecare componenta are o rezistenta de 220 Ohm in serie.
 * Monitorul serial: 115200.
 *
 * Ciclul se repeta la nesfarsit:
 *   verde aprins 1 s -> rosu aprins 1 s -> bip 0,5 s -> pauza 1 s
 */
const uint8_t PIN_LED_VERDE = 6;
const uint8_t PIN_LED_ROSU = 7;
const uint8_t PIN_BUZZER = 8;
const unsigned int FRECVENTA_BUZZER_HZ = 2000;  // la fel ca in programul proiectului

unsigned long ciclu = 0;

void setup() {
  Serial.begin(115200);
  pinMode(PIN_LED_VERDE, OUTPUT);
  pinMode(PIN_LED_ROSU, OUTPUT);
  pinMode(PIN_BUZZER, OUTPUT);
  Serial.println(F("UNO: test LED-uri si buzzer pornit"));
}

void loop() {
  ciclu++;
  Serial.print(F("ciclul "));
  Serial.print(ciclu);
  Serial.println(F(": VERDE"));
  digitalWrite(PIN_LED_VERDE, HIGH);
  delay(1000);
  digitalWrite(PIN_LED_VERDE, LOW);

  Serial.println(F("   ROSU"));
  digitalWrite(PIN_LED_ROSU, HIGH);
  delay(1000);
  digitalWrite(PIN_LED_ROSU, LOW);

  Serial.println(F("   BIP"));
  tone(PIN_BUZZER, FRECVENTA_BUZZER_HZ);
  delay(500);
  noTone(PIN_BUZZER);

  delay(1000);
}
