# Sistem de control al accesului cu autentificare RFID și monitorizare prin Wi‑Fi, bazat pe Arduino și ESP32

Proiect pentru disciplina **Proiectarea cu Microprocesoare**.

Un card RFID este apropiat de cititorul RC522. **ESP32** citește UID-ul cardului, îl caută în lista locală de carduri autorizate și trimite prin **UART** o comandă către **Arduino Uno R3**. Arduino arată rezultatul pe un **ecran OLED** de 0,96″, prin **două LED-uri** și printr-un **buzzer**. Fiecare eveniment este trecut într-un **jurnal** păstrat în memoria flash a ESP32 și poate fi urmărit dintr-un **browser**, prin Wi‑Fi.

> **Important: proiect didactic, nu sistem de securitate.** UID-ul unui card RFID simplu (de ex. MIFARE Classic) se citește de la câțiva centimetri și poate fi copiat pe un card „cu UID modificabil”. Cine are cardul copiat „intră”. Ușa și încuietoarea sunt doar *simulate*, pe ecran și prin LED-uri: proiectul nu comandă o yală reală și nu folosește tensiunea rețelei de 230 V. Limitările sunt detaliate în [docs/arhitectura.md](docs/arhitectura.md#14-limite-și-ipoteze).

---

## Cuprins

1. [Structura proiectului](#structura-proiectului)
2. [Unde găsiți fiecare livrabil](#unde-găsiți-fiecare-livrabil)
3. [Pornire rapidă](#pornire-rapidă)
4. [Biblioteci și instalare](#biblioteci-și-instalare)
5. [Configurare](#configurare)
6. [Încărcarea programelor pe plăci](#încărcarea-programelor-pe-plăci)
7. [Prima pornire și înrolarea cardurilor](#prima-pornire-și-înrolarea-cardurilor)
8. [Utilizare: interfața web și consolele seriale](#utilizare-interfața-web-și-consolele-seriale)
9. [Ce s-a verificat și ce nu](#ce-s-a-verificat-și-ce-nu)
10. [Surse](#surse)

---

## Structura proiectului

```
RFID-Access-Control/
├── README.md                     acest fișier: prezentare, instalare, încărcare, utilizare
├── firmware/
│   ├── arduino_uno/              schița Arduino IDE pentru Arduino Uno R3
│   │   ├── arduino_uno.ino       mașina de stări a ușii: ecran OLED, LED-uri, buzzer, UART
│   │   └── protocol.h            formatul cadrelor UART (copie identică cu cea din esp32/)
│   ├── esp32/                    schița Arduino IDE pentru ESP32 DevKit
│   │   ├── esp32.ino             setup/loop, citire RFID, decizia de acces, Wi‑Fi, consolă
│   │   ├── config.h              TOT ce se configurează: Wi‑Fi, parolă web, pini, carduri, timpi
│   │   ├── protocol.h            formatul cadrelor UART (comun cu Arduino)
│   │   ├── legatura.h / .cpp     UART cu confirmare (ACK), retransmisii, heartbeat (PING)
│   │   ├── jurnal.h / .cpp       jurnal în RAM + fișier CSV în flash (LittleFS), contor porniri
│   │   ├── server_web.h / .cpp   server HTTP: pagină, API JSON, descărcare jurnal
│   │   ├── pagina_web.h          pagina HTML de monitorizare (fără resurse de pe Internet)
│   │   └── stare_sistem.h        contorii afișați pe pagină
│   └── test_protocol_pc/         verificări pe PC (nu se încarcă pe plăci)
│       ├── test_protocol.cpp     teste automate ale protocolului (54 de teste)
│       ├── test_simulare.cpp     simularea celor două plăci legate prin UART (80 de verificări)
│       ├── simulare_arduino.cpp  include schița Arduino reală în simulare
│       └── mock/                 imitații minimale Arduino.h, SoftwareSerial.h, Wire.h, U8x8lib.h
└── docs/
    ├── arhitectura.md            specificație, arhitectură, diagrame, componente, protocol UART
    ├── conexiuni.md              schema de conectare (tabele), niveluri 3,3 V/5 V, asamblare
    └── plan-testare.md           plan de testare + ghid de depanare
```

## Unde găsiți fiecare livrabil

| Nr. | Livrabil | Unde |
|---|---|---|
| 1 | Specificația proiectului | [docs/arhitectura.md §1](docs/arhitectura.md#1-specificația-proiectului) |
| 2 | Arhitectura, diagrama bloc, mașinile de stări | [docs/arhitectura.md §2](docs/arhitectura.md#2-arhitectura) |
| 3 | Lista de componente | [docs/arhitectura.md §3](docs/arhitectura.md#3-lista-de-componente) |
| 4 | Schema de conectare (tabele, 3,3 V / 5 V, divizor, masă, ecranul I²C) | [docs/conexiuni.md](docs/conexiuni.md) |
| 5 | Protocolul UART | [docs/arhitectura.md §4](docs/arhitectura.md#4-protocolul-uart) |
| 6 | Codul complet + biblioteci | [firmware/](firmware/) și [Biblioteci](#biblioteci-și-instalare) |
| 7 | Asamblare, configurare Wi‑Fi, încărcare, pornire | [docs/conexiuni.md §6](docs/conexiuni.md#6-instrucțiuni-de-asamblare) + secțiunile 5–7 de mai jos |
| 8 | Plan de testare | [docs/plan-testare.md](docs/plan-testare.md) |
| 9 | Ghid de depanare | [docs/plan-testare.md §3](docs/plan-testare.md#3-ghid-de-depanare) |
| – | Verificarea compatibilității, presupuneri, corecturi | [docs/conexiuni.md §7](docs/conexiuni.md#7-verificarea-compatibilității) și [Ce s-a verificat și ce nu](#ce-s-a-verificat-și-ce-nu) |

## Pornire rapidă

1. Montați circuitul după [docs/conexiuni.md](docs/conexiuni.md). Nu uitați **masa comună**, **divizorul de 1 kΩ / 2 kΩ de pe linia Arduino → ESP32** și **rezistența de 1 kΩ de pe linia ESP32 → Arduino**.
2. Instalați Arduino IDE 2, pachetul de plăci ESP32 și biblioteca **MFRC522** (vezi mai jos).
3. Încărcați `firmware/arduino_uno` pe Uno (placa „Arduino Uno”).
4. Încărcați `firmware/esp32` pe ESP32 (placa „ESP32 Dev Module”).
5. Deschideți Serial Monitor pe ESP32 (115200 baud) și apropiați un card. Copiați UID-ul afișat în `config.h`, apoi reîncărcați programul pe ESP32.
6. De pe telefon sau laptop, conectați-vă la rețeaua Wi‑Fi **Acces-RFID-Demo** (parola `rfid-demo-2026`) și deschideți **http://192.168.4.1**. Utilizatorul este `admin`, parola `rfid-admin-2026`.

## Biblioteci și instalare

| Componentă software | Pe ce placă | De unde | Instalare |
|---|---|---|---|
| **Arduino IDE 2.x** | – | arduino.cc/en/software | descărcare; pe Linux există AppImage sau Flatpak |
| **Arduino AVR Boards** (`arduino:avr`), verificat cu **1.8.8** | Uno | Boards Manager | de obicei vine instalat; altfel *Tools → Board → Boards Manager →* „Arduino AVR Boards” |
| **U8g2** de *oliver*, verificat cu **2.36.19** | Uno | Library Manager | *Tools → Manage Libraries →* căutați „U8g2” → Install. Folosim doar partea U8x8, pentru text |
| **SoftwareSerial**, **Wire** | Uno | incluse în nucleul AVR | nu trebuie instalate |
| **esp32 by Espressif Systems** (`esp32:esp32`), verificat cu **3.3.13** (ultima stabilă la 18.11.2026) | ESP32 | Boards Manager | *File → Preferences → Additional boards manager URLs*: `https://espressif.github.io/arduino-esp32/package_esp32_index.json`, apoi *Boards Manager →* „esp32” → Install. **Nu** folosiți pre-lansarea 4.0.0-RC1, care nu a fost verificată |
| **MFRC522** de *GithubCommunity*, verificat cu **1.4.12** | ESP32 | Library Manager | *Tools → Manage Libraries →* căutați „MFRC522” → instalați varianta **MFRC522 by GithubCommunity** (NU „MFRC522v2”). `library.properties` declară compatibilitate `esp32` |
| WiFi, WebServer, LittleFS, Preferences, ESPmDNS, SPI | ESP32 | incluse în pachetul esp32 | nu trebuie instalate |

**Varianta din linie de comandă** (`arduino-cli`, opțional), rulată din folderul proiectului. Arduino IDE 2 conține deja `arduino-cli`. Dacă IDE-ul e instalat din Flatpak (ca pe Fedora), prima linie îl face disponibil în terminal. Altfel, instalați [Arduino CLI](https://arduino.github.io/arduino-cli/latest/) și săriți peste ea. Pachetele ocupă **≈ 5,4 GB** pe disc (măsurat). Aproape tot spațiul e luat de pachetul esp32, care aduce compilatoare pentru toate variantele de cip ESP32.

```bash
alias arduino-cli='flatpak run --command=/app/arduino-ide/resources/app/lib/backend/resources/arduino-cli cc.arduino.IDE2'
URL=https://espressif.github.io/arduino-esp32/package_esp32_index.json
arduino-cli core update-index --additional-urls $URL
arduino-cli core install arduino:avr@1.8.8
arduino-cli core install esp32:esp32@3.3.13 --additional-urls $URL
arduino-cli lib install MFRC522@1.4.12 U8g2@2.36.19

arduino-cli compile --fqbn arduino:avr:uno firmware/arduino_uno
# așteptat: Sketch uses 16046 bytes (49%) ... Maximum is 32256 bytes.
arduino-cli compile --fqbn esp32:esp32:esp32 firmware/esp32
# așteptat: Sketch uses 1105068 bytes (84%) ... Maximum is 1310720 bytes.
```

Comanda `compile` nu scrie nimic în folderul proiectului. Fișierele intermediare ajung în cache-ul aplicației.

**Verificările pe PC** (nu au nevoie de plăci):

```bash
cd firmware/test_protocol_pc
# 1. testele protocolului
g++ -std=c++11 -Wall -Wextra -o test_protocol test_protocol.cpp && ./test_protocol
# rezultat așteptat: "54 teste, 0 esecuri"

# 2. simularea ESP32 <-> Arduino (cod real: arduino_uno.ino + esp32/legatura.cpp)
g++ -std=gnu++11 -Wall -Wextra -DARDUINO_ARCH_AVR -Imock -I../esp32 \
    test_simulare.cpp simulare_arduino.cpp ../esp32/legatura.cpp -o test_simulare && ./test_simulare
# rezultat așteptat: "60 verificari, 0 esecuri" (cu -v vedeți și mesajele plăcilor)
```

## Configurare

Toate setările ESP32 sunt în [firmware/esp32/config.h](firmware/esp32/config.h). Pe Arduino, constantele sunt la începutul fișierului [arduino_uno.ino](firmware/arduino_uno/arduino_uno.ino).

### Wi‑Fi: două moduri

| Mod | Când îl folosiți | Ce setați în `config.h` | Cum ajungeți la pagină |
|---|---|---|---|
| **AP** (implicit) | la laborator și la prezentare: nu depinde de nicio rețea | `#define MOD_WIFI MOD_WIFI_AP`; opțional `AP_SSID`, `AP_PAROLA` (minimum 8 caractere) | conectați telefonul sau laptopul la `Acces-RFID-Demo` → http://192.168.4.1 |
| **STA** | acasă, cu router sau cu hotspotul telefonului; ora se ia automat prin NTP | `#define MOD_WIFI MOD_WIFI_STA`, `STA_SSID`, `STA_PAROLA` | adresa IP apare în Serial Monitor (`WIFI_CONECTAT ... IP ...`); sau http://acces-rfid.local |

- ESP32 lucrează doar în banda **2,4 GHz**. Dacă folosiți hotspotul telefonului, setați-l pe 2,4 GHz („compatibilitate maximă” pe iPhone).
- Rețelele **WPA2-Enterprise** (de ex. *eduroam*) nu sunt suportate de cod. La facultate folosiți modul AP.
- **Schimbați `WEB_PAROLA`** înainte de prezentare.

### Lista inițială de carduri

```cpp
static const CardAutorizat CARDURI_AUTORIZATE[] = {
  {"A1:B2:C3:D4", "Card exemplu 1"},
  {"04:11:22:33:44:55:66", "Breloc exemplu 2 (UID de 7 octeti)"},
};
```

Lista din `config.h` se copiază **o singură dată**, la prima pornire, în fișierul `/carduri.csv` din memoria flash a ESP32. De atunci cardurile se administrează din pagina web (secțiunea **Carduri și acces**) sau din consola ESP32, fără reîncărcarea programului, iar lista rămâne salvată și după repornire. Dacă modificați `CARDURI_AUTORIZATE` după prima pornire, scrieți `reseteaza-carduri` în Serial Monitor ca să aplicați lista nouă. La comparare nu contează literele mari sau mici.

### Alte setări utile

| Setare | Unde | Implicit | Efect |
|---|---|---|---|
| `DURATA_DESCHIDERE_MS` | config.h | 3000 | cât timp stă „ușa” deschisă (500–10000 ms) |
| `PAUZA_ACELASI_CARD_MS` | config.h | 3000 | același card este ignorat atât timp |
| `JURNAL_DIMENSIUNE_MAX` | config.h | 32 KB | dimensiunea fișierului de jurnal înainte de rotație |
| `BUZZER_ACTIV` | arduino_uno.ino | `false` (buzzerul din montaj e pasiv) | `true` doar pentru un buzzer **activ**, care sună singur la 5 V. Cu `false`, sunetul se generează cu `tone()` la `FRECVENTA_BUZZER_PASIV_HZ` (2000 Hz; cel mai tare la rezonanța buzzerului, de obicei 2000–4000 Hz) |
| `ECRAN_SH1106` | arduino_uno.ino | `0` | `1` doar dacă ecranul are controler SH1106: textul apare decalat cu 2 coloane sau cu o dungă pe margine. Modulele de 0,96″ au de obicei SSD1306 |
| `PERMITE_COMENZI_TEST_USB` | arduino_uno.ino | `true` | comenzile `d` / `r` din Serial Monitor pentru testarea Arduino fără ESP32 |

## Încărcarea programelor pe plăci

### Arduino Uno R3

1. Deschideți `firmware/arduino_uno/arduino_uno.ino` în Arduino IDE. Fila `protocol.h` apare automat.
2. *Tools → Board → Arduino AVR Boards → Arduino Uno*; *Tools → Port*: portul plăcii.
3. **Upload**. Nu trebuie să deconectați ESP32: legătura folosește pinii D2/D3, nu D0/D1.
4. Serial Monitor la **115200 baud**. La pornire, ambele LED-uri se aprind 1 s (fără bip) și apare `=== Acces RFID - Arduino Uno pornit ===`.

### ESP32 DevKit

1. Deschideți `firmware/esp32/esp32.ino`. Toate filele (`config.h`, `legatura.cpp` etc.) apar automat.
2. *Tools → Board → esp32 → **ESP32 Dev Module***. *Partition Scheme* rămâne cea implicită („Default 4MB with spiffs”): LittleFS folosește partiția numită `spiffs`.
3. *Tools → Port*: portul ESP32. **Upload**.
4. Dacă apare `Failed to connect to ESP32: Wrong boot mode detected`, țineți apăsat butonul **BOOT** cât timp apare `Connecting....`, apoi eliberați-l.
5. Serial Monitor la **115200 baud**, cu terminatorul de linie setat pe **Newline**. Apăsați **EN** (reset) ca să vedeți mesajele de pornire.

### Linux (inclusiv Fedora): permisiuni pentru portul serial

```bash
sudo usermod -aG dialout $USER     # o singură dată; apoi delogare/relogare (sau repornire)
groups                             # trebuie să apară „dialout”
ls /dev/ttyACM* /dev/ttyUSB*       # Uno original: ttyACM0; clone CH340 și ESP32: ttyUSB0/1
```

Arduino IDE din Flatpak are deja acces la porturile seriale: `flatpak info --show-permissions cc.arduino.IDE2` arată `devices=all`. Îi lipsește doar grupul `dialout` de mai sus.

## Prima pornire și înrolarea cardurilor

1. Alimentați ESP32 și Arduino, în orice ordine.
2. În Serial Monitor ESP32 trebuie să apară, în ordine:
   - `[CARDURI] 2 carduri (2 cu acces), din config.h` (la prima pornire; apoi `din /carduri.csv`)
   - `[JURNAL] ...;PORNIRE;-;motiv: alimentare/EN, carduri cu acces: 2 din 2`
   - `RC522_OK;...registru versiune = 0x92` (sau 0x91 / altă valoare nenulă la clone; **0x00 sau 0xFF înseamnă cititor neconectat**)
   - `WIFI_AP_PORNIT ... IP 192.168.4.1`
   - după cel mult ~2 s: `LEGATURA_OK;-;Arduino raspunde pe UART`
3. Pe Arduino, LED-ul „L” de pe placă clipește până la primul mesaj de la ESP32, apoi se stinge. În repaus (starea „blocat”) ambele LED-uri externe sunt stinse: verdele se aprinde doar la acces acordat, roșul doar la acces refuzat, iar buzzerul sună doar când apropiați un card. Ecranul arată `PORNIRE`, apoi `BLOCAT` / „Apropiati cardul”. În Serial Monitor-ul Arduino apare `Ecran OLED gasit la adresa 0x3C`.
4. **Înrolare:** apropiați un card. Apare `[RFID] Card 9C:3F:12:A7 -> NECUNOSCUT` și `ACCES_REFUZAT;9C:3F:12:A7;card neautorizat`. Pe pagina web, în secțiunea **Carduri și acces**, apare „Ultimul card refuzat: 9C:3F:12:A7”. Apăsați **Dă acces** și scrieți un nume. Fără Wi‑Fi, aceeași operație se face din consolă: `adauga 9C:3F:12:A7 Nume`.
5. Apropiați din nou cardul. Ecranul arată `PERMIS` și numără 3, 2, 1, LED-ul verde se aprinde și se aude un bip. După 3 s ecranul revine la `BLOCAT`, iar jurnalul arată `ACCES_ACORDAT` și apoi `USA_BLOCATA`.

## Utilizare: interfața web și consolele seriale

**Pagina web** (http://192.168.4.1 în modul AP) afișează ultimul card, starea legăturii cu Arduino, starea cititorului RC522, Wi‑Fi-ul, contorii și ora. Dedesubt sunt ultimele 40 de evenimente, cu cele mai noi primele. Pagina se actualizează singură la 2 s. Din ea puteți descărca jurnalul complet (CSV) sau îl puteți șterge. În secțiunea **Carduri și acces** vedeți toate cardurile și dreptul lor de acces: **Dă acces** / **Ia accesul** (cardul rămâne în listă, dar e refuzat, cu motivul `card fara acces` în jurnal) și **Șterge**. Fiecare schimbare apare în jurnal (`CARD_ADAUGAT`, `CARD_ACCES_DAT`, `CARD_ACCES_LUAT`, `CARD_STERS`) și se salvează imediat în flash. Dacă ESP32 nu știe ora (în modul AP nu are Internet), pagina îi trimite ora browserului.

**Consola ESP32** (Serial Monitor, 115200 baud, terminator *Newline*):

| Comandă | Efect |
|---|---|
| `ajutor` | lista comenzilor |
| `stare` | starea RC522, a legăturii UART și a Wi‑Fi-ului, contori, spațiul ocupat în flash |
| `carduri` | lista cardurilor și dreptul lor de acces (DA / NU) |
| `acces <UID> da` / `acces <UID> nu` | dă / ia accesul unui card din listă |
| `adauga <UID> <nume>` | adaugă un card, cu acces |
| `sterge-card <UID>` | scoate cardul din listă |
| `reseteaza-carduri` | lista revine la `CARDURI_AUTORIZATE` din `config.h` |
| `jurnal` | ultimele evenimente (CSV) |
| `sterge-jurnal` | șterge jurnalul |
| `wifi off` / `wifi on` | oprește / pornește Wi‑Fi (pentru testul „Wi‑Fi indisponibil”) |
| `raw <text>` | trimite text brut către Arduino (pentru testul comenzilor invalide) |

**Consola Arduino** (115200 baud): `d` deschide 3 s, `r` semnalizează refuzul, `s` arată starea, `?` afișează ajutorul. Comenzile vă permit să testați ecranul, LED-urile și buzzerul fără ESP32.

**Formatul jurnalului** (`/jurnal.csv`, separator `;`):

```
pornire;secunde;data_ora;eveniment;uid;detalii
4;37;2026-11-18 10:15:02;ACCES_ACORDAT;9C:3F:12:A7;Card student
4;45;2026-11-18 10:15:10;ACCES_REFUZAT;04:5A:21:B2:6C:80:00;card neautorizat
```

## Ce s-a verificat și ce nu

### Verificări făcute (18–19.11.2026)

| Verificare | Rezultat | Ce dovedește | Ce **nu** dovedește |
|---|---|---|---|
| Testele protocolului (`test_protocol.cpp`, g++) | 54 / 54 trec | construcția cadrelor, sumele de control din documentație, codurile E1–E4, resincronizarea, identitatea celor două copii `protocol.h` | – |
| Simularea celor două plăci (`test_simulare.cpp`) | 80 / 80 de verificări trec (26.11.2026, cu ecranul). Mutațiile pentru corecturile 1–7 de mai jos au fost rulate pe 18–19.11, pe varianta cu servo, și nu au fost repetate | logica reală a schiței Arduino și a modulului UART al ESP32: confirmări, retransmisii, duplicate, fir tăiat în ambele sensuri, temporizări, LED-urile, buzzerul, textul de pe ecran, durata redesenării (cel mai lung `loop()`: ~62 ms), bufferul de 64 de octeți, o magistrală I²C blocată și un ecran fără VCC | comportamentul electric, RC522, Wi‑Fi, jurnalul, pagina web; temporizarea exactă a plăcilor |
| Compilarea **reală** a schiței Uno, cu uneltele Arduino IDE: arduino-cli 1.5.1 din Arduino IDE 2.3.10, `arduino:avr` 1.8.8 (avr-gcc 7.3.0), U8g2 2.36.19 | 0 erori. La nivelul de avertismente *All* (`-Wall -Wextra`), fișierele proiectului nu au niciun avertisment; cele 4 afișate vin din `new.cpp`, din nucleul AVR. 16.046 / 32.256 octeți flash (49%), 1.095 / 2.048 octeți RAM statică (53%), versiunea din 26.11.2026, cu ecranul. Versiunea din 25.11, cu servo: 9.684 octeți (30%), 587 octeți RAM (28%). Versiunea din 18.11, compilată și cu avr-gcc 15.3 din Fedora: 8.996 / 560 octeți, tot fără avertismente | codul se compilează și se leagă exact ca în Arduino IDE | funcționarea pe placă |
| Compilarea **reală** a schiței ESP32 în modurile AP și STA: `esp32:esp32` 3.3.13, placa *ESP32 Dev Module*, schema implicită de partiții, MFRC522 1.4.12 | 0 erori, 0 avertismente (`-Wall -Wextra`), după corectura 9. AP, pe 26.11.2026, cu administrarea cardurilor: 1.105.068 / 1.310.720 octeți (84%), RAM globală 61.808 / 327.680 octeți (18%). STA, pe 19.11, înainte de administrarea cardurilor: 1.095.900 octeți (83%), 60.168 octeți | codul se compilează și se leagă cu nucleul și bibliotecile reale. Programul încape în schema implicită, fără *Huge APP* | funcționarea pe placă: Wi‑Fi, RC522, LittleFS, temporizări |
| Documentație oficială și cod sursă | vezi [docs/conexiuni.md §7](docs/conexiuni.md#7-verificarea-compatibilității) | tensiuni, curenți, pini, comportamentul bibliotecilor | – |

**Pe hardware (25.11.2026):** programele au fost încărcate pe plăci. Prin mesajele lor seriale s-au verificat legătura UART în ambele sensuri, citirea cardurilor, accesul refuzat, accesul acordat și reblocarea după 3 s. Pe 26.11.2026 s-au mai verificat, tot prin mesajele seriale: administrarea cardurilor din consolă (acces dat și luat, card adăugat și șters, lista păstrată după repornire) și pornirea Uno fără ecran (`Ecran OLED negasit`, restul merge normal). Ce se vede și se aude (LED-uri, buzzer, textul de pe ecran) și restul testelor din plan se confirmă la montaj. Valorile marcate **[Presupunere]** în documentație (controlerul și alimentarea ecranului, curentul buzzerului, regulatorul DevKit, marja de 3,3 V pe D2) se confirmă cu [planul de testare](docs/plan-testare.md).

### Corecturi făcute în urma verificării

Corecturile 2–5 privesc varianta cu servomotor. Pe 26.11.2026 servo-ul a fost înlocuit cu ecranul OLED, iar codul lor a fost scos. Principiile rămân în cod: timpul se recitește înainte de actualizarea ieșirilor, iar confirmarea pleacă înaintea operației lente.

| # | Problema găsită | Unde | Corectura | Cum a fost verificată |
|---|---|---|---|---|
| 1 | `SoftwareSerial` activează pull-up-ul intern (20–50 kΩ spre **5 V**) pe RX (D2). D2 e legat la GPIO17 al ESP32, care nu tolerează 5 V: când ESP32 era în reset sau oprit, pinul lui era tras spre 5 V | `arduino_uno.ino`, `setup()` | `pinMode(PIN_LEGATURA_RX, INPUT)` după `legatura.begin()`; rezistența de 1 kΩ în serie trece din „opțional” în „recomandat” | `SoftwareSerial.cpp` (`setRX`); fișa ATmega328P (RPU); fișa ESP32 (VIH max); simulare (S0) |
| 2 | Diferență fără semn calculată cu un `acum` citit *înainte* ca `miscaServo()` să seteze `tStartMiscare`. Dacă `millis()` avansa între ele, servo-ul era detașat imediat și **nu mai revenea în poziția blocat**. Era rar, dar ar fi devenit sistematic odată cu corectura 4 | `arduino_uno.ino`, `loop()` / `actualizeazaServo()` | timpul se recitește înainte de actualizarea ieșirilor; servo-ul folosește `millis()` proaspăt; același principiu aplicat în `legatura.cpp` | simulare: mutația „servo-cu-timp-vechi” e prinsă |
| 3 | După `detach()`, biblioteca Servo (AVR) nu mai atinge pinul. Dacă detașarea cădea în mijlocul unui impuls (~5–10% din cazuri), D9 rămânea HIGH | `actualizeazaServo()` | `digitalWrite(PIN_SERVO, LOW)` după `detach()` | `avr/Servo.cpp` (`handle_interrupts`); simulare |
| 4 | `DONE` era transmis cu servo-ul atașat. `SoftwareSerial` blochează întreruperile ~1 ms pe octet și deforma impulsurile; la fel `READY` la pornire | `loop()` (starea DESCHIS), `setup()` | `DONE` se trimite înainte de pornirea impulsurilor, `READY` după detașare | `SoftwareSerial.cpp` (`write`: `cli()`); simulare |
| 5 | `servo.write(0)` dă 544 µs, la capătul cursei, cu risc de opritor mecanic. Pe Uno R4, scrierea dinainte de `attach()` e ignorată | `miscaServo()` | pozițiile sunt date în µs (1000 / 2000) și scrise și după `attach()` | `avr/Servo.cpp`, `renesas/Servo.cpp`. Pentru SG90 nu există fișă oficială, deci e o presupunere |
| 6 | Un `PING` putea sosi exact cât servo-ul se mișca după `GRANT` | `legatura.cpp` | heartbeat măsurat de la ultima transmisie: `PING` vine după 2 s de liniște | simulare (S1; mutația e prinsă) |
| 7 | Memoria de duplicate a Arduino era permanentă. După ce contorul SEQ trecea de 65535 la 1, o comandă nouă cu același SEQ ar fi fost ignorată | `proceseazaLinie()` | memoria se golește la fiecare `PING`. E sigur: ESP32 nu trimite `PING` cât are o comandă neconfirmată | simulare (S7; mutația e prinsă) |
| 8 | Documentație imprecisă: consumul RC522 („zeci de mA”; fișa dă tipic ~75 mA, antena până la 100 mA); valoarea 0xB2 pentru clone (neconfirmată); divizoarele alternative 10 kΩ/20 kΩ (prea slabe față de pull-up-ul RX activat implicit de nucleul ESP32) și 4,7 kΩ/10 kΩ (3,57 V la 5,25 V); buzzerul pasiv electromagnetic prin 100 Ω (peste 20 mA); pinii impliciți ai `Serial2` (în 3.3.13 sunt GPIO4/25; codul îi dă explicit pe 16/17); durabilitatea flash-ului dată doar ca „tipică” | `docs/`, comentarii din cod | valori din fișele oficiale, marcaje **[Verificat]** / **[Presupunere]**, tabelul de compatibilitate | [docs/conexiuni.md §7](docs/conexiuni.md#7-verificarea-compatibilității) |
| 9 | Compilatorul ESP32 a semnalat `-Wformat-truncation` în `jurnalAdauga()`: o linie de jurnal putea depăși tamponul de 160 de octeți (compilatorul a calculat până la 199). `snprintf` nu scrie în afara tamponului, dar tăia sfârșitul câmpului „detalii”, de exemplu la un nume de card foarte lung | `jurnal.cpp`, `config.h` | `JURNAL_LUNGIME_LINIE` crește de la 160 la 208; cel mai rău caz e de 202 octeți. Dimensiunile câmpurilor au devenit constante, iar un `static_assert` oprește compilarea dacă un câmp crește fără să crească și linia. Costul: +1.920 octeți RAM | compilare reală: avertismentul dispare. Cu valoarea 201, compilarea se oprește cu mesajul din `static_assert` |
| 10 | Biblioteca `Wire` a nucleului AVR nu are timeout implicit (`twi_timeout_us = 0`). Un fir SDA/SCL atins de masă ar fi blocat Arduino pentru totdeauna, deci și confirmările spre ESP32 | `arduino_uno.ino`, `pornesteEcran()` / `ecranInRegula()` | `Wire.setWireTimeout(25000, true)`; la prima expirare Uno renunță la ecran, iar restul merge mai departe | `utility/twi.c`; simulare (S9: ACK sub 300 ms, `DONE` la timp, niciun transfer spre ecran după eroare) |

## Surse

**Fișe tehnice oficiale**

- Espressif, *ESP32 Series Datasheet*, v5.3: tabelul 5-3 *DC Characteristics*, cap. 3 *Boot Configurations* (pinii de strapping), consumul RF, recomandările de alimentare. https://www.espressif.com/sites/default/files/documentation/esp32_datasheet_en.pdf
- Espressif, *ESP32-WROOM-32E & ESP32-WROOM-32UE Datasheet*, v2.1: pinii memoriei flash, tabelul *Flash Specifications* (cicluri, retenție, timp de ștergere). https://www.espressif.com/sites/default/files/documentation/esp32-wroom-32e_esp32-wroom-32ue_datasheet_en.pdf
- Espressif, *ESP32-DevKitC V4 User Guide*: sursele de alimentare reciproc exclusive, GPIO16/17 pe WROVER, pinii flash. https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32/esp32-devkitc/user_guide.html
- NXP Semiconductors, *MFRC522 – Standard performance MIFARE and NTAG frontend*, Product data sheet, Rev. 3.9, 27.04.2016: *Limiting values*, *Characteristics*, interfața SPI, tabelele 131–132 (VersionReg). https://www.nxp.com/docs/en/data-sheet/MFRC522.pdf (se deschide din browser; site-ul poate refuza descărcările automate)
- Microchip, *ATmega48A/PA/88A/PA/168A/PA/328/P Data Sheet*, DS40002061B: §30.1 *Absolute Maximum Ratings*, §30.2 *DC Characteristics*. https://ww1.microchip.com/downloads/aemDocuments/documents/MCU08/ProductDocuments/DataSheets/ATmega48A-PA-88A-PA-168A-PA-328-P-DS-DS40002061B.pdf
- Arduino, *UNO R3*: pagina plăcii https://docs.arduino.cc/hardware/uno-rev3/, specificațiile tehnice (20 mA pe pin) https://github.com/arduino/docs-content/blob/main/content/hardware/uno/boards/uno-rev3/tech-specs.yml și schema (siguranța F1 de 500 mA) https://docs.arduino.cc/resources/schematics/A000066-schematics.pdf

**Cod sursă și documentație software (versiunile verificate)**

- espressif/arduino-esp32 **3.3.13**: `cores/esp32/HardwareSerial.h`, `cores/esp32/esp32-hal-uart.c`, `libraries/WiFi/src/WiFiSTA.h`, `libraries/WebServer/src/WebServer.h`, `libraries/LittleFS/src/LittleFS.h`, `boards.txt`, `tools/partitions/`. https://github.com/espressif/arduino-esp32/tree/3.3.13
- Espressif, *Arduino-ESP32 documentation* (instalare). https://docs.espressif.com/projects/arduino-esp32/en/latest/
- ESP-IDF v5.5, `esp_system.h` (motivele de reset). https://github.com/espressif/esp-idf/blob/release/v5.5/components/esp_system/include/esp_system.h
- ArduinoCore-avr **1.8.8**, `SoftwareSerial.cpp`. https://github.com/arduino/ArduinoCore-avr/blob/1.8.8/libraries/SoftwareSerial/src/SoftwareSerial.cpp
- ArduinoCore-avr **1.8.8**, `Wire.cpp` și `utility/twi.c` (timeout-ul I²C, dezactivat implicit). https://github.com/arduino/ArduinoCore-avr/tree/1.8.8/libraries/Wire/src
- Arduino, documentația SoftwareSerial (limitări). https://docs.arduino.cc/learn/built-in-libraries/software-serial/ (sursa: https://github.com/arduino/docs-content/blob/main/content/learn/07.built-in-libraries/04.software-serial/software-serial.md)
- U8g2 **2.36.19** (olikraus): `src/U8x8lib.h/.cpp`, `src/clib/u8x8_cad.c`, `src/clib/u8x8_d_ssd1306_128x64_noname.c` și referința U8x8. https://github.com/olikraus/u8g2 și https://github.com/olikraus/u8g2/wiki/u8x8reference
- Arduino, referința `tone()`. https://github.com/arduino/reference-en/blob/master/Language/Functions/Advanced%20IO/tone.adoc
- MFRC522 **1.4.12** (GithubCommunity / miguelbalboa). https://github.com/miguelbalboa/rfid/tree/1.4.12
- LittleFS, README (*power-loss resilience*, *wear leveling*). https://github.com/littlefs-project/littlefs
- Arduino CLI. https://arduino.github.io/arduino-cli/latest/

**Securitate**

- F. D. Garcia, G. de Koning Gans, R. Muijrers, P. van Rossum, R. Verdult, R. Wichers Schreur, B. Jacobs, *Dismantling MIFARE Classic*, ESORICS 2008, LNCS 5283, pp. 97–114, doi:10.1007/978-3-540-88313-5_7.
- RFC 7617, *The 'Basic' HTTP Authentication Scheme* (2015). https://www.rfc-editor.org/rfc/rfc7617

**Fără sursă oficială**

- Modulul OLED de 0,96″: nu avem fișa lui. Controlerul SSD1306, tensiunea acceptată pe VCC și toleranța la nivelurile I²C de 5 V sunt marcate ca presupuneri ([docs/conexiuni.md §7.2](docs/conexiuni.md#72-presupuneri-de-confirmat-pe-hardware)).
