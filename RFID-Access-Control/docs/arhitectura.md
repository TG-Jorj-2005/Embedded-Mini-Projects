# Specificație, arhitectură, componente și protocol UART

Documentul conține livrabilele 1, 2, 3 și 5: specificația, arhitectura, lista de componente și protocolul UART. Schema de conectare (livrabilul 4) este în [conexiuni.md](conexiuni.md).

Diagramele sunt scrise în **Mermaid** și se afișează direct pe GitHub/GitLab și în VS Code (cu extensia *Markdown Preview Mermaid Support*). Pentru referat le puteți exporta ca imagini din https://mermaid.live. Diagrama bloc are și o variantă ASCII.

---

## 1. Specificația proiectului

### 1.1 Obiectiv

Proiectul realizează o machetă de control al accesului. O persoană se identifică cu un card sau un breloc RFID. Sistemul hotărăște **local** dacă îi permite accesul, semnalizează vizual și sonor, arată starea ușii (simulate) pe un ecran OLED și înregistrează fiecare eveniment într-un jurnal. Jurnalul se poate consulta din browser, prin Wi‑Fi.

Proiectul urmărește, ca obiective de învățare: lucrul cu periferice pe **SPI** (RC522), comunicația între două microcontrolere pe **UART**, cu un protocol propriu (cadre, sumă de control, confirmări, retransmisii), **adaptarea nivelurilor logice de 3,3 V și 5 V**, comanda unui ecran pe magistrala **I²C**, programarea **neblocantă** cu mașini de stări și stocarea persistentă în **memoria flash**.

### 1.2 Funcționalități obligatorii

| Cod | Funcționalitate | Unde e implementată |
|---|---|---|
| F1 | Citirea UID-ului cardurilor ISO/IEC 14443A (MIFARE Classic, Ultralight, NTAG) cu RC522 | `esp32.ino` → `ruleazaAcces()` |
| F2 | Verificarea **locală** a UID-ului într-o listă de carduri, fiecare cu drept de acces da / nu; lista e salvată în flash și administrată din pagina web | `carduri.cpp` → `carduriCauta()`; lista inițială în `config.h` → `CARDURI_AUTORIZATE` |
| F3 | Acces acordat: ușa (simulată) se deschide 3 s. Ecranul arată `PERMIS` și secundele rămase, LED-ul verde se aprinde, se aude un bip | `arduino_uno.ino` → `deschide()` |
| F4 | Acces refuzat: ușa rămâne blocată, ecranul arată `RESPINS`, LED-ul roșu e aprins 1,5 s, 3 bipuri | `arduino_uno.ino` → `refuza()` |
| F5 | Comunicație UART ESP32 ↔ Arduino cu sumă de control, confirmare (ACK/NAK), retransmisie și detectarea plăcii care nu răspunde | `protocol.h`, `legatura.cpp`, `arduino_uno.ino` |
| F6 | Jurnalizarea evenimentelor cu număr de pornire, timp de la pornire, dată și oră (dacă sunt cunoscute), eveniment, UID și detalii | `jurnal.cpp` |
| F7 | Păstrarea jurnalului după repornire (fișier CSV în flash, LittleFS) | `jurnal.cpp` |
| F8 | Interfață web de monitorizare, cu autentificare: stare, ultimele evenimente, descărcarea și ștergerea jurnalului | `server_web.cpp`, `pagina_web.h` |
| F9 | **Funcționare fără Wi‑Fi:** decizia de acces nu depinde de rețea | arhitectură: verificarea se face pe ESP32, Wi‑Fi-ul servește doar la monitorizare |
| F10 | Comportament *fail-secure*: la pornire, la pierderea legăturii sau la o comandă neconfirmată, ușa (simulată) rămâne blocată | ambele plăci |

### 1.3 Scenarii de utilizare

| Scenariu | Desfășurare | Rezultat așteptat |
|---|---|---|
| **S1 – Card autorizat** | Utilizatorul apropie un card din listă. | ESP32 trimite `GRANT`, iar Arduino confirmă cu `ACK`. Ecranul arată `PERMIS` și numără 3, 2, 1 secunde, LED-ul verde se aprinde, se aude un bip. După 3 s Arduino trimite `DONE`, iar ecranul revine la `BLOCAT`. În jurnal apar `ACCES_ACORDAT` și apoi `USA_BLOCATA`. |
| **S2 – Card neautorizat** | Utilizatorul apropie un card necunoscut. | ESP32 trimite `DENY`. LED-ul roșu se aprinde 1,5 s, se aud 3 bipuri, ecranul arată `RESPINS`, ușa rămâne blocată. În jurnal apare `ACCES_REFUZAT` cu UID-ul cardului. |
| **S3 – Monitorizare** | Administratorul se conectează la Wi‑Fi și deschide pagina. | Vede starea sistemului și ultimele 40 de evenimente, actualizate la 2 s. Poate descărca jurnalul în format CSV. |
| **S4 – Fără Wi‑Fi** | Routerul este oprit sau rețeaua lipsește. | S1 și S2 funcționează la fel. În modul STA, jurnalul notează `WIFI_DECONECTAT`, iar ESP32 reîncearcă conectarea la 15 s. |
| **S5 – Legătura UART este întreruptă** | Un fir TX/RX se desprinde. | În ~4–7 s (6,1 s în simularea pe PC), ESP32 scrie `LEGATURA_PIERDUTA` în jurnal, iar pe Arduino clipește LED-ul „L” de pe placă (LED-urile externe rămân stinse). Un card autorizat produce `ACCES_ESUAT` și ușa **rămâne blocată**. |
| **S6 – Repornire** | Se taie alimentarea sau se apasă reset. | Ușa pornește blocată, iar ecranul arată `PORNIRE` până la primul cadru de la ESP32. Jurnalul se păstrează, iar numărul de pornire crește cu 1. Când Arduino repornește, ESP32 notează `ARDUINO_PORNIT`. |
| **S7 – Înrolarea unui card** | Administratorul vrea să autorizeze un card nou. | Apropie cardul (refuzat), apoi pe pagina web apasă **Dă acces** la „Ultimul card refuzat” și îi dă un nume. Cardul e salvat în `/carduri.csv` și funcționează imediat, fără reîncărcarea programului. |
| **S8 – Retragerea accesului** | Un card e pierdut sau un utilizator pleacă. | Pe pagina web, **Ia accesul** (cardul rămâne în listă, refuzat cu motivul `card fara acces`) sau **Șterge**. Schimbarea se vede în jurnal și rămâne după repornire. |

