/*
 * Test pentru cititorul RC522 legat la ESP32 (fara Wi-Fi si fara Arduino Uno).
 * Pinii proiectului: SDA=GPIO5, SCK=GPIO18, MOSI=GPIO23, MISO=GPIO19, RST=GPIO22,
 * 3.3V=3V3, GND=GND. Monitorul serial: 115200.
 *
 * La fiecare 5 s verifica firele pas cu pas:
 *   1. MISO: cu SDA jos, cititorul trebuie sa conduca linia MISO
 *      (arata ca are curent si ca firele 3.3V, GND, SDA si MISO sunt bune).
 *   2. Registrul de versiune, citit de 5 ori (trebuie sa fie mereu acelasi).
 *   3. Scrie si citeste inapoi un registru (verifica MOSI si SCK).
 *   4. Tine RST jos: cititorul trebuie sa se opreasca (verifica firul RST).
 * Intre verificari cauta carduri si afiseaza UID-ul.
 */
#include <SPI.h>
#include <MFRC522.h>

static const uint8_t P_SCK = 18, P_MISO = 19, P_MOSI = 23, P_SS = 5, P_RST = 22;
MFRC522 rfid(P_SS, P_RST);
unsigned long ultimaVerificare = 0;
bool totulOk = false;

// 'p' = pinul pluteste (nimic nu il conduce), '0'/'1' = e condus de cineva.
static char stare(uint8_t p) {
  pinMode(p, INPUT_PULLUP);   delayMicroseconds(300); int a = digitalRead(p);
  pinMode(p, INPUT_PULLDOWN); delayMicroseconds(300); int b = digitalRead(p);
  pinMode(p, INPUT);
  if (a && !b) return 'p';
  if (a && b) return '1';
  if (!a && !b) return '0';
  return '?';
}

static bool versiuneBuna(uint8_t v) {
  return v == 0x88 || v == 0x90 || v == 0x91 || v == 0x92 || v == 0x12 || v == 0x18;
}

static void verifica() {
  Serial.println();
  Serial.println("=== VERIFICARE RC522 ===");

  // 0. Starea firelor inainte ca ESP32 sa le conduca. La un cititor bun toate
  //    sunt 'p', in afara de cele pe care modulul are rezistente proprii.
  //    '1'/'0' fara motiv = firul e pus pe 3,3 V / GND sau pe alt pin.
  SPI.end();
  const uint8_t pini[] = {P_SS, P_SCK, P_MOSI, P_MISO, P_RST};
  const char* nume[] = {"SDA(5)", "SCK(18)", "MOSI(23)", "MISO(19)", "RST(22)"};
  Serial.print("0. Fire nelegate de ESP32:");
  for (int i = 0; i < 5; i++) Serial.printf(" %s=%c", nume[i], stare(pini[i]));
  Serial.println();
  // Daca SDA e tras in 1, verificam ca nu e legat direct la 3,3 V
  // (atunci nu l-am putea cobori, iar comanda in 0 ar scurtcircuita pinul).
  gpio_set_direction((gpio_num_t)P_SS, GPIO_MODE_INPUT_OUTPUT);
  gpio_set_level((gpio_num_t)P_SS, 0);
  delayMicroseconds(10);
  int ssCitit = gpio_get_level((gpio_num_t)P_SS);
  gpio_set_level((gpio_num_t)P_SS, 1);
  if (ssCitit) {
    Serial.println("   SDA(5) nu coboara in 0: firul de la GPIO5 e legat direct la 3,3 V. Opresc testul.");
    pinMode(P_SS, INPUT);
    totulOk = false;
    return;
  }

  // 1. MISO, cu pinii folositi ca GPIO obisnuiti
  pinMode(P_RST, OUTPUT); digitalWrite(P_RST, HIGH); delay(60);
  pinMode(P_SS, OUTPUT);  digitalWrite(P_SS, HIGH);  delayMicroseconds(100);
  char misoSus = stare(P_MISO);
  digitalWrite(P_SS, LOW); delayMicroseconds(100);
  char misoJos = stare(P_MISO);
  digitalWrite(P_SS, HIGH);
  bool pas1 = misoJos == '0' || misoJos == '1';
  Serial.printf("1. MISO cu SDA sus: %c, cu SDA jos: %c -> %s\n", misoSus, misoJos,
                pas1 ? "OK (are curent si raspunde)" : "GRESIT (nu raspunde: 3.3V, GND, SDA sau MISO)");

  // 2. Registrul de versiune
  SPI.begin(P_SCK, P_MISO, P_MOSI, P_SS);
  rfid.PCD_Init();
  uint8_t v[5];
  bool pas2 = true;
  for (int i = 0; i < 5; i++) {
    v[i] = rfid.PCD_ReadRegister(MFRC522::VersionReg);
    if (v[i] != v[0] || !versiuneBuna(v[i])) pas2 = false;
  }
  Serial.printf("2. Versiune: %02X %02X %02X %02X %02X -> %s\n", v[0], v[1], v[2], v[3], v[4],
                pas2 ? "OK" : "GRESIT");

  // 3. Scriere + citire inapoi (TReloadRegL e un registru de timer, inofensiv)
  rfid.PCD_WriteRegister(MFRC522::TReloadRegL, 0xA5);
  uint8_t r1 = rfid.PCD_ReadRegister(MFRC522::TReloadRegL);
  rfid.PCD_WriteRegister(MFRC522::TReloadRegL, 0x5A);
  uint8_t r2 = rfid.PCD_ReadRegister(MFRC522::TReloadRegL);
  bool pas3 = r1 == 0xA5 && r2 == 0x5A;
  Serial.printf("3. Scris A5/5A, citit %02X/%02X -> %s\n", r1, r2,
                pas3 ? "OK (MOSI si SCK merg)" : "GRESIT (MOSI sau SCK)");

  // 4. RST tinut jos: cititorul trebuie sa nu mai raspunda
  pinMode(P_RST, OUTPUT); digitalWrite(P_RST, LOW); delay(10);
  uint8_t vJos = rfid.PCD_ReadRegister(MFRC522::VersionReg);
  digitalWrite(P_RST, HIGH); delay(60);
  bool pas4 = pas2 && (!versiuneBuna(vJos) || vJos != v[0]);
  if (!pas2) {
    Serial.println("4. RST: nu se poate verifica pana nu merge pasul 2");
  } else {
    Serial.printf("4. Cu RST jos versiunea = %02X -> %s\n", vJos,
                  pas4 ? "OK (RST e legat)" : "GRESIT (firul RST nu ajunge la cititor)");
  }

  rfid.PCD_Init();
  totulOk = pas1 && pas2 && pas3 && pas4;
  Serial.println(totulOk ? "REZULTAT: TOTUL OK. Apropie un card de cititor."
                         : "REZULTAT: ceva nu e bine (vezi pasii GRESIT).");
}

void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println();
  Serial.println("ESP32: test RC522 pornit");
  verifica();
  ultimaVerificare = millis();
}

void loop() {
  if (millis() - ultimaVerificare >= 5000) {
    verifica();
    ultimaVerificare = millis();
  }
  if (totulOk && rfid.PICC_IsNewCardPresent() && rfid.PICC_ReadCardSerial()) {
    Serial.print("CARD citit, UID:");
    for (byte i = 0; i < rfid.uid.size; i++) Serial.printf(" %02X", rfid.uid.uidByte[i]);
    Serial.println();
    rfid.PICC_HaltA();
  }
  delay(50);
}
