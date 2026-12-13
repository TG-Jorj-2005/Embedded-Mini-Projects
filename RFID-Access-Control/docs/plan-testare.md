# Plan de testare și ghid de depanare

Documentul conține livrabilele 8 (planul de testare) și 9 (ghidul de depanare).

> **Notă de onestitate.** Pe hardware s-a verificat până acum (25.11.2026) doar prin mesajele seriale ale plăcilor: legătura UART în ambele sensuri, citirea cardurilor și ciclul „acces acordat → reblocare după 3 s”. Ce se vede și se aude (LED-uri, buzzer, ecranul OLED) confirmați voi. Pe PC s-au făcut doar verificările din T0 (README → [Ce s-a verificat și ce nu](../README.md#ce-s-a-verificat-și-ce-nu)): testele protocolului, simularea celor două plăci legate prin UART, compilarea reală a ambelor schițe (Uno și ESP32) cu uneltele din Arduino IDE. Coloanele **„Rezultat obținut”** și **„OK?”** le completați voi, după fiecare test fizic, iar tabelul completat intră în capitolul „Testare și rezultate” al referatului. Timpii așteptați sunt calculați din constantele din cod și din simulare; pe placă pot varia cu câteva sute de ms.

---

## 1. Pregătire

**Echipament:** montajul complet ([conexiuni.md](conexiuni.md)), două carduri **autorizate** (A1, A2, cu UID-urile trecute în `config.h`), un card **neautorizat** (N1), laptop cu Arduino IDE, telefon sau al doilea laptop pentru pagina web, multimetru, cronometru (telefonul e suficient).

**Ferestre deschise în timpul testelor:**

- Serial Monitor **ESP32**, 115200 baud, terminator *Newline*. Dacă Arduino IDE permite un singur Serial Monitor deschis, folosiți al doilea IDE sau `arduino-cli monitor`;
- Serial Monitor **Arduino**, 115200 baud;
- pagina web http://192.168.4.1 (modul AP).

**Notații:** „jurnal: X” înseamnă o linie nouă cu evenimentul X, vizibilă atât în Serial Monitor ESP32 (`[JURNAL] ...`), cât și pe pagină.

---

## 2. Teste

### T0. Verificări pe PC (fără hardware)

| Pas | Acțiune | Rezultat așteptat | Rezultat obținut | OK? |
|---|---|---|---|---|
| 1 | `cd firmware/test_protocol_pc && g++ -std=c++11 -Wall -Wextra -o test_protocol test_protocol.cpp && ./test_protocol` | compilare fără erori; ultima linie: `54 teste, 0 esecuri` | | |
| 2 | `g++ -std=gnu++11 -Wall -Wextra -DARDUINO_ARCH_AVR -Imock -I../esp32 test_simulare.cpp simulare_arduino.cpp ../esp32/legatura.cpp -o test_simulare && ./test_simulare` | scenariile S0–S10 (pornire, GRANT, DENY, ACK pierdut, cadru corupt, fir tăiat în fiecare sens, duplicate, heartbeat, magistrală I²C blocată, ecran fără VCC); ultima linie: `80 verificari, 0 esecuri` | | |
| 3 | În Arduino IDE: *Verify* pe `firmware/arduino_uno/arduino_uno.ino` (placa *Arduino Uno*) și pe `firmware/esp32/esp32.ino` (placa *ESP32 Dev Module*). Merg și comenzile `arduino-cli compile` din README | fără erori. Uno: `Sketch uses 16046 bytes (49%)`; ESP32: `Sketch uses 1105068 bytes (84%)`. Sunt valorile pentru versiunile din README, cu `config.h` neschimbat; după ce vă treceți cardurile și rețeaua, cresc cu câțiva octeți | | |

### T1. Alimentare și pornire

| Pas | Acțiune | Rezultat așteptat | Rezultat obținut | OK? |
|---|---|---|---|---|
| 1 | Verificările cu multimetrul din [conexiuni.md §6, pasul 9](conexiuni.md#6-instrucțiuni-de-asamblare) | fără scurtcircuite; GND continuu între plăci și ecran | | |
| 2 | Alimentați doar ESP32 | jurnal: `PORNIRE` (motiv `alimentare/EN`), `RC522_OK` cu versiunea ≠ 0x00/0xFF, `WIFI_AP_PORNIT ... IP 192.168.4.1` | | |
| 3 | Alimentați Arduino | LED-urile aprinse 1 s, fără bip; Serial Monitor Arduino: `-> $READY,0*57`; ESP32 jurnal: `ARDUINO_PORNIT` și `LEGATURA_OK` | | |
| 4 | Așteptați 3 s | ambele LED-uri **stinse** (starea `BLOCAT`, repaus), iar LED-ul „L” de pe Uno nu mai clipește; Serial Monitor Arduino: `STARE: FARA_LEGATURA -> BLOCAT` | | |
| 5 | Măsurați tensiunea în nodul divizorului | ~3,3 V (între 3,2 și 3,45 V) | | |
| 6 | Măsurați tensiunea pe D2 față de GND; apoi țineți apăsat **EN** pe ESP32 și măsurați din nou | ~3,3 V cu ESP32 pornit; cu EN apăsat, tensiunea **nu urcă spre 5 V** (pull-up-ul intern al D2 e dezactivat de firmware) | | |

### T2. Arduino singur (fără ESP32): ecran, LED-uri, buzzer

Deconectați firul GPIO17 → D2 sau lăsați ESP32 nealimentat.

| Pas | Acțiune | Rezultat așteptat | Rezultat obținut | OK? |
|---|---|---|---|---|
| 1 | Așteptați 6 s după pornire | LED-ul „L” de pe Uno clipește **lent** (1 Hz), LED-urile externe sunt stinse, ecranul arată `PORNIRE` / „Se asteapta ESP32”: `FARA_LEGATURA` | | |
| 2 | Scrieți `d` în Serial Monitor Arduino | ecranul arată `PERMIS` și numără 3, 2, 1; LED verde; 1 bip. După 3 s ecranul arată `BLOCAT`, iar după încă 6 s, fără ESP32, revine la `PORNIRE` | | |
| 3 | Scrieți `r` | ecranul arată `RESPINS`; LED roșu **aprins** 1,5 s; 3 bipuri | | |
| 4 | Scrieți `s` | se afișează starea și secundele de la ultimul cadru valid | | |
| 5 | Apăsați RESET pe Uno și citiți primele rânduri din Serial Monitor | `Ecran OLED gasit la adresa 0x3C` (sau 0x3D). Fără ecran: `Ecran OLED negasit ...`, iar restul merge la fel | | |

### T3. ESP32 + RC522 (citirea UID)

| Pas | Acțiune | Rezultat așteptat | Rezultat obținut | OK? |
|---|---|---|---|---|
| 1 | Apropiați N1 la 1–3 cm de antenă | `[RFID] Card XX:XX:XX:XX -> NECUNOSCUT` | | |
| 2 | Țineți N1 nemișcat 5 s | **un singur** eveniment (cardul trece în HALT, iar același UID este ignorat 3 s) | | |
| 3 | Îndepărtați N1 și apropiați-l din nou după > 3 s | un eveniment nou | | |
| 4 | Comanda `carduri` | lista cu A1, A2 și numele lor | | |

### T4. Card autorizat

| Pas | Acțiune | Rezultat așteptat | Rezultat obținut | OK? |
|---|---|---|---|---|
| 1 | Apropiați A1 | în < 0,5 s: ecranul arată `PERMIS` și secundele rămase, LED verde aprins, LED roșu stins, 1 bip | | |
| 2 | Urmăriți ESP32 | `[UART] -> $GRANT,<seq>,3000*..`, `[UART] <- $ACK,<seq>*..`, jurnal `ACCES_ACORDAT;<UID A1>;<nume A1>` | | |
| 3 | Așteptați | după **3 s ±0,2 s**: ecranul revine la `BLOCAT`, LED-urile se sting; jurnal `USA_BLOCATA ... seq=<seq>` (în simulare: `DONE` la 3,03 s după `GRANT`) | | |
| 4 | Pagina web | „Ultimul card”: UID A1 · ACORDAT (verde); contorul „acordate” crește cu 1 | | |
| 5 | Apropiați A1, apoi A2 la 1,5 s distanță | ambele acordate; la al doilea `GRANT`, ușa rămâne deschisă și temporizarea de 3 s repornește | | |

### T5. Card neautorizat

| Pas | Acțiune | Rezultat așteptat | Rezultat obținut | OK? |
|---|---|---|---|---|
| 1 | Apropiați N1 | ecranul arată `RESPINS`, ușa rămâne blocată; LED roșu aprins 1,5 s; 3 bipuri | | |
| 2 | Jurnal | `ACCES_REFUZAT;<UID N1>;card neautorizat` | | |
| 3 | Pagina web | UID N1 · REFUZAT (roșu); contorul „refuzate” crește cu 1 | | |
| 4 | Apropiați A1, apoi N1 cât ușa e deschisă | ușa rămâne deschisă; N1 produce doar 3 bipuri scurte și `ACCES_REFUZAT` | | |

### T6. Wi‑Fi indisponibil

**Varianta AP (implicită):**

| Pas | Acțiune | Rezultat așteptat | Rezultat obținut | OK? |
|---|---|---|---|---|
| 1 | Consola ESP32: `wifi off` | jurnal `WIFI_OPRIT`; rețeaua `Acces-RFID-Demo` dispare de pe telefon; pagina afișează „Nu se poate contacta ESP32” | | |
| 2 | Apropiați A1, apoi N1 | **exact ca T4 și T5**: accesul funcționează fără Wi‑Fi; evenimentele apar în Serial Monitor | | |
| 3 | `wifi on`, reconectați telefonul, reîncărcați pagina | jurnal `WIFI_AP_PORNIT`; evenimentele de la pasul 2 se văd pe pagină | | |

**Varianta STA** (cu `MOD_WIFI_STA` și hotspot de telefon):

| Pas | Acțiune | Rezultat așteptat | Rezultat obținut | OK? |
|---|---|---|---|---|
| 1 | Porniți cu hotspotul **oprit** | `PORNIRE`, `RC522_OK`, `[WIFI] Conectare...`, apoi `[WIFI] Reincercare conectare...` la 15 s; **accesul funcționează** | | |
| 2 | Porniți hotspotul | în ≤ ~15–20 s: jurnal `WIFI_CONECTAT ... IP ...`; ora devine validă după sincronizarea NTP (dacă hotspotul are Internet) | | |
| 3 | Opriți hotspotul | jurnal `WIFI_DECONECTAT;-;accesul RFID continua local` în ≤ ~2 s; A1 și N1 funcționează normal | | |

### T7. Legătura UART întreruptă

| Pas | Acțiune | Rezultat așteptat | Rezultat obținut | OK? |
|---|---|---|---|---|
| 1 | Scoateți firul **GPIO17 → D2** (ESP32 nu mai ajunge la Arduino) | ESP32: după ~4–7 s (6,1 s în simulare), jurnal `LEGATURA_PIERDUTA`; pagina: „NU RĂSPUNDE”. Arduino: după ≤ 6 s de la ultimul cadru primit, clipește LED-ul „L” de pe Uno (`FARA_LEGATURA`) | | |
| 2 | Apropiați A1 | ESP32 trimite `GRANT` de 3 ori (`retransmisia 1`, `retransmisia 2`); după ~0,9 s, jurnal `ACCES_ESUAT ... usa ramane blocata`; **ecranul nu arată `PERMIS`** | | |
| 3 | Reconectați firul | în ≤ ~2,5 s (1,4 s în simulare): jurnal `LEGATURA_OK`; Arduino `FARA_LEGATURA -> BLOCAT`; A1 funcționează din nou | | |
| 4 | Scoateți firul **D3 → divizor** (Arduino nu mai ajunge la ESP32) | ESP32: `LEGATURA_PIERDUTA` după ~4–7 s. Arduino primește în continuare `PING`, deci **rămâne `BLOCAT`** (LED-urile stinse, LED-ul „L” nu clipește) | | |
| 5 | Apropiați A1 (cu firul D3 tot scos) | Arduino **deschide** (a primit `GRANT`), dar `ACK`-urile nu ajung; ESP32 retransmite, iar Arduino arată `(retransmisie - deja executata)` (nu redeschide); ESP32 scrie `ACCES_ESUAT` | | |
| 6 | Scoateți **firul GND** dintre plăci (cu D2 și D3 conectate) | comportament imprevizibil: erori de sumă de control, cadre invalide, apoi `LEGATURA_PIERDUTA`. Arată de ce masa comună este obligatorie. **Reconectați imediat** | | |

> Observație pentru referat: pasul 5 arată limita fundamentală a confirmărilor. Când răspunsul se pierde, emițătorul nu poate ști dacă acțiunea a avut loc („problema celor doi generali”). Proiectul alege varianta prudentă: raportează eșec, iar ușa se închide oricum singură după 3 s.

### T8. Comenzi invalide (tratarea erorilor de protocol)

Din consola ESP32 se trimit cadre construite manual cu `raw`. Răspunsurile se văd în Serial Monitor Arduino (`-> $NAK...`) și pe ESP32 (`[UART] <- $NAK...`).

| Pas | Comandă în consola ESP32 | Rezultat așteptat pe Arduino | Rezultat obținut | OK? |
|---|---|---|---|---|
| 1 | `raw $GRANT,5,3000*78` (cadru corect) | `ACK,5`; ușa se deschide 3 s | | |
| 2 | `raw $GRANT,5,3000*78` (repetat imediat) | `ACK,5` + `(retransmisie - deja executata)`; nu redeschide | | |
| 3 | `raw $GRANT,6,3000*00` (sumă de control greșită) | `-> $NAK,0,E1*00`; ecranul nu se schimbă | | |
| 4 | `raw GRANT,6,3000*79` (fără `$`) | `-> $NAK,0,E2*03` | | |
| 5 | `raw $OPEN,7*0F` (comandă necunoscută) | `-> $NAK,7,E3*05` | | |
| 6 | `raw $GRANT,8,200*44` (durată < 500 ms) | `-> $NAK,8,E4*0D` | | |
| 7 | `raw $ACK,9*5C` (cadru valid, dar în sensul greșit) | `-> $NAK,9,E3*0B` | | |
| 8 | `raw xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx` (50 de caractere) | `<- (linie prea lunga, ignorata)` și `NAK,0,E2` | | |

`NAK`-urile din testele `raw` nu afectează comenzile reale. ESP32 le tratează doar dacă o comandă proprie așteaptă confirmare.

### T9. Repornirea sistemului

| Pas | Acțiune | Rezultat așteptat | Rezultat obținut | OK? |
|---|---|---|---|---|
| 1 | Notați numărul „Pornire nr.” de pe pagină (de ex. #5); generați 2–3 evenimente | – | | |
| 2 | Apăsați **EN** pe ESP32 | jurnal `PORNIRE` cu nr. **#6**; evenimentele vechi sunt încă în tabel și în `/jurnal.csv` (linii cu „pornire” = 5) | | |
| 3 | Imediat după, apropiați A1 | funcționează (după ~1–2 s de la reset); fără ca prima comandă să fie luată drept duplicat, datorită SEQ-ului inițial aleator și golirii memoriei de duplicate la primul `PING` | | |
| 4 | Apăsați **RESET** pe Arduino cu ușa **deschisă** (imediat după A1) | Arduino pornește cu ușa blocată: ecranul arată `PORNIRE`, apoi `BLOCAT` (fail-secure); ESP32 jurnal `ARDUINO_PORNIT`; **nu** apare `USA_BLOCATA` pentru acel `GRANT` | | |
| 5 | Scoateți **toate** alimentările 10 s, apoi le reconectați | ecranul arată `PORNIRE`, apoi `BLOCAT`; jurnalul se păstrează; contorul de porniri crește; ora este `-` până la NTP sau browser | | |
| 6 | Deschideți pagina după repornire (modul AP) | jurnal `ORA_SETATA;-;din browser`; evenimentele următoare au data și ora | | |
| 7 | Reîncărcați programul pe ESP32 (Upload) | jurnalul **rămâne** (upload-ul nu șterge partiția LittleFS) | | |

### T10. Teste suplimentare (opționale)

| Pas | Acțiune | Rezultat așteptat | Rezultat obținut | OK? |
|---|---|---|---|---|
| 1 | Scoateți firul **MISO** al RC522 în funcționare | în ≤ 30 s, de regulă `RC522_EROARE` (versiune 0x00 sau 0xFF); pagina: „Cititor RC522: EROARE”; reîncercare la 5 s. Detecția nu e garantată: o linie MISO „în aer” poate da și alte valori. Notați ce observați | | |
| 2 | Reconectați MISO | în ≤ 5 s: `RC522_OK` | | |
| 3 | Descărcați `/jurnal.csv` și deschideți-l în LibreOffice/Excel (separator `;`) | coloanele pornire, secunde, data_ora, eveniment, uid, detalii | | |
| 4 | Butonul „Șterge jurnalul” | tabelul conține doar `JURNAL_STERS` | | |
| 5 | Pagina cu parolă greșită | browserul cere din nou autentificarea (HTTP 401) | | |
| 6 | Distanța maximă de citire | de notat (de obicei câțiva cm: 2–5 cm pentru card, mai puțin pentru breloc) | | |
| 7 | 20 de citiri consecutive A1 / N1 alternativ | 20 de evenimente corecte; pe pagină „retransmise” ≈ 0 | | |

### Sumar pentru referat

| Test | Descriere | Rezultat (OK / NOK / parțial) | Observații |
|---|---|---|---|
| T0 | Protocol pe PC | | |
| T1 | Alimentare și pornire | | |
| T2 | Arduino singur | | |
| T3 | Citire UID | | |
| T4 | Card autorizat | | |
| T5 | Card neautorizat | | |
| T6 | Wi‑Fi indisponibil | | |
| T7 | UART întrerupt | | |
| T8 | Comenzi invalide | | |
| T9 | Repornire | | |
| T10 | Suplimentare | | |

---

## 3. Ghid de depanare

### 3.1 Compilare și încărcare

| Simptom | Cauză probabilă | Ce faceți |
|---|---|---|
| `MFRC522.h: No such file or directory` | biblioteca nu e instalată | Library Manager → „MFRC522” de **GithubCommunity** |
| Erori de compilare în biblioteca MFRC522 cu nucleul ESP32 | versiune veche a bibliotecii sau a nucleului | folosiți **MFRC522 1.4.12** (declară compatibilitate `esp32`) și **esp32 3.3.x** (stabil; proiectul a fost compilat cu 3.3.13). **Nu** instalați versiunea pre-lansare 4.0.0-RC1, care nu a fost verificată |
| `Sketch too big` / „text section exceeds available space” pe ESP32 | aplicația depășește 1.310.720 de octeți (schema implicită). Proiectul livrat ocupă 83%, deci problema apare doar după adăugiri mari | *Tools → Partition Scheme → Huge APP (3MB No OTA/1MB SPIFFS)*. Păstrează o partiție `spiffs`, deci jurnalul funcționează în continuare (se reformatează o dată) |
| `'Serial2' was not declared` | placa selectată are doar 2 UART-uri (C3, S2) sau nu e „ESP32 Dev Module” | selectați placa corectă sau `#define PORT_LEGATURA Serial1` |
| `LittleFS.h: No such file` | nucleul ESP32 e mai vechi de 2.0 | actualizați pachetul esp32 |
| Pe Arduino: `SoftwareSerial.h` lipsește | placa selectată nu e AVR | *Tools → Board → Arduino Uno* |
| `Permission denied: '/dev/ttyUSB0'` (Linux) | utilizatorul nu e în grupul `dialout` | `sudo usermod -aG dialout $USER`, apoi delogare; verificați cu `groups` |
| Portul ESP32 nu apare deloc | cablu USB doar de alimentare, fără date | alt cablu |
| Încărcarea pe Uno eșuează cu `not in sync: resp=0x00` | un fir pe pinii „RX←0” / „TX→1” (D0/D1), de exemplu firul de la ESP32 TX2 pus pe D0 în loc de D2 | mutați firele pe pinii 2 și 3; D0 și D1 rămân liberi. Test rapid: dacă încărcarea reușește cât țineți apăsat butonul EN al ESP32, firul ESP32 e pe D0 |
| Portul unei clone CH340 apare și dispare (Ubuntu) | serviciul `brltty` „fură” portul | dezinstalați `brltty` sau dezactivați-i regulile udev |
| `Failed to connect to ESP32: Wrong boot mode detected` | placa nu a intrat automat în modul de programare | țineți **BOOT** apăsat cât apare `Connecting...` |
| Upload-ul pe ESP32 eșuează doar cu circuitul montat | un pin de strapping e tras în nivelul greșit la reset | verificați că nimic nu e legat la GPIO0, 2, 12, 15; deconectați temporar firele de pe ESP32 |

### 3.2 RFID

| Simptom | Cauză probabilă | Ce faceți |
|---|---|---|
| `RC522_EROARE ... 0x00` sau `0xFF` | cablaj SPI greșit, RC522 nealimentat, pini nelipiți | verificați 3,3 V pe modul, ordinea SDA/SCK/MOSI/MISO (MISO și MOSI inversate e greșeala clasică) și lipiturile |
| Versiunea e citită corect, dar niciun card nu e detectat | antenă ecranată de metal, card incompatibil (125 kHz EM4100 **nu** merge pe 13,56 MHz) | țineți cardul paralel cu antena, la 1–3 cm; verificați frecvența cardului |
| Citiri intermitente | fire lungi, contacte slabe, alimentare cu zgomot | fire mai scurte, pini lipiți; opțional `rfid.PCD_SetAntennaGain(MFRC522::RxGain_max)` după `PCD_Init()` |
| Cardul e citit la fiecare apropiere, dar UID-ul diferă de fiecare dată | card sau telefon cu **UID aleator** (de ex. emularea NFC pe telefon) | folosiți un card fizic; UID-urile aleatoare nu se pot înrola |
| Același UID nu apare în listă deși l-ați copiat | separator sau număr de octeți diferit | copiați exact textul din jurnal (de ex. `04:5A:21:B2:6C:80:00`, 7 octeți) |

### 3.3 UART

| Simptom | Cauză probabilă | Ce faceți |
|---|---|---|
| `LEGATURA_PIERDUTA` permanent, iar pe Arduino clipește LED-ul „L” | TX și RX inversate; masă lipsă; Arduino fără program; viteze diferite | ESP32 **TX17 → D2**, **D3 → RX16**; GND comun; ambele la 9600 (`PROTO_BAUD`) |
| Arduino primește (răspunde), dar ESP32 tot nu vede `ACK` | lipsește legătura D3 → divizor → GPIO16 sau divizorul e greșit | măsurați ~3,3 V în nodul divizorului; verificați R2 la GND |
| Multe `NAK,0,E1` / `cadre_invalide` mari | zgomot, masă slabă, nivel 3,3 V la limită pe D2 | fire scurte, GND bun; treceți la convertorul de nivel BSS138 |
| Mesaje „ciudate” în Serial Monitor | baud greșit în Serial Monitor | 115200 pe ambele plăci (legătura dintre ele este separată, la 9600) |
| ESP32 GPIO16 cald, comportament ciudat | 5 V aplicat direct (lipsește divizorul) | **opriți imediat**; montați divizorul. Pinul poate fi deja deteriorat: mutați RX pe alt GPIO (de ex. 26) |
| Pe D2 se măsoară ~5 V când ESP32 e în reset sau oprit | pull-up-ul intern al `SoftwareSerial` e activ: rulează o versiune veche a programului Arduino | reîncărcați `arduino_uno.ino` (conține `pinMode(PIN_LEGATURA_RX, INPUT)` după `legatura.begin()`) |
| Caractere parazite / `NAK` în Serial Monitor Arduino cât ESP32 e în reset sau se programează | D2 e „în aer” (fără pull-up) cât GPIO17 nu e condus | normal și inofensiv: protocolul ignoră cadrele invalide. Opțional: 10 kΩ între D2 și **3V3 ESP32** (nu 5 V) |
| LED-ul de alimentare al unei plăci oprite luminează slab | placa oprită e alimentată parțial prin firele UART, prin diodele de protecție | alimentați ambele plăci sau scoateți firele UART (vezi [conexiuni.md §3](conexiuni.md#3-alimentare-și-masă)) |

### 3.4 Ecran, LED-uri, buzzer, alimentare

| Simptom | Cauză probabilă | Ce faceți |
|---|---|---|
| Ecranul rămâne negru; în Serial Monitor-ul Arduino apare `ecranul pare NEALIMENTAT` | firul VCC nu face contact sau e pe alt pin (de ex. VIN, care pe USB nu are 5 V). Fără VCC, ecranul se alimentează slab prin SDA/SCL: răspunde o dată la adresă, apoi blochează magistrala (`eroare pe I2C`). Pe montajul real, pe 26.11.2026: 0,5 V pe ambele linii | VCC la pinul **5V**, apăsat bine pe pinul ecranului; GND la masă. Apoi RESET pe Uno |
| Ecranul rămâne negru; în Serial Monitor-ul Arduino apare `Ecran OLED negasit` | VCC sau GND lipsă; SDA și SCL inversate; fir pe alt pin decât A4/A5; contact slab | verificați cele 4 fire după numele de lângă pinii ecranului, apoi apăsați RESET pe Uno: ecranul se caută doar la pornire |
| Textul e decalat cu 2 coloane sau apare o dungă de puncte pe margine | modulul are controler SH1106 (des la ecranele de 1,3″) | `#define ECRAN_SH1106 1` în `arduino_uno.ino`, apoi reîncărcați programul |
| `Ecran OLED: eroare pe I2C, ecranul nu mai este folosit` | un fir SDA/SCL atinge masa sau are contact intermitent | verificați firele, apoi RESET pe Uno. Până atunci accesul, LED-urile și buzzerul merg normal |
| LED nu se aprinde | polaritate inversată; rezistență pe rândul greșit al breadboard-ului | piciorul lung (anodul) spre pin; verificați rândurile |
| Buzzerul doar țăcăne | buzzer **pasiv** comandat ca activ (nivel HIGH continuu) | `BUZZER_ACTIV = false`, ca să sune cu `tone()`; 100 Ω în serie; pentru volum maxim încercați `FRECVENTA_BUZZER_PASIV_HZ` între 2000 și 4000 |
| Buzzer sună continuu sau deloc | buzzer pasiv folosit ca activ (sau invers); modul cu logică inversată | ajustați `BUZZER_ACTIV`; inversați HIGH/LOW în `buzzer()` |
| Buzzerul sună slab, iar Arduino se încălzește | buzzerul consumă prea mult direct din pin | tranzistor NPN, vezi [conexiuni.md §2.3](conexiuni.md#23-perifericele-arduino) |

### 3.5 Wi‑Fi și pagina web

| Simptom | Cauză probabilă | Ce faceți |
|---|---|---|
| Rețeaua `Acces-RFID-Demo` nu apare | Wi‑Fi oprit cu `wifi off`; parola AP are < 8 caractere (atunci `softAP` eșuează: `WIFI_EROARE`) | `wifi on`; parolă de ≥ 8 caractere |
| Telefonul se conectează la AP, dar „nu are Internet” și revine la date mobile | comportament normal al telefonului | dezactivați datele mobile sau confirmați „rămâi conectat” |
| Modul STA nu se conectează niciodată | rețea de 5 GHz, WPA2-Enterprise, SSID sau parolă greșite | hotspot de 2,4 GHz, WPA2-Personal; verificați `STA_SSID` și `STA_PAROLA` |
| `http://acces-rfid.local` nu merge | mDNS nu e suportat de sistemul clientului (unele versiuni Android/Windows) | folosiți adresa IP |
| Pagina cere mereu parola | utilizator sau parolă greșite | valorile `WEB_UTILIZATOR` / `WEB_PAROLA` din `config.h` |
| Pagina se încarcă, dar valorile nu se actualizează | conexiune pierdută (apare banda roșie) sau browser foarte vechi | reîncărcați; folosiți un browser actual |
| Ora rămâne „nesetată” | modul AP fără pagină deschisă; STA fără Internet | deschideți pagina (ora vine din browser) sau oferiți Internet hotspotului |
| Pagina nu mai răspunde după `wifi off` / `wifi on` | serverul nu s-a reatașat la interfață | apăsați EN pe ESP32 (jurnalul se păstrează) |

### 3.6 Jurnal

| Simptom | Cauză probabilă | Ce faceți |
|---|---|---|
| `LittleFS indisponibil - jurnalul se pastreaza doar in RAM` | schemă de partiții fără zonă de fișiere (de ex. „No FS”) | *Tools → Partition Scheme →* „Default 4MB with spiffs” |
| Prima pornire după upload durează câteva secunde în plus | LittleFS formatează partiția la prima utilizare | normal, o singură dată |
| Jurnalul a dispărut după upload | opțiunea *Erase All Flash Before Sketch Upload* era activată | dezactivați-o |
| Evenimentele vechi lipsesc | rotația (2 × 32 KB) | măriți `JURNAL_DIMENSIUNE_MAX` sau descărcați periodic CSV-ul |