### 1.4 Limite și ipoteze

**Securitate (didactic, nu real):**

- Proiectul folosește **numai UID-ul** cardului. UID-ul este transmis necriptat oricărui cititor din apropiere, se poate citi cu un telefon cu NFC și se poate scrie pe carduri „cu UID modificabil”, ușor de cumpărat. Cine copiază UID-ul obține acces.
- Chiar și autentificarea pe sectoare a cardurilor MIFARE Classic (algoritmul Crypto1) este compromisă și documentată public. Un sistem real ar folosi carduri cu criptografie modernă (de ex. MIFARE DESFire EV2/EV3, cu chei AES și autentificare reciprocă) și un controler protejat fizic.
- Interfața web folosește **HTTP simplu, cu autentificare Basic**. Parola circulă necodificată criptografic prin rețea, iar oricine se află în aceeași rețea o poate intercepta. Parola rețelei AP și parola paginii sunt scrise în cod.
- Comenzile de test (`d` pe Arduino, `raw` pe ESP32) sunt accesibile oricui are acces fizic la portul USB. Într-un sistem real ar fi dezactivate.
- Legătura UART nu este autentificată. Cine pune un fir pe D2 poate trimite `GRANT`. Firele sunt considerate în interiorul unei carcase.

**Funcționale:**

- Ușa și încuietoarea sunt **simulate**: starea lor apare pe ecranul OLED și prin LED-uri. Nu se comandă o yală reală și nu se lucrează cu 230 V.
- Lista de carduri este fixă, în `config.h`. Un card nou cere reîncărcarea programului. A fost o alegere de simplitate: nu există nicio bază de date și nicio interfață de administrare care să poată fi atacată.
- Cardurile se citesc **unul câte unul**. Dacă în câmp sunt două carduri, se citește doar unul.
- ESP32 **nu are ceas cu baterie (RTC)**. Data și ora se obțin prin NTP în modul STA, cu Internet, sau din browser în modul AP. Până atunci, jurnalul folosește numărul de pornire și secundele trecute de la pornire.
- Serverul web este **sincron**. O cerere HTTP foarte lentă poate întârzia citirea următorului card cu câteva zeci sau sute de milisecunde. Pentru o machetă este acceptabil.
- Alte operații care blochează bucla pentru scurt timp: un apel `PICC_IsNewCardPresent()` durează cel mult ~36 ms (biblioteca MFRC522), scrierea unei linii în jurnal poate dura până la ~0,5 s dacă trebuie șters un sector de flash (fișa ESP32-WROOM-32E: tipic 70 ms, maximum 500 ms), iar în modul STA fără rețea `WiFi.disconnect()` așteaptă cel mult 100 ms, o dată la 15 s. Octeții UART primiți între timp rămân în bufferul driverului, iar protocolul nu este afectat.
- Nu există ieșire de urgență, senzor de ușă sau alimentare de rezervă. Un sistem real pentru uși de evacuare are cerințe legale de tip *fail-safe* (se deschide la pană de curent). Aici am ales *fail-secure*.

