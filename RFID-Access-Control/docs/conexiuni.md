# Schema de conectare și asamblarea

Documentul conține livrabilul 4 (schema de conectare, alimentarea, nivelurile de tensiune) și partea de asamblare din livrabilul 7. Configurarea Wi‑Fi, încărcarea programelor și pornirea sunt descrise în [README.md](../README.md#configurare).

> **Regula de aur:** ESP32 și RC522 lucrează la **3,3 V** și **nu tolerează 5 V** pe pini (fișa ESP32: VIH max = VDD + 0,3 V; fișa MFRC522: VI max = VDD + 0,5 V). Arduino Uno lucrează la **5 V**. Orice semnal care pleacă de la Arduino spre ESP32 trece printr-un **divizor** sau printr-un **convertor de nivel**, iar firmware-ul Arduino **dezactivează pull-up-ul intern spre 5 V** de pe pinul legat la ESP32 (vezi §4). Toate masele (GND) se leagă împreună.
>
> Marcaje folosite: **[Verificat]** = valoare luată din documentația oficială citată în §7; **[Presupunere]** = valoare uzuală, nedocumentată oficial, de confirmat pe hardware.

---

## 1. Presupuneri despre plăci

| Placă | Presupunere | Etichete pe placă |
|---|---|---|
| ESP32 | **ESP32 DevKit cu modul ESP32-WROOM-32 sau WROOM-32E**: ESP32-DevKitC V4 (38 de pini) sau „DOIT ESP32 DEVKIT V1” (30 de pini). Arduino IDE: *ESP32 Dev Module* | pinii apar ca `D5`, `D18`, `RX2`, `TX2`, `3V3`, `GND`, `VIN` sau direct `IO5`, `IO18`, `IO16`... Contează **numărul GPIO**, nu poziția fizică |
| Arduino | **Arduino Uno R3** (ATmega328P) sau o clonă compatibilă (convertor USB CH340) | `2`, `3`, `~6`... `5V`, `3.3V`, `GND`, `VIN` |
| RC522 | Modul albastru RC522 (8 pini: SDA, SCK, MOSI, MISO, IRQ, GND, RST, 3.3V) | ordinea pinilor diferă de la un producător la altul; citiți eticheta |

Pentru alte variante de placă, vedeți [§5 Adaptări](#5-adaptări-pentru-alte-plăci).

---

## 2. Tabelele de conectare

### 2.1 RC522 ↔ ESP32 (SPI, totul la 3,3 V)

| Pin RC522 | Placă | Pin ESP32 | Alimentare / nivel | Observații |
|---|---|---|---|---|
| **3.3V** | ESP32 | **3V3** | 3,3 V | **NU la 5 V**. **[Verificat]** MFRC522: alimentare 2,5–3,6 V (tipic 3,3 V), maximum absolut 4,0 V; consum tipic ~75 mA (driverul de antenă: tipic 60 mA, maximum 100 mA). **[Presupunere]** Regulatorul de pe DevKit acoperă RC522 + ESP32 (Wi‑Fi: până la 240 mA la emisie; Espressif recomandă o sursă de 3,3 V de cel puțin 500 mA). Valoarea exactă a regulatorului e pe schema plăcii voastre |
| **GND** | ESP32 | **GND** | – | – |
| **SDA** (SS / CS) | ESP32 | **GPIO5** | 3,3 V | selecția cipului. GPIO5 este pin de *strapping* (pull-up intern la reset), dar RC522 nu îl trage în 0, așa că pornirea e normală. E pinul SS implicit al VSPI |
| **SCK** | ESP32 | **GPIO18** | 3,3 V | ceasul SPI (VSPI) |
| **MOSI** | ESP32 | **GPIO23** | 3,3 V | date ESP32 → RC522 |
| **MISO** | ESP32 | **GPIO19** | 3,3 V | date RC522 → ESP32 |
| **RST** | ESP32 | **GPIO22** | 3,3 V | reset / power-down; biblioteca îl comandă la `PCD_Init()` |
| **IRQ** | – | **neconectat** | – | programul interoghează cititorul periodic (*polling*), deci întreruperea nu e folosită |

### 2.2 Legătura UART ESP32 ↔ Arduino

| Semnal | De la | La | Componente pe traseu | Niveluri | Observații |
|---|---|---|---|---|---|
| ESP32 → Arduino | **GPIO17** (TX2) | **D2** (RX `SoftwareSerial`) | **1 kΩ în serie** (recomandat) | 3,3 V intră într-o intrare de 5 V | ATmega328P vede „1” logic de la 0,6 × 5 V = **3,0 V**. Firmware-ul **dezactivează pull-up-ul intern** al D2: `SoftwareSerial` l-ar activa spre 5 V. Rezistența limitează curentul dacă Arduino e nealimentat. Vezi [§4](#4-nivelurile-de-tensiune-33-v-și-5-v) |
| Arduino → ESP32 | **D3** (TX `SoftwareSerial`) | **GPIO16** (RX2) | **divizor: 1 kΩ în serie + 2 kΩ la GND** | 5 V → **3,33 V** | **obligatoriu**: 5 V direct pe GPIO16 depășește maximul admis (VDD + 0,3 V ≈ 3,6 V) |
| Masă | **GND** Arduino | **GND** ESP32 | fir | – | **obligatoriu**: fără masă comună, nivelurile logice nu au referință și apar erori de sumă de control sau tăcere totală |

Schema divizorului:

```
 Arduino D3 (TX, 0/5 V) ──[ R1 = 1 kΩ ]──┬──────► ESP32 GPIO16 (RX2)
                                         │
                                     [ R2 = 2 kΩ ]      (sau 2 × 1 kΩ în serie)
                                         │
                                        GND (comun)

 Vout = 5 V × R2 / (R1 + R2) = 5 × 2 / 3 = 3,33 V
```

Alegerea valorilor (verificată pe cazul cel mai defavorabil):

- **Raportul** R2 / (R1 + R2) trebuie să fie ≤ ~0,67. Un port USB poate da până la 5,25 V (specificația USB 2.0), iar 5,25 × 2/3 = 3,5 V, încă sub VDD + 0,3 ≈ 3,6 V. Alternative bune: **2 × 1 kΩ în serie** în loc de 2 kΩ; **1,8 kΩ + 3,3 kΩ** → 3,24 V (3,40 V la 5,25 V). De evitat: 4,7 kΩ + 10 kΩ, care dă 3,57 V la 5,25 V, la limită.
- **Valori mici (kΩ, nu zeci de kΩ).** Nucleul ESP32 3.3.x **activează implicit pull-up-ul intern pe RX** (~45 kΩ spre 3,3 V, conform fișei). Cu 1 kΩ / 2 kΩ (rezistență echivalentă 0,67 kΩ), nivelul LOW rămâne ~0,05 V. Cu 10 kΩ / 20 kΩ ar urca la ~0,4 V, iar marja față de VIL max (0,25 × VDD ≈ 0,83 V) s-ar înjumătăți.
- **Prețul valorilor mici:** dacă ESP32 e nealimentat, iar Arduino are TX = HIGH, prin R1 intră ~4 mA în pinul ESP32 oprit, prin diodele lui de protecție. Nu lăsați mult timp ESP32 oprit cu Arduino pornit și firele conectate (vezi §3).

### 2.3 Perifericele Arduino

| Componentă | Pin componentă | Placă | Pin | Alimentare | Observații |
|---|---|---|---|---|---|
| LED verde | anod (piciorul lung) | Arduino | **D6** prin **220 Ω** | din pin, 5 V | catodul (piciorul scurt, partea teșită) la GND; I ≈ (5 − 2,1) / 220 ≈ 13 mA |
| LED roșu | anod | Arduino | **D7** prin **220 Ω** | din pin, 5 V | catodul la GND; I ≈ (5 − 2,0) / 220 ≈ 14 mA |
| Buzzer activ | + (piciorul lung / marcaj „+”) | Arduino | **D8** | din pin, 5 V | − la GND. Doar dacă fișa lui indică **≤ 20 mA**. **[Verificat]** ATmega328P: nivelurile sunt garantate până la 20 mA pe pin (condiția de test), cu maximum absolut 40 mA. Altfel folosiți un modul cu tranzistor sau schema de mai jos |
| Buzzer – modul (3 pini) | I/O (S) / VCC / GND | Arduino | **D8** / 5V / GND | 5 V | pentru module cu logică inversată (sună pe LOW), schimbați logica în `buzzer()` |
| Buzzer pasiv **piezo** | + / − | Arduino | **D8** prin 100 Ω / GND | – | setați `BUZZER_ACTIV = false` (sunetul se generează cu `tone()`, care folosește timerul 2). **[Presupunere]** Un buzzer pasiv **electromagnetic** (bobină de ordinul zecilor de Ω) ar cere peste 20 mA: folosiți tranzistorul |
| Ecran OLED 0,96″ (I²C, SSD1306) | GND | Arduino | **GND** (sau șina de GND comun) | – | citiți numele scrise lângă pini: la unele module ordinea este VCC, GND |
| Ecran OLED | VCC | Arduino | **5V** | 5 V din USB-ul Uno; **[Presupunere]** ~10–20 mA | majoritatea modulelor au pe spate un regulator de 3,3 V și acceptă 3,3–5 V; verificați pe modulul vostru. **Nu** din 3V3: rezistențele pull-up de pe modul ar ridica SDA/SCL doar la ~3,3 V, sub pragul garantat al pinilor I²C ai Uno (VIH = 0,7 × VCC = 3,5 V) |
| Ecran OLED | SCL | Arduino | **A5** (sau pinul „SCL” de lângă AREF, e același semnal) | – | I²C hardware (TWI) la 400 kHz |
| Ecran OLED | SDA | Arduino | **A4** (sau pinul „SDA” de lângă AREF) | – | rezistențele pull-up sunt pe modul; `Wire.begin()` activează și pull-up-urile interne. **[Presupunere]** SSD1306 tolerează nivelurile de 5 V aduse de pull-up-uri: modulele ieftine nu au adaptor de nivel, dar sunt vândute pentru 3,3–5 V și sunt folosite larg cu Uno |

Varianta cu tranzistor pentru un buzzer care consumă mult (opțional):

```
 D8 ──[1 kΩ]──► B   BC547 / 2N2222 (NPN)
                C ◄── (−) buzzer (+) ── +5 V
                E ──► GND
 (pentru buzzere electromagnetice: diodă 1N4148 în paralel cu buzzerul, catodul spre +5 V)
```

### 2.4 Rezumat pe pini

| ESP32 | Conectat la | | Arduino Uno | Conectat la |
|---|---|---|---|---|
| 3V3 | RC522 3.3V | | D2 | 1 kΩ → ESP32 GPIO17 |
| GND | RC522 GND, GND Arduino | | D3 | divizor → ESP32 GPIO16 |
| GPIO5 | RC522 SDA | | D6 | 220 Ω → LED verde |
| GPIO18 | RC522 SCK | | D7 | 220 Ω → LED roșu |
| GPIO19 | RC522 MISO | | D8 | buzzer |
| GPIO23 | RC522 MOSI | | A4 / A5 | SDA / SCL ecran OLED |
| GPIO22 | RC522 RST | | GND | GND ESP32, LED-uri, buzzer, ecran |
| GPIO16 (RX2) | divizor ← Arduino D3 | | 5V | VCC ecran OLED |
| GPIO17 (TX2) | 1 kΩ → Arduino D2 | | D0 / D1, D9 | **liberi** (D0/D1: USB, încărcare program, Serial Monitor) |
| USB | laptop | | USB | laptop |

---

## 3. Alimentare și masă

```
  USB laptop ──► ESP32 DevKit ──3V3──► RC522
  USB laptop ──► Arduino Uno ──pini──► LED-uri, buzzer, SDA/SCL ecran
                             └──5V───► VCC ecran OLED

  GND comun (punct „stea” pe breadboard):
  GND ESP32 ─── GND Arduino ─── GND ecran
```

| Element | Sursa recomandată | De evitat | De ce |
|---|---|---|---|
| ESP32 | USB de la laptop | a doua sursă simultană (pinul 5V sau 3V3) | regulatorul de pe placă produce 3,3 V și pentru RC522. **[Verificat]** Ghidul ESP32-DevKitC V4: USB, pinul 5V și pinul 3V3 sunt surse **reciproc exclusive**, se folosește *una singură* |
| Arduino | USB de la laptop (alt port sau hub) | – | – |
| RC522 | pinul 3V3 al ESP32 | pinul 5V de pe orice placă | **[Verificat]** MFRC522: alimentare maximă 3,6 V (maximum absolut 4,0 V) |
| Ecran OLED | pinul 5V al Uno | pinul 3V3 (vezi §2.3) | consum mic, de ordinul zecilor de mA. **[Verificat]** schema oficială Uno R3 are pe USB siguranța resetabilă F1 (MF-MSMF050-2, 500 mA), din care se alimentează toată placa: LED-urile, buzzerul și ecranul încap cu mult sub ea |

**Nu legați între ele pinii 5V/VIN ai celor două plăci** cât timp amândouă sunt alimentate prin USB: două surse în paralel pot trimite curent una în cealaltă. Legați **doar masele**.

**Alimentați ambele plăci împreună** când firele UART sunt conectate. Dacă o placă e oprită și cealaltă pornită, semnalul de pe UART intră în pinul plăcii oprite prin diodele ei de protecție. Rezistențele de 1 kΩ limitează curentul la câțiva mA, dar starea rămâne în afara specificațiilor. Când lucrați mult timp doar cu o placă, scoateți firele UART.

---

## 4. Nivelurile de tensiune 3,3 V și 5 V

Valorile de mai jos vin din fișele oficiale (ESP32 v5.3, tabelul 5-3; ATmega328P DS40002061B, §30.2) și din sursele bibliotecilor (vezi §7).

| Sens | Ieșire | Prag la intrare | Concluzie |
|---|---|---|---|
| Arduino D3 → ESP32 GPIO16 | ATmega328P: „1” ≈ 5 V (VOH ≥ 4,2 V la 20 mA) | ESP32: VIH min = 0,75 × VDD = **2,48 V**, **VIH max = VDD + 0,3 ≈ 3,6 V**; VIL max = 0,25 × VDD ≈ 0,83 V | 5 V **depășește** maximul → **divizor obligatoriu**. După divizor: 3,33 V (≥ 2,48 și ≤ 3,6) ✔. Cu pull-up-ul intern al ESP32 pe RX (~45 kΩ, activ implicit în nucleul 3.3.x), nivelul LOW e ~0,05 V ✔ |
| ESP32 GPIO17 → 1 kΩ → Arduino D2 | ESP32: VOH min = 0,8 × VDD = **2,64 V** (la curentul de test), ~VDD ≈ 3,3 V când intrarea nu consumă curent | ATmega328P la VCC = 5 V: VIH min = 0,6 × VCC = **3,0 V** | Intrarea D2 nu consumă curent (pull-up dezactivat), deci D2 ajunge la ~3,3 V, peste 3,0 V. Funcționează de regulă, dar **marja e mică**: ~0,3 V la VCC = 5,0 V, ~0,15 V la 5,25 V. Valorile minime garantate din fișe nu o asigură (2,64 V < 3,0 V) |

**De ce se dezactivează pull-up-ul de pe D2.** **[Verificat]** Constructorul `SoftwareSerial` (ArduinoCore-avr 1.8.8, `setRX`) face `digitalWrite(rx, HIGH)`, adică activează rezistența internă de **20–50 kΩ spre 5 V** (RPU din fișa ATmega328P). Pe un fir direct spre GPIO17, ea ar trage pinul ESP32 spre 5 V oricând ESP32 nu îl conduce: în reset, la încărcarea programului sau când e oprit. Pinul ar ajunge peste VDD + 0,3 V. `setup()` face `pinMode(PIN_LEGATURA_RX, INPUT)` după `legatura.begin()`, iar `begin()` și `listen()` nu mai modifică modul pinului (verificat în sursă și în simularea pe PC). Consecința: cât ESP32 e în reset, D2 rămâne „în aer” și poate culege zgomot. Protocolul îl ignoră (cadre fără `$` sau cu suma de control greșită primesc `NAK`, care e ignorat).

**Ce înseamnă pentru voi:**

- **Varianta A (minimală, folosită în proiect):** pe linia ESP32 → Arduino, 1 kΩ în serie (pull-up-ul dezactivat din firmware); pe linia Arduino → ESP32, divizorul 1 kΩ / 2 kΩ. Dacă testul T7 sau statisticile arată multe `NAK E1/E2` sau cadre pierdute în sensul ESP32 → Arduino, treceți la varianta B.
- **Varianta B (recomandată dacă aveți modulul):** un **convertor de nivel bidirecțional cu BSS138** (4 canale). Pinul **HV** se leagă la 5V Arduino, **LV** la 3V3 ESP32, **GND** la masa comună. Canalul 1 duce GPIO17 ↔ D2, canalul 2 duce GPIO16 ↔ D3. Cu el nu se mai montează nici divizorul, nici rezistența serie, iar nivelul HIGH pe D2 devine 5 V (marjă completă). **[Presupunere]** Modulele uzuale au rezistențe de pull-up de 10 kΩ pe ambele părți; verificați modulul vostru.
- **Nu folosiți** divizorul pe linia ESP32 → Arduino: ar coborî și mai mult un semnal deja de 3,3 V.

**Pinii ESP32 de evitat** (motivul pentru care s-au ales pinii de mai sus):

| Pini | Motiv |
|---|---|
| GPIO6–GPIO11 | **[Verificat]** legați la memoria flash SPI a modulului (fișa WROOM-32E; ghidul DevKitC: „D0, D1, D2, D3, CMD și CLK … evitați”) |
| GPIO0, GPIO2, GPIO12 (MTDI), GPIO15 (MTDO), GPIO5 | **[Verificat]** pini de *strapping* (fișa ESP32, cap. 3), citiți la reset. MTDI (GPIO12) alege tensiunea memoriei flash la pornire, iar dacă e tras în 1 pe un modul cu flash de 3,3 V, placa nu mai pornește corect. GPIO5 are pull-up intern la reset și e folosit doar ca SS, pe care RC522 nu îl trage în 0, deci e sigur |
| GPIO34–GPIO39 | **[Verificat]** **doar intrări**, fără pull-up/pull-down intern |
| GPIO1 / GPIO3 | UART0: programare și Serial Monitor. Mesajele de boot ale ESP32 ies tot aici, deci nu ajung la Arduino |
| GPIO16 / GPIO17 pe module **WROVER** | **[Verificat]** rezervați pentru PSRAM (ghidul DevKitC V4); vezi §5 |

---

## 5. Adaptări pentru alte plăci

| Placă | Ce schimbați |
|---|---|
| **ESP32-WROVER** (cu PSRAM) | GPIO16/17 sunt ocupați de PSRAM. Mutați UART-ul, de ex. pe RX = GPIO26 și TX = GPIO25: modificați `PIN_LEGATURA_RX/TX` în `config.h` (UART-ul ESP32 poate fi direcționat pe aproape orice GPIO) |
| **ESP32-S3 DevKitC** | alt set de pini SPI și UART. De ex. SCK 12, MISO 13, MOSI 11, SS 10, RST 9, UART RX 18 / TX 17 (verificați pe pinout-ul plăcii). Placă: *ESP32S3 Dev Module* |
| **ESP32-C3 DevKitM** | doar 2 UART-uri: `#define PORT_LEGATURA Serial1`; alegeți pini liberi pentru SPI și UART după pinout. Placă: *ESP32C3 Dev Module* |
| **DevKit cu 38 vs. 30 de pini** | aceleași numere GPIO, doar poziția fizică diferă |
| **Arduino Uno R4 Minima / WiFi** (5 V) | codul folosește automat `Serial1`, adică **D0 = RX, D1 = TX**. Mutați firele: GPIO17 → 1 kΩ → D0, D1 → divizor → GPIO16. **Neverificat:** varianta R4 nu a fost compilată, iar starea pull-up-ului pe RX-ul `Serial1` nu a fost verificată; rezistența serie de 1 kΩ limitează oricum curentul. Ecranul rămâne pe A4/A5; nici `Wire.setWireTimeout()` pe R4 nu a fost verificat |
| **Arduino Nano** (ATmega328P, 5 V) | aceiași pini (D2, D3, D6–D8, A4 = SDA, A5 = SCL), fără modificări în cod. Placă: *Arduino Nano*, eventual cu *ATmega328P (Old Bootloader)* |
| **Arduino Mega 2560** | `SoftwareSerial` nu poate primi pe D2. Mai simplu: folosiți `Serial1` (D19 = RX1, D18 = TX1), înlocuind blocul `SoftwareSerial` cu `#define legatura Serial1`. Ecranul se leagă la SDA = D20 și SCL = D21 |

---

## 6. Instrucțiuni de asamblare

**Lucrați cu toate plăcile deconectate de la USB** până la pasul 9.

1. **Pregătirea RC522.** Modulul vine de obicei cu pinii nelipiți. Lipiți bareta. Un pin doar „înfipt” produce contacte intermitente (`RC522_EROARE`, versiune 0x00 sau 0xFF). Notați ordinea pinilor scrisă pe placă.
2. **Așezarea pe breadboard.** ESP32 DevKit este lat: puneți-l peste canalul central sau pe două breadboard-uri alăturate, ca să rămână liber câte un rând de găuri pe fiecare parte. Arduino stă lângă breadboard.
3. **Șina de masă.** Alegeți o șină „−” a breadboard-ului ca **GND comun**. Legați la ea GND ESP32 și GND Arduino.
4. **RC522 → ESP32**, după tabelul 2.1: 3.3V → 3V3, GND → GND, SDA → GPIO5, SCK → GPIO18, MOSI → GPIO23, MISO → GPIO19, RST → GPIO22. IRQ rămâne liber. Folosiți fire scurte (< 15 cm), fiindcă SPI-ul merge la 4 MHz.
5. **LED-uri și buzzer pe Arduino:** D6 → 220 Ω → anodul LED-ului verde, catodul la GND; D7 → 220 Ω → anodul LED-ului roșu, catodul la GND; D8 → buzzer (+), buzzer (−) → GND.
6. **Divizorul:** Arduino D3 → R1 (1 kΩ) → un rând liber al breadboard-ului (nodul divizorului). Din nod, R2 (2 kΩ) → GND și un fir → ESP32 GPIO16.
7. **Linia ESP32 → Arduino:** ESP32 GPIO17 → rezistență de **1 kΩ** → Arduino D2.

   **Atenție la pinii Uno:** D2 și D3 sunt pinii marcați „2” și „~3” pe header-ul digital. Pinii marcați „RX←0” și „TX→1” (D0 și D1) rămân **liberi**. Prin ei se încarcă programul, iar un fir pus acolo blochează încărcarea (`not in sync: resp=0x00`).
8. **Ecranul OLED:** GND → șina de GND comun, VCC → 5V Arduino, SCL → A5, SDA → A4. Citiți numele de lângă pini, nu vă luați după poziție. Cu fire mamă–tată, ecranul nu trebuie înfipt în breadboard.
9. **Verificări cu multimetrul, înainte de alimentare:**
   - continuitate între GND ESP32, GND Arduino și GND ecran: ✔ trebuie să existe;
   - **fără scurtcircuit** între 3V3 și GND, între 5V și GND;
   - RC522 3.3V **nu** este legat la nicio linie de 5 V;
   - nicio legătură între un pin Arduino și un pin ESP32 în afara celor două trasee UART (prin 1 kΩ, respectiv prin divizor) și a GND.
10. **Alimentarea pe etape:**
    1. doar ESP32 prin USB: Serial Monitor arată `RC522_OK` (dacă apare `RC522_EROARE`, opriți și verificați cablajul);
    2. Arduino prin USB: LED-urile se aprind 1 s, apoi se sting. LED-ul „L” de pe Uno clipește până la primul `PING` de la ESP32, apoi se stinge și el;
    3. ecranul, alimentat odată cu Arduino: arată `PORNIRE`, apoi `BLOCAT` la primul `PING`. În Serial Monitor-ul Arduino apare `Ecran OLED gasit la adresa 0x3C`.
11. **Măsurători** (recomandate, cu multimetrul față de GND):
    - nodul divizorului, cu Arduino alimentat și linia în repaus (TX inactiv = HIGH): **~3,3 V**, nu 5 V;
    - D2, cu ambele plăci pornite: **~3,3 V**. Apoi țineți apăsat butonul EN al ESP32 (reset): tensiunea pe D2 **nu trebuie să urce spre 5 V**. Dacă urcă, pull-up-ul nu e dezactivat și rulați o versiune veche a programului Arduino.
12. **Macheta (opțional):** montați ecranul și LED-urile pe o „ușă” din carton sau placaj, cu cititorul alături.

Schemă de ansamblu (vedere logică):

```
                ┌────────────── ESP32 DevKit ──────────────┐
  RC522 3.3V ───┤3V3                                  GPIO17├──────────[1 kΩ]──────────► D2  ┐
  RC522 GND  ───┤GND ───────────┐                     GPIO16├◄──┬──[1 kΩ]──────────────── D3  │
  RC522 SDA  ───┤GPIO5          │                           │   │                             │ Arduino
  RC522 SCK  ───┤GPIO18         │                           │ [2 kΩ]                          │  Uno R3
  RC522 MOSI ───┤GPIO23         │                           │   │                             │
  RC522 MISO ───┤GPIO19         │                           │   │       D6 ─[220Ω]─►|─ GND    │ (LED verde)
  RC522 RST  ───┤GPIO22         │                           │   │       D7 ─[220Ω]─►|─ GND    │ (LED roșu)
                └───────────────┼───────────────────────────┘   │       D8 ── buzzer ── GND   │
                                │                               │       A4/A5 ── ecran OLED   │
  GND comun ════════════════════╧═══════════════════════════════╧══════ GND Arduino ══════════┘

  Ecran OLED: GND ── GND comun, VCC ── 5V Arduino, SCL ── A5, SDA ── A4
```

---

## 7. Verificarea compatibilității

Tabelul de mai jos arată ce am verificat **în documentația oficială sau în codul sursă al bibliotecilor**, ce este **presupunere** și ce rămâne de **verificat pe hardware**. Versiunile verificate sunt cele de pe 18.11.2026: nucleul **esp32 3.3.13**, **Arduino AVR Boards 1.8.8**, **MFRC522 1.4.12**; pe 26.11.2026 s-a adăugat **U8g2 2.36.19** (ecranul), în locul bibliotecii Servo. Pe 19.11.2026, ambele schițe au fost și compilate cu aceste versiuni, cu arduino-cli 1.5.1 inclus în Arduino IDE 2.3.10.

### 7.1 Fapte verificate

| Aspect | Constatare | Sursă |
|---|---|---|
| ESP32: nivel maxim pe pin | VIH max = VDD + 0,3 V; VIH min = 0,75·VDD; VIL max = 0,25·VDD; VOH min = 0,8·VDD; pull-up/pull-down intern ~45 kΩ | ESP32 Series Datasheet v5.3, tabelul 5-3 |
| ESP32: alimentare | 3,3 V, sursă de cel puțin 500 mA recomandată; emisie Wi‑Fi 802.11b: 240 mA | ESP32 Series Datasheet v5.3, §2.5 și tabelele de consum RF |
| ESP32: pini de strapping | GPIO0, GPIO2, MTDI (GPIO12), MTDO (GPIO15), GPIO5 | ESP32 Series Datasheet v5.3, cap. 3 |
| ESP32: GPIO16/17 | U2RXD / U2TXD în IO_MUX; disponibili doar pe WROOM / SOLO-1, rezervați pe WROVER | fișa ESP32 (tabelul pinilor); ghidul ESP32-DevKitC V4 |
| ESP32-DevKitC: alimentare | USB, 5V și 3V3: „one and only one” dintre ele | ghidul ESP32-DevKitC V4 |
| Flash modul | ≥ 100.000 de cicluri de scriere/ștergere, 20 de ani retenție; ștergerea unui sector de 4 KB: tipic 70 ms, maximum 500 ms | ESP32-WROOM-32E Datasheet v2.1, *Flash Specifications* |
| ATmega328P: niveluri | VIH min = 0,6·VCC; pull-up intern 20–50 kΩ; maximum absolut 40 mA pe pin; 20 mA = condiția de test | ATmega328P DS40002061B, §30.1–30.2 |
| Arduino Uno R3 | 20 mA per pin I/O (specificații tehnice); siguranța F1 de 500 mA pe USB | tech-specs Uno R3; schema A000066 |
| MFRC522 | alimentare 2,5–3,6 V, maximum absolut 4,0 V; VI ≤ VDD(PVDD) + 0,5 V; IDD(TVDD) tipic 60 / maximum 100 mA; SPI până la 10 Mbit/s; VersionReg 91h (v1.0) / 92h (v2.0) | NXP MFRC522, Rev. 3.9, 27.04.2016 |
| SoftwareSerial | constructorul activează pull-up-ul pe RX; `write()` blochează întreruperile pe durata fiecărui octet; pe Mega doar anumiți pini pot fi RX | `SoftwareSerial.cpp` (ArduinoCore-avr 1.8.8); documentația SoftwareSerial |
| U8g2 2.36.19 (partea U8x8) | `U8X8_SSD1306_128X64_NONAME_HW_I2C` folosește `Wire` la 400 kHz (`i2c_bus_clock_100kHz = 4`); datele pleacă în bucăți de cel mult 24 de octeți; U8x8 nu ține o copie a imaginii în RAM; `setI2CAddress()` primește adresa deplasată cu un bit (0x3C → 0x78) | `U8x8lib.h/.cpp`, `clib/u8x8_cad.c`, `clib/u8x8_d_ssd1306_128x64_noname.c` |
| `Wire` (ArduinoCore-avr 1.8.8) | timeout-ul este **dezactivat** implicit (`twi_timeout_us = 0`), deci o magistrală blocată ar opri programul; `setWireTimeout()` îl activează, iar `Wire.begin()` nu îl resetează; `twi_init()` activează pull-up-urile interne pe SDA/SCL | `Wire.h/.cpp`, `utility/twi.c` |
| ATmega328P: I²C | VIH min pe pinii TWI = 0,7·VCC (3,5 V la 5 V) | ATmega328P DS40002061B, caracteristicile interfeței 2-wire |
| `tone()` | interferează cu PWM pe pinii 3 și 11 (Timer2); un singur ton simultan | referința Arduino `tone()` |
| Nucleul ESP32 3.3.13 | `Serial2` există pe ESP32 clasic; pinii lui impliciți sunt GPIO4/25 (codul îi dă explicit pe 16/17); pull-up implicit pe RX; `WiFi.disconnect()` așteaptă ≤ 100 ms; LittleFS folosește partiția `spiffs`; aplicația are 1.310.720 octeți în schema implicită | `HardwareSerial.h`, `esp32-hal-uart.c`, `WiFiSTA.h`, `LittleFS.h`, `boards.txt`, `tools/partitions/*.csv` |
| Biblioteca MFRC522 1.4.12 | declară compatibilitate `esp32`; folosește obiectul `SPI` implicit la 4 MHz; `PCD_Init()` nu apelează `SPI.begin()`; `PICC_IsNewCardPresent()` trimite REQA (un card în HALT nu e recitit); un apel durează cel mult ~36 ms | `library.properties`, `MFRC522.h/.cpp` |
| ESP-IDF | pe ESP32, resetul de la pinul EN apare ca `ESP_RST_POWERON` („ESP_RST_EXT … not applicable for ESP32”) | `esp_system.h` (ESP-IDF v5.5) |
| Compilarea reală (26.11.2026) | Uno, cu ecranul: 16.046 / 32.256 octeți flash (49%), 1.095 / 2.048 octeți RAM (53%). ESP32 (*ESP32 Dev Module*, schema implicită de partiții, mod AP), cu administrarea cardurilor din pagină: 1.105.068 din 1.310.720 octeți (84%), RAM globală 61.808 octeți. Pe 19.11, înainte de aceste adăugiri: ESP32 AP 1.093.704 și STA 1.095.900 octeți. 0 avertismente în fișierele proiectului (`-Wall -Wextra`) | arduino-cli 1.5.1 (din Arduino IDE 2.3.10); `arduino:avr` 1.8.8 cu avr-gcc 7.3.0; `esp32:esp32` 3.3.13 |

### 7.2 Presupuneri (de confirmat pe hardware)

| Presupunere | De ce nu e verificată | Cum o verificați |
|---|---|---|
| Linia de 3,3 V spre D2 e citită corect ca „1” | marja garantată de fișe e negativă (2,64 V < 3,0 V); în practică ieșirea ESP32 fără sarcină e ~3,3 V | testele T4, T8 și contorul „invalide” de pe pagină; altfel, convertor BSS138 |
| Ecranul vostru are controler SSD1306 și acceptă VCC = 5 V | nu avem fișa modulului; modulele de 0,96″ au aproape mereu SSD1306, cele de 1,3″ au des SH1106 | textul apare corect; dacă e decalat cu 2 coloane sau are o dungă pe margine, puneți `ECRAN_SH1106 1` în `arduino_uno.ino` |
| Regulatorul DevKit suportă ESP32 + RC522 | curentul regulatorului nu apare în ghidul DevKitC (e pe schema plăcii) | lipsa resetărilor de tip `brownout` în jurnal |
| Buzzerul vostru consumă ≤ 20 mA | depinde de model | fișa buzzerului sau ampermetru; altfel, tranzistor |
| Modulul RC522 e un MFRC522 compatibil | clonele raportează alte valori `VersionReg` (biblioteca recunoaște 0x88, 0x12) | `RC522_OK` cu versiunea afișată la pornire |