**Jurnal:** limitările stocării sunt descrise în [§2.7](#27-stocarea-jurnalului-pe-esp32).

---

## 2. Arhitectura

### 2.1 Împărțirea rolurilor

| Placă | Rol | Ce conține | De ce acolo |
|---|---|---|---|
| **ESP32 DevKit** (3,3 V, 240 MHz, 520 KB SRAM, 4 MB flash, Wi‑Fi) | **decident**: citește cardul, decide, jurnalizează, servește pagina web | RC522 pe SPI, lista de carduri, jurnalul LittleFS, serverul HTTP, partea „master” a protocolului UART | Are Wi‑Fi, memorie RAM și flash pentru jurnal și pagina web, și funcționează la 3,3 V, ca RC522 |
| **Arduino Uno R3** (ATmega328P, 5 V, 16 MHz, 2 KB SRAM) | **executant**: execută comenzi și semnalizează | ecran OLED (I²C), LED-uri, buzzer, mașina de stări a ușii, partea „slave” a protocolului UART | Lucrează la 5 V, deci LED-urile, buzzerul și ecranul se leagă direct. ESP32 rămâne liber pentru RFID, Wi‑Fi și jurnal |

Separarea urmează principiul „cine decide nu acționează direct”. Arduino nu are lista de carduri și execută doar comenzi valide (cu suma de control corectă). ESP32 nu consideră o ușă deschisă fără confirmarea lui Arduino.

### 2.2 Diagrama bloc

```mermaid
flowchart LR
  CARD(["Card / breloc RFID<br/>13,56 MHz"]) -.->|câmp RF| RC522
  RC522["Cititor RC522<br/>(MFRC522), 3,3 V"] -->|SPI: SCK, MOSI, MISO, SS| ESP
  ESP["ESP32 DevKit<br/>• listă carduri autorizate<br/>• decizie acces<br/>• jurnal LittleFS<br/>• server web"]
  ESP -->|"UART: GPIO17 → 1 kΩ → D2 (3,3 V)"| UNO
  UNO -->|"UART: D3 → divizor → GPIO16"| ESP
  ESP -.->|Wi‑Fi 2,4 GHz, HTTP| WEB["Telefon / laptop<br/>browser"]
  UNO["Arduino Uno R3<br/>• mașina de stări a încuietorii<br/>• temporizări"]
  UNO -->|"I²C: A4 = SDA, A5 = SCL"| OLED["Ecran OLED 0,96″<br/>(starea ușii)"]
  UNO -->|D6 / D7| LED["LED verde / LED roșu"]
  UNO -->|D8| BUZ["Buzzer"]
  USB1["USB laptop"] --> ESP
  USB2["USB laptop"] --> UNO
```

Variantă ASCII (pentru referat sau tablă):

```
                       SPI                        UART 9600 8N1
 [Card RFID] ~~RF~~ [RC522 3,3V] ======> [ ESP32 DevKit ] --TX17--[1k]--------> D2 [ Arduino Uno ] --A4/A5 I2C--> [OLED 0,96"]
                                           | lista carduri   <--RX16--[div]--- D3 [  stari usa   ] --D6/D7------> [LED V / LED R]
                                           | jurnal flash                           [ temporizari ] --D8---------> [Buzzer]
                                           | server web                                   |
                                           v                                              |
                                    ((( Wi-Fi )))                                 GND comun: ESP32 = Uno
                                           |
                                   [Browser telefon/PC]
```

### 2.3 Fluxul datelor (card autorizat)

```mermaid
sequenceDiagram
  autonumber
  participant C as Card
  participant R as RC522
  participant E as ESP32
  participant A as Arduino
  participant B as Browser
  C->>R: răspuns la REQA / anticoliziune (UID)
  R->>E: UID prin SPI
  E->>E: caută UID în lista de carduri (local, din /carduri.csv)
  E->>A: $GRANT,17,3000*4B
  A->>E: $ACK,17*63
  A->>A: ecran PERMIS + secundele rămase, LED verde, bip
  E->>E: jurnal: ACCES_ACORDAT (RAM + flash)
  Note over A: după 3000 ms
  A->>E: $DONE,17*2A
  A->>A: ecran BLOCAT, LED-uri stinse
  E->>E: jurnal: USA_BLOCATA
  B->>E: GET /api/stare, /api/jurnal (la 2 s)
  E->>B: JSON + ultimele evenimente
```

### 2.4 Mașina de stări a accesului (ESP32)

```mermaid
stateDiagram-v2
  [*] --> INITIALIZARE
  INITIALIZARE --> ASTEPTARE_CARD : jurnal, RC522, UART, Wi‑Fi pornite
  ASTEPTARE_CARD --> ASTEPTARE_CARD : același UID sub 3 s / ignorat
  ASTEPTARE_CARD --> VERIFICARE : card nou citit (UID)
  VERIFICARE --> ASTEPTARE_CONFIRMARE : UID în listă / trimite GRANT
  VERIFICARE --> ASTEPTARE_CONFIRMARE : UID necunoscut / trimite DENY
  ASTEPTARE_CONFIRMARE --> ASTEPTARE_CONFIRMARE : fără ACK în 300 ms sau NAK, sub 3 încercări / retransmite
  ASTEPTARE_CONFIRMARE --> PAUZA : ACK / jurnal ACCES_ACORDAT sau ACCES_REFUZAT
  ASTEPTARE_CONFIRMARE --> PAUZA : 3 încercări fără ACK / jurnal ACCES_ESUAT, LEGATURA_PIERDUTA
  PAUZA --> ASTEPTARE_CARD : după 1 s
```

| Stare | Ce face | Ieșiri |
|---|---|---|
| `ASTEPTARE_CARD` | interoghează RC522 (`PICC_IsNewCardPresent`) la fiecare trecere prin `loop()` | card nou → `VERIFICARE` |
| `VERIFICARE` | stare instantanee: compară UID-ul cu lista (`strcasecmp`) și alege `GRANT` sau `DENY` | imediat → `ASTEPTARE_CONFIRMARE` |
| `ASTEPTARE_CONFIRMARE` | modulul `legatura` așteaptă `ACK` și retransmite la nevoie | `ACK` sau eșec după ≤ 3 × 300 ms → `PAUZA` |
| `PAUZA` | 1 s fără citiri: evită dublarea evenimentelor | după 1 s → `ASTEPTARE_CARD` |

În paralel, fără să blocheze mașina de stări, rulează: heartbeat-ul UART (`PING` după 2 s în care ESP32 nu a transmis nimic), verificarea cititorului RC522 (la 30 s, sau la 5 s dacă e în eroare), monitorizarea Wi‑Fi-ului (la 1 s, cu reconectare la 15 s în modul STA), serverul web și consola serială. Toate folosesc `millis()`, nu `delay()`.

### 2.5 Mașina de stări a încuietorii (Arduino)

```mermaid
stateDiagram-v2
  [*] --> PORNIRE
  PORNIRE --> FARA_LEGATURA : ecran PORNIRE, test LED-uri 1 s, trimite READY
  FARA_LEGATURA --> BLOCAT : primul cadru valid de la ESP32
  BLOCAT --> FARA_LEGATURA : niciun cadru valid 6 s
  BLOCAT --> DESCHIS : GRANT / ACK, ecran PERMIS, bip
  BLOCAT --> REFUZAT : DENY / ACK, 3 bipuri
  REFUZAT --> BLOCAT : după 1,5 s
  REFUZAT --> DESCHIS : GRANT
  DESCHIS --> DESCHIS : GRANT nou / temporizarea repornește
  DESCHIS --> DESCHIS : DENY / doar 3 bipuri scurte
  DESCHIS --> BLOCAT : timp expirat / trimite DONE, apoi ecran BLOCAT
```

Un cadru valid primit în `FARA_LEGATURA` mută mai întâi placa în `BLOCAT`. Dacă cadrul este `GRANT` sau `DENY`, comanda este executată imediat din `BLOCAT`. Pierderea legăturii nu se verifică în `DESCHIS`: ușa se închide oricum când expiră timpul, așa că rămâne fail-secure.

**Semnalizare:**

| Stare | LED verde | LED roșu | Buzzer | Ecran OLED (text mare / text mic) |
|---|---|---|---|---|
| `PORNIRE` | aprins 1 s | aprins 1 s | – | `PORNIRE` / „Se asteapta ESP32” |
| `FARA_LEGATURA` | stins | stins (clipește LED-ul „L” de pe placă, 1 Hz) | – | `PORNIRE` până la prima legătură, apoi `EROARE` / „Fara legatura cu ESP32” |
| `BLOCAT` (repaus) | stins | stins | – | `BLOCAT` / „Apropiati cardul” |
| `DESCHIS` | aprins | stins | 1 bip 150 ms | `PERMIS` / „Usa deschisa” + secundele rămase (3, 2, 1) |
| `REFUZAT` | stins | aprins 1,5 s | 3 bipuri 150 ms | `RESPINS` / „Acces refuzat” |

Pe ecran nu apar diacritice: fontul bibliotecii are doar caractere ASCII. Ecranul nu știe *de ce* a fost refuzat un card (card necunoscut sau card fără acces); motivul apare în jurnal și pe pagina web.

Culorile apar doar ca răspuns la un card: în repaus ambele LED-uri sunt stinse. Buzzerul sună doar când se apropie un card (sau la comenzile de test `d` / `r`). Testul de 1 s de la pornire arată că LED-urile sunt legate corect.

**Comanda ecranului.** Ecranul OLED de 0,96″ (128 × 64 de puncte, controler SSD1306) e legat la magistrala I²C a Uno: A4 = SDA, A5 = SCL. Partea U8x8 a bibliotecii U8g2 scrie text direct în memoria ecranului, în 16 coloane × 8 rânduri de caractere de 8 × 8 puncte, fără o copie a imaginii în RAM. Textul mare (`PERMIS`, `RESPINS`) are caractere dublate, de 16 × 16 puncte. Câteva detalii, verificate în sursa U8g2 2.36.19, în nucleul AVR 1.8.8 și în simularea pe PC:

- la pornire, Uno măsoară întâi tensiunea pe SDA și SCL, înainte să pornească pull-up-urile interne. Un ecran alimentat le ține la 3,3–5 V prin rezistențele lui; dacă stau jos, Uno scrie că ecranul pare nealimentat. Apoi trimite 9 impulsuri de ceas și un STOP (*bus clear*), ca să elibereze un ecran rămas la mijlocul unui transfer după un reset. La final caută ecranul la adresele 0x3C și 0x3D. Dacă nu-l găsește, scrie asta în Serial Monitor și merge mai departe fără ecran;
- ecranul se redesenează doar când se schimbă starea. Cât ușa e deschisă, se rescriu doar cifrele secundelor. Un ecran întreg înseamnă ~1,5 KB pe I²C la 400 kHz, adică câteva zeci de ms. În simulare, cel mai lung `loop()` a fost de ~62 ms, mult sub timeout-ul de 300 ms al confirmării;
- `ACK`-ul pleacă înainte de executarea comenzii, iar `DONE` înainte de redesenare. Octeții primiți cât se desenează așteaptă în bufferul `SoftwareSerial`, de 64 de octeți. Un cadru are ~20 de octeți;
- biblioteca `Wire` din nucleul AVR nu are implicit timeout, deci un fir SDA/SCL atins de masă ar bloca Uno pentru totdeauna. Firmware-ul pune un timeout de 25 ms (`Wire.setWireTimeout`). La prima expirare renunță la ecran, iar accesul, LED-urile și buzzerul merg mai departe.

### 2.6 Decizii de proiectare (și de ce)

| Decizie | Alternativa respinsă | Motiv |
|---|---|---|
| Verificarea cardului **pe ESP32**, lista în flash | verificare pe server sau în cloud | accesul funcționează fără rețea (cerința F9); nu există dependențe externe |
| **UART cu text ASCII** și sumă de control XOR | protocol binar; I²C între plăci | se poate citi în Serial Monitor și depana ușor; I²C ar fi cerut tot adaptor de nivel și un rol master/slave mai rigid |
| **9600 baud** | 115200 baud | `SoftwareSerial` pe Uno este fiabil la viteze mici; cadrele au ~20 de octeți, adică ~21 ms, mult sub timeout-ul de 300 ms |
| `SoftwareSerial` pe **D2/D3** | `Serial` hardware pe D0/D1 | D0/D1 sunt legați la convertorul USB al plăcii; așa încărcarea programului și Serial Monitor funcționează fără să deconectăm ESP32 |
| **Stop-and-wait** (o singură comandă neconfirmată) | fereastră glisantă | este suficient pentru un eveniment la câteva secunde și e simplu de explicat |
| SEQ inițial **aleator** pe ESP32 | SEQ de la 1 | dacă repornește doar ESP32, prima comandă nouă nu este confundată de Arduino cu o retransmisie |
| **Fail-secure** | fail-safe | într-o machetă de control al accesului, „blocat” este starea sigură implicită |
| Jurnal **CSV în LittleFS** + contor în **NVS** | card SD, EEPROM extern, bază de date | nu cere componente suplimentare; LittleFS rezistă la căderi de tensiune |
| Mod Wi‑Fi **AP** implicit | doar STA | merge oriunde, inclusiv la facultate, unde rețeaua este de obicei WPA2-Enterprise |
| **Pull-up-ul intern pe D2 dezactivat** după `legatura.begin()` | lăsat activ (comportamentul implicit al `SoftwareSerial`) | constructorul `SoftwareSerial` activează pull-up-ul (20–50 kΩ spre 5 V) pe RX. Pinul e legat la GPIO17 al ESP32, care nu tolerează 5 V; când ESP32 e în reset sau oprit, pull-up-ul i-ar ridica pinul spre 5 V |
| **Ecran OLED pe Uno**, cu partea U8x8 a bibliotecii U8g2 (doar text) | ecran pe ESP32; U8g2 sau Adafruit SSD1306 cu imagine în RAM | Uno rămâne placa care semnalizează (LED-uri, buzzer, ecran), iar protocolul UART nu se schimbă. Pe ESP32, GPIO22 (SCL-ul implicit) e deja RST-ul cititorului. O copie a imaginii ar ocupa 1 KB din cei 2 KB de RAM ai Uno |
| **`ACK` și `DONE` înainte de redesenarea ecranului**; redesenare doar la schimbarea stării | desen la fiecare `loop()` | o redesenare completă trimite ~1,5 KB pe I²C (câteva zeci de ms), timp în care Uno nu citește UART-ul. Confirmarea pleacă înainte, iar octeții primiți între timp așteaptă în bufferul `SoftwareSerial` (64 de octeți) |
| Memoria de duplicate a lui Arduino se golește la `PING` | memorie permanentă a ultimului SEQ | ESP32 trimite `PING` doar când nu are nicio comandă neconfirmată, deci după `PING` nu mai poate sosi o retransmisie veche. Așa, o comandă nouă nu poate fi luată drept duplicat (de exemplu după ce contorul SEQ se reia) |

### 2.7 Stocarea jurnalului pe ESP32

Cea mai simplă stocare locală persistentă, fără componente suplimentare:

- **LittleFS**, pe partiția `spiffs` din memoria flash SPI de 4 MB a modulului. Fișierul `/jurnal.csv` primește o linie la fiecare eveniment. Când depășește 32 KB, devine `/jurnal_vechi.csv`, iar fișierul vechi anterior se șterge. Asta înseamnă aproximativ 1.000 de evenimente păstrate (o linie are ~65 de octeți).
- **NVS** (biblioteca `Preferences`) pentru contorul de porniri: o singură valoare cheie–valoare.
- În **RAM** stau ultimele 40 de linii, pentru pagina web. La pornire se reîncarcă din fișiere.

**Limitări:**

1. **Uzura memoriei flash.** Fiecare sector suportă un număr limitat de ștergeri: fișa ESP32-WROOM-32E (v2.1, tabelul *Flash Specifications*) garantează **minimum 100.000 de cicluri** de scriere/ștergere și **20 de ani** de retenție. Pentru alte module, verificați fișa lor. LittleFS distribuie scrierile (*wear leveling*), iar la câteva sute de evenimente pe zi uzura e neglijabilă. Pentru mii de evenimente pe oră nu este o soluție potrivită.
2. **Pierderea ultimului eveniment.** Dacă alimentarea cade chiar în timpul scrierii, linia curentă se poate pierde. LittleFS păstrează însă sistemul de fișiere consistent: nu se corupe restul jurnalului (documentația LittleFS: *power-loss resilience*; modificările se confirmă la `close()`, pe care codul îl apelează după fiecare linie).
3. **Scrierea poate bloca bucla.** Ștergerea unui sector de 4 KB durează tipic 70 ms, maximum 500 ms (aceeași fișă). Protocolul tolerează asta, pentru că octeții UART așteaptă în buffer.
4. **Capacitate limitată și rotație.** Evenimentele mai vechi de ~2 × 32 KB se pierd. Dimensiunea se poate mări din `JURNAL_DIMENSIUNE_MAX`. Partiția `spiffs` are 1,375 MiB în schema implicită „Default 4MB with spiffs” (`tools/partitions/default.csv` din nucleul 3.3.13).
5. **Ora poate lipsi.** Fără NTP sau browser, ora este `-`, iar ordinea evenimentelor se reconstituie din perechea (număr de pornire, secunde de la pornire).
6. **Reîncărcarea programului nu șterge jurnalul**, pentru că partiția `spiffs` nu este rescrisă la upload. Opțiunea *Tools → Erase All Flash Before Sketch Upload → Enabled* îl șterge însă, împreună cu contorul de porniri.
7. **Jurnalul nu e protejat la manipulare.** Cine are acces la pagină îl poate șterge (ștergerea însăși se jurnalizează), iar cine are acces fizic poate rescrie memoria flash.

---

## 3. Lista de componente

### 3.1 Obligatorii

| # | Componentă | Cant. | Specificații / observații | De ce este necesară |
|---|---|---|---|---|
| 1 | **ESP32 DevKit** (ESP32-WROOM-32 / 32E: ESP32-DevKitC V4 sau DOIT DevKit V1, 30 sau 38 de pini) | 1 | 3,3 V logic, regulator 3,3 V pe placă, USB-serial CP2102 sau CH340 | citire RFID, decizie, Wi‑Fi, jurnal |
| 2 | **Arduino Uno R3** (original sau clonă cu ATmega328P) | 1 | 5 V logic | ecran, LED-uri, buzzer |
| 3 | **Modul RC522** (MFRC522, 13,56 MHz) cu card și breloc incluse | 1 | alimentare **3,3 V** (fișa NXP: 2,5–3,6 V; pinii suportă cel mult VDD + 0,5 V, deci **nu** 5 V); consum tipic ~75 mA, dintre care 60 mA driverul de antenă (maximum 100 mA); pinii trebuie lipiți | cititorul RFID |
| 4 | Carduri/brelocuri ISO 14443A suplimentare (MIFARE Classic 1K sau NTAG) | 2–3 | – | test cu carduri autorizate și neautorizate |
| 5 | **Ecran OLED 0,96″ I²C** (128 × 64 de puncte, controler SSD1306, 4 pini: GND, VCC, SCL, SDA) | 1 | majoritatea modulelor au pe spate un regulator de 3,3 V și acceptă VCC = 3,3–5 V (verificați pe modulul vostru); adresa 0x3C sau 0x3D; **[Presupunere]** consum de ordinul a 10–20 mA | arată starea ușii simulate |
| 6 | LED verde + LED roșu, 5 mm | 1 + 1 | – | semnalizare |
| 7 | Rezistențe 220 Ω (sau 330 Ω) | 2 | limitează curentul prin LED la ~10–14 mA | protejează LED-ul și pinul |
| 8 | Rezistențe pentru legătura UART: **2 × 1 kΩ și 1 × 2 kΩ** (2 kΩ se poate înlocui cu 2 × 1 kΩ în serie; alternativă pentru divizor: 1,8 kΩ + 3,3 kΩ) | 3 | un 1 kΩ + 2 kΩ formează divizorul; al doilea 1 kΩ stă în serie pe linia ESP32 TX → D2 | divizorul coboară TX-ul de 5 V al Arduino la ~3,33 V pentru RX-ul ESP32; rezistența serie limitează curentul dacă una dintre plăci e nealimentată sau D2 ajunge din greșeală ieșire |
| 9 | **Buzzer activ 5 V** (recomandat ca modul, cu tranzistor) sau buzzer pasiv | 1 | direct pe pin doar dacă fișa lui indică **≤ 20 mA**. Fișa ATmega328P garantează nivelurile până la 20 mA (condiția de test), cu maximum absolut 40 mA. Altfel, tranzistor NPN (§3.2) | semnalizare sonoră |
| 10 | Breadboard + fire dupont (tată–tată, tată–mamă) | 1 + ~30 | – | montaj fără lipire (cu excepția pinilor RC522) |
| 11 | Cabluri USB (USB-B pentru Uno; micro-USB sau USB-C pentru ESP32, **cu fire de date**) | 2 | – | alimentare, programare, depanare |

### 3.2 Opționale

| Componentă | Când merită | De ce |
|---|---|---|
| Convertor de nivel bidirecțional cu BSS138 (4 canale) | dacă linia ESP32 → Arduino dă erori sau vreți marjă garantată | înlocuiește divizorul și rezistența serie, ridicând semnalul 3,3 V → 5 V; vezi [conexiuni.md §4](conexiuni.md#4-nivelurile-de-tensiune-33-v-și-5-v) |
| Tranzistor NPN (BC547 / 2N2222) + 1 kΩ (+ diodă 1N4148 pentru buzzere electromagnetice) | dacă buzzerul consumă > 20 mA | ATmega328P permite maximum absolut 40 mA pe pin, iar 20 mA este condiția de test din fișă |
| Multimetru | foarte recomandat | verificați 3,3 V, 5 V, divizorul și continuitatea maselor înainte de prima pornire |
| Carcasă sau machetă de ușă (carton, placaj, piese printate 3D) | pentru prezentare | ecranul și LED-urile se pot monta pe „ușă” |

### 3.3 Ce **nu** este necesar (și de ce)

Tastatura, un afișaj mai mare (LCD sau grafic), cardul SD, modulul RTC, releul și yala electromagnetică, serverul extern și cloud-ul nu sunt necesare. Specificația nu le cere, iar fiecare adaugă cablaj, cod și puncte de defectare. Jurnalul încape în memoria flash internă, ora se ia prin NTP sau din browser, iar pagina web arată detaliile (numele cardului, motivul refuzului) pe care ecranul mic nu le are.

---

## 4. Protocolul UART

### 4.1 Nivelul fizic

| Parametru | Valoare |
|---|---|
| Viteză / format | **9600 baud, 8N1** (8 biți de date, fără paritate, 1 bit de stop) |
| ESP32 | UART2 (`Serial2`), RX = GPIO16, TX = GPIO17, dați **explicit** la `begin()`: în nucleul 3.3.x, pinii impliciți ai `Serial2` pe ESP32 sunt GPIO4 și GPIO25 |
| Arduino Uno | `SoftwareSerial`, RX = D2 (pull-up intern dezactivat în `setup()`), TX = D3 |
| Niveluri | ESP32 TX 3,3 V → 1 kΩ → D2; D3 5 V → divizor 1 kΩ / 2 kΩ → GPIO16 (vezi [conexiuni.md](conexiuni.md)) |
| Durata unui cadru | ~1,04 ms/octet → ~20 ms pentru un cadru de 20 de octeți |

### 4.2 Formatul cadrului

```
$<TIP>,<SEQ>[,<PARAM>]*<CS>\n
```

| Câmp | Descriere |
|---|---|
| `$` | începutul cadrului; la orice `$`, receptorul își golește bufferul (resincronizare) |
| `TIP` | numele mesajului, cu majuscule |
| `SEQ` | număr de secvență zecimal, 1–65535 (0 este rezervat pentru `READY` și pentru `NAK` la cadre ilizibile) |
| `PARAM` | doar la `GRANT` (durata în ms, 500–10000) și la `NAK` (codul de eroare) |
| `*CS` | **XOR** pe toți octeții dintre `$` și `*` (exclusiv), scris cu 2 cifre hexazecimale majuscule |
| `\n` | sfârșitul cadrului (`\r` este ignorat); lungimea maximă fără `\n` este de 40 de caractere |

**Calculul sumei de control, de exemplu pentru `$ACK,17*63`:** `'A'(0x41) ^ 'C'(0x43) ^ 'K'(0x4B) ^ ','(0x2C) ^ '1'(0x31) ^ '7'(0x37) = 0x63`.

### 4.3 Mesajele

| Sens | Mesaj | Exemplu complet | Semnificație | Răspuns așteptat |
|---|---|---|---|---|
| ESP32 → Arduino | `GRANT` | `$GRANT,17,3000*4B` | deschide 3000 ms | `ACK,17` |
| ESP32 → Arduino | `DENY` | `$DENY,19*32` | semnalizează refuzul | `ACK,19` |
| ESP32 → Arduino | `PING` | `$PING,18*35` | heartbeat: trimis după 2 s în care ESP32 nu a transmis nimic | `ACK,18` |
| Arduino → ESP32 | `ACK` | `$ACK,17*63` | comanda SEQ a fost acceptată | – |
| Arduino → ESP32 | `NAK` | `$NAK,0,E1*00` | cadrul a fost respins, cu un cod | ESP32 retransmite |
| Arduino → ESP32 | `READY` | `$READY,0*57` | Arduino tocmai a pornit | – (informativ) |
| Arduino → ESP32 | `DONE` | `$DONE,17*2A` | ușa s-a blocat la loc după `GRANT` 17 | – (informativ) |

Exemplele au sumele de control calculate și verificate de testele automate din `firmware/test_protocol_pc`.

### 4.4 Confirmări, retransmisii și duplicate

- **Stop-and-wait:** ESP32 trimite o comandă și așteaptă `ACK` cu **același SEQ** cel mult **300 ms**. Fără răspuns, retransmite **același cadru** (același SEQ). Sunt cel mult **3 încercări**: una normală și două retransmisii.
- La `NAK` (cu SEQ-ul comenzii sau cu SEQ 0), ESP32 retransmite **imediat**, fără să aștepte timeout-ul. Retransmisia intră în cele 3 încercări.
- **Duplicate:** Arduino reține ultimul (TIP, SEQ) executat. Dacă `ACK`-ul s-a pierdut și ESP32 retransmite, Arduino răspunde din nou cu `ACK`, dar **nu execută a doua oară** (în Serial Monitor apare `(retransmisie - deja executata)`).
- **Memoria de duplicate se golește la `PING`.** ESP32 trimite `PING` doar când nu are nicio comandă neconfirmată, iar pe un fir UART octeții sosesc în ordine. După un `PING` nu mai poate veni deci o retransmisie a comenzii anterioare. Astfel, o comandă nouă nu poate fi confundată cu un duplicat, de exemplu după ce contorul SEQ trece de 65535 și se reia de la 1.
- Un `ACK` cu alt SEQ decât cel așteptat (răspuns întârziat) este ignorat.
- Comenzile reale au prioritate: dacă un `PING` așteaptă răspuns când apare un card, `PING`-ul este abandonat.
- **ESP32 nu trimite `NAK`.** Mesajele Arduino → ESP32 sunt fie răspunsuri (iar comanda se recuperează prin retransmisie), fie informative (`READY`, `DONE`), a căror pierdere nu afectează siguranța. Cadrele invalide primite sunt doar numărate și afișate.

### 4.5 Tratarea comenzilor invalide (pe Arduino)

| Situație | Cod | Răspuns Arduino | Efect |
|---|---|---|---|
| Sumă de control greșită | `E1` | `$NAK,0,E1*00` | nimic nu se execută; SEQ = 0, pentru că nu ne putem baza pe conținut |
| Lipsește `$` sau `*`, câmpuri lipsă sau în plus, SEQ nenumeric, linie > 40 de caractere | `E2` | `$NAK,0,E2*03` | nimic nu se execută |
| Tip necunoscut (`$OPEN,7*0F`) sau nepermis în acest sens (de ex. `ACK` trimis spre Arduino) | `E3` | `$NAK,7,E3*05` | nimic nu se execută; SEQ se întoarce, pentru că a putut fi citit |
| Parametru în afara domeniului (`$GRANT,8,200*44`: durata < 500 ms), SEQ 0 la o comandă | `E4` | `$NAK,8,E4*0D` | nimic nu se execută |
| Zgomot fără `$` (de ex. la conectarea unui fir) | `E2` | `NAK` | ignorat; următorul `$` resincronizează |

Arduino **nu execută niciodată** o comandă dintr-un cadru invalid. Durata din `GRANT` este limitată la 500–10000 ms, așa că nici un cadru valid nu poate ține ușa deschisă indefinit.

### 4.6 Ce se întâmplă dacă o placă nu răspunde

| Situație | Detecție | Reacția ESP32 | Reacția Arduino |
|---|---|---|---|
| **Arduino nu răspunde** (oprit, fir RX/TX desprins, masă lipsă) | 3 `PING`-uri consecutive fără `ACK` (~4–7 s; 6,1 s în simulare) sau o comandă fără `ACK` după 3 încercări (0,9 s în simulare) | jurnal `LEGATURA_PIERDUTA`; pagina arată „NU RĂSPUNDE”; un card autorizat produce `ACCES_ESUAT` („ușa rămâne blocată”); `PING` continuă la 2 s | – |
| **ESP32 nu răspunde** (oprit, blocat, fir desprins) | niciun cadru valid timp de 6 s, în starea `BLOCAT` | – | trece în `FARA_LEGATURA`: ușa rămâne blocată, ecranul arată `EROARE` / „Fara legatura cu ESP32”, clipește LED-ul „L” de pe placă; nu se poate deschide decât cu comanda locală de test `d` din USB |
| **Revenirea legăturii** | primul cadru valid | jurnal `LEGATURA_OK` | trece în `BLOCAT` |
| **Arduino repornește** | primește `READY` | jurnal `ARDUINO_PORNIT` | pornește cu ușa blocată; ecranul arată `PORNIRE` până la primul cadru |
| **ESP32 repornește** | – | jurnal `PORNIRE` (nr. + 1); SEQ inițial aleator | dacă pauza depășește 6 s: `FARA_LEGATURA`, apoi `BLOCAT` la primul `PING` (care îi golește și memoria de duplicate) |

Comportamentul din acest tabel și din §4.4 (confirmare, `ACK` pierdut, cadru corupt, fir tăiat în fiecare sens, golirea memoriei de duplicate, ritmul `PING`) e verificat prin **simularea pe PC** din `firmware/test_protocol_pc/test_simulare.cpp`. Simularea rulează codul real al ambelor părți; pe hardware trebuie confirmat cu planul de testare.

### 4.7 Diagrame de secvență pentru cazurile de eroare

```mermaid
sequenceDiagram
  participant E as ESP32
  participant A as Arduino
  Note over E,A: a) ACK pierdut, retransmisie, fără dublă execuție
  E->>A: $GRANT,40,3000*49
  A--xE: $ACK,40*61 (pierdut)
  A->>A: execută deschiderea
  Note over E: 300 ms fără ACK
  E->>A: $GRANT,40,3000*49 (retransmisie 1)
  A->>E: $ACK,40*61
  Note over A: SEQ 40 deja executat, nu redeschide

  Note over E,A: b) cadru corupt, NAK
  E->>A: $GRANT,41,3000*?? (bit alterat)
  A->>E: $NAK,0,E1*00
  E->>A: $GRANT,41,3000*48 (retransmisie imediată)
  A->>E: $ACK,41*60

  Note over E,A: c) Arduino nu răspunde
  E-xA: $GRANT,42,3000*4B
  E-xA: retransmisie 1 (după 300 ms)
  E-xA: retransmisie 2 (după 600 ms)
  Note over E: după 900 ms: ACCES_ESUAT + LEGATURA_PIERDUTA, ușa rămâne blocată
```
