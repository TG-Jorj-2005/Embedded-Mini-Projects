/*
 * server_web.cpp - server HTTP sincron (biblioteca WebServer din nucleul ESP32)
 */
#include <WiFi.h>
#include <WebServer.h>
#include <LittleFS.h>
#include <sys/time.h>
#include "config.h"
#include "jurnal.h"
#include "legatura.h"
#include "stare_sistem.h"
#include "carduri.h"
#include "pagina_web.h"
#include "server_web.h"

extern LegaturaArduino legatura;  // definit in esp32.ino

static WebServer server(80);

// Antet pus de pagina la fiecare cerere POST. Un site strain nu il poate adauga
// unei cereri catre ESP32 fara acordul CORS al ESP32 (care nu e dat), deci nu poate
// modifica lista de carduri folosind parola memorata de browser (atac CSRF).
static const char* const ANTET_CERERE = "X-Cerere";

static bool autentificat() {
  if (server.authenticate(WEB_UTILIZATOR, WEB_PAROLA)) return true;
  server.requestAuthentication(BASIC_AUTH, "Acces RFID");
  return false;
}

// Pentru rutele care modifica ceva: autentificare + antetul pus de pagina.
static bool autentificatDinPagina() {
  if (!autentificat()) return false;
  if (server.header(ANTET_CERERE) != "1") {
    server.send(403, "text/plain; charset=utf-8", "cerere respinsa (lipseste antetul paginii)");
    return false;
  }
  return true;
}

// Scrie s in JSON ca sir intre ghilimele (numele nu contin '"' sau '\', dar nu ne bazam pe asta).
static void adaugaJsonText(String& out, const char* s) {
  out += '"';
  for (const unsigned char* p = (const unsigned char*)s; *p; p++) {
    if (*p == '"' || *p == '\\') {
      out += '\\';
      out += (char)*p;
    } else if (*p < 0x20) {
      char e[8];
      snprintf(e, sizeof(e), "\\u%04x", *p);
      out += e;
    } else {
      out += (char)*p;
    }
  }
  out += '"';
}

static const char* jsonBool(bool b) { return b ? "true" : "false"; }

static void paginaPrincipala() {
  if (!autentificat()) return;
  server.send(200, "text/html; charset=utf-8", PAGINA_PRINCIPALA);
}

static void apiStare() {
  if (!autentificat()) return;

  char ora[24];
  jurnalOraCurenta(ora, sizeof(ora));

  bool modAp = (MOD_WIFI == MOD_WIFI_AP);
  wifi_mode_t mod = WiFi.getMode();
  bool wifiActiv = modAp ? (mod == WIFI_AP || mod == WIFI_AP_STA)
                         : (WiFi.status() == WL_CONNECTED);
  String ip = modAp ? WiFi.softAPIP().toString() : WiFi.localIP().toString();
  int rssi = (!modAp && wifiActiv) ? WiFi.RSSI() : 0;
  int clienti = (modAp && wifiActiv) ? WiFi.softAPgetStationNum() : 0;
  const StatisticiLegatura& st = legatura.statistici();

  char json[1024];
  snprintf(json, sizeof(json),
           "{\"uptime_s\":%lu,\"pornire\":%lu,\"motiv_pornire\":\"%s\","
           "\"ora\":\"%s\",\"ora_valida\":%s,"
           "\"wifi_mod\":\"%s\",\"wifi_activ\":%s,\"ip\":\"%s\",\"rssi\":%d,\"clienti_ap\":%d,"
           "\"legatura_ok\":%s,\"cadre_trimise\":%lu,\"retransmisii\":%lu,"
           "\"comenzi_esuate\":%lu,\"nak_primite\":%lu,\"cadre_invalide\":%lu,\"ping_ratate\":%lu,"
           "\"rc522_ok\":%s,\"rc522_versiune\":\"0x%02X\","
           "\"acordate\":%lu,\"refuzate\":%lu,\"esuate\":%lu,"
           "\"ultim_uid\":\"%s\",\"ultim_rezultat\":\"%s\",\"carduri_autorizate\":%u,"
           "\"jurnal_flash\":%s,\"flash_folosit\":%u,\"flash_total\":%u}",
           (unsigned long)(millis() / 1000), (unsigned long)jurnalNumarPornire(),
           sistem.motivPornire, ora, jsonBool(jurnalOraValida()),
           modAp ? "AP" : "STA", jsonBool(wifiActiv), ip.c_str(), rssi, clienti,
           jsonBool(legatura.conectat()), (unsigned long)st.cadreTrimise,
           (unsigned long)st.retransmisii, (unsigned long)st.comenziEsuate,
           (unsigned long)st.nakPrimite, (unsigned long)st.cadreInvalide,
           (unsigned long)st.pingRatate, jsonBool(sistem.rc522Ok),
           (unsigned)sistem.rc522Versiune, (unsigned long)sistem.acordate,
           (unsigned long)sistem.refuzate, (unsigned long)sistem.esuate, sistem.ultimUid,
           sistem.ultimRezultat, (unsigned)carduriCuAcces(),
           jsonBool(jurnalFlashDisponibil()), (unsigned)jurnalFlashFolosit(),
           (unsigned)jurnalFlashTotal());

  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", json);
}

static void apiJurnal() {
  if (!autentificat()) return;
  String text;
  jurnalTextRecent(text);
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "text/plain; charset=utf-8", text);
}

static void trimiteFisier(const char* cale, const char* numeDescarcare) {
  if (!autentificat()) return;
  if (!jurnalFlashDisponibil() || !LittleFS.exists(cale)) {
    server.send(404, "text/plain; charset=utf-8", "Fisierul nu exista (inca).");
    return;
  }
  File f = LittleFS.open(cale, "r");
  if (!f) {
    server.send(500, "text/plain; charset=utf-8", "Fisierul nu poate fi deschis.");
    return;
  }
  server.sendHeader("Content-Disposition", String("attachment; filename=") + numeDescarcare);
  server.streamFile(f, "text/csv; charset=utf-8");
  f.close();
}

static void descarcaJurnal() { trimiteFisier(JURNAL_CALE, "jurnal.csv"); }
static void descarcaJurnalVechi() { trimiteFisier(JURNAL_CALE_VECHI, "jurnal_vechi.csv"); }

static void apiStergeJurnal() {
  if (!autentificatDinPagina()) return;
  jurnalSterge();
  jurnalAdauga("JURNAL_STERS", nullptr, "din interfata web");
  server.send(200, "text/plain; charset=utf-8", "ok");
}

static void apiOra() {
  if (!autentificatDinPagina()) return;
  if (!server.hasArg("epoch")) {
    server.send(400, "text/plain; charset=utf-8", "lipseste parametrul epoch");
    return;
  }
  long long epoch = atoll(server.arg("epoch").c_str());
  if (epoch < 1700000000LL || epoch > 4102444800LL) {
    server.send(400, "text/plain; charset=utf-8", "valoare invalida");
    return;
  }
  if (!jurnalOraValida()) {  // NTP are prioritate; browserul doar completeaza lipsa
    struct timeval tv;
    tv.tv_sec = (time_t)epoch;
    tv.tv_usec = 0;
    settimeofday(&tv, nullptr);
    jurnalAdauga("ORA_SETATA", nullptr, "din browser");
  }
  server.send(200, "text/plain; charset=utf-8", "ok");
}

// ============================ CARDURI ============================
static void apiCarduri() {
  if (!autentificat()) return;
  String json;
  json.reserve(160 + carduriNumar() * 110);
  json += "{\"carduri\":[";
  for (size_t i = 0; i < carduriNumar(); i++) {
    const Card* c = carduriLa(i);
    if (i) json += ',';
    json += "{\"uid\":";
    adaugaJsonText(json, c->uid);
    json += ",\"nume\":";
    adaugaJsonText(json, c->nume);
    json += c->acces ? ",\"acces\":true}" : ",\"acces\":false}";
  }
  json += "],\"max\":";
  json += (unsigned)CARDURI_MAX;
  json += ",\"salvat\":";
  json += carduriSalvate() ? "true" : "false";
  // Ultimul card refuzat, doar daca nu e deja in lista (altfel apare in tabel).
  json += ",\"ultim_refuzat\":";
  bool arata = sistem.ultimRefuzat[0] && carduriCauta(sistem.ultimRefuzat) < 0;
  adaugaJsonText(json, arata ? sistem.ultimRefuzat : "");
  json += '}';
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", json);
}

// Raspunsul comun al rutelor care modifica lista.
static void raspundeCard(RezultatCard r) {
  if (r != CARD_OK) {
    server.send(400, "text/plain; charset=utf-8", carduriTextRezultat(r));
  } else if (!carduriSalvate()) {
    server.send(200, "text/plain; charset=utf-8",
                "ok, dar lista NU s-a putut salva in flash (se pierde la repornire)");
  } else {
    server.send(200, "text/plain; charset=utf-8", "ok");
  }
}

// UID-ul din cerere, in forma standard (pentru jurnal). Gol daca e invalid.
static String uidDinCerere() {
  char uid[CARD_LUNGIME_UID];
  if (!carduriNormalizeazaUid(server.arg("uid").c_str(), uid, sizeof(uid))) return String();
  return String(uid);
}

static void apiCardAdauga() {
  if (!autentificatDinPagina()) return;
  String uid = uidDinCerere();
  String nume = server.arg("nume");
  nume.trim();
  if (uid.isEmpty()) return raspundeCard(CARD_UID_INVALID);
  bool exista = carduriCauta(uid.c_str()) >= 0;
  RezultatCard r = carduriAdauga(uid.c_str(), nume.c_str());
  if (r == CARD_OK) {
    jurnalAdauga(exista ? "CARD_ACCES_DAT" : "CARD_ADAUGAT", uid.c_str(),
                 (nume + " (din pagina web)").c_str());
  }
  raspundeCard(r);
}

static void apiCardAcces() {
  if (!autentificatDinPagina()) return;
  String uid = uidDinCerere();
  String acces = server.arg("acces");
  if (uid.isEmpty()) return raspundeCard(CARD_UID_INVALID);
  if (acces != "1" && acces != "0") {
    server.send(400, "text/plain; charset=utf-8", "parametrul acces trebuie sa fie 1 sau 0");
    return;
  }
  RezultatCard r = carduriSeteazaAcces(uid.c_str(), acces == "1");
  if (r == CARD_OK) {
    jurnalAdauga(acces == "1" ? "CARD_ACCES_DAT" : "CARD_ACCES_LUAT", uid.c_str(), "din pagina web");
  }
  raspundeCard(r);
}

static void apiCardSterge() {
  if (!autentificatDinPagina()) return;
  String uid = uidDinCerere();
  if (uid.isEmpty()) return raspundeCard(CARD_UID_INVALID);
  RezultatCard r = carduriSterge(uid.c_str());
  if (r == CARD_OK) jurnalAdauga("CARD_STERS", uid.c_str(), "din pagina web");
  raspundeCard(r);
}

static void negasit() { server.send(404, "text/plain; charset=utf-8", "Pagina inexistenta"); }

void webInit() {
  // WebServer pastreaza doar antetele cerute explicit.
  static const char* antete[] = {ANTET_CERERE};
  server.collectHeaders(antete, 1);
  server.on("/api/carduri", HTTP_GET, apiCarduri);
  server.on("/api/carduri/adauga", HTTP_POST, apiCardAdauga);
  server.on("/api/carduri/acces", HTTP_POST, apiCardAcces);
  server.on("/api/carduri/sterge", HTTP_POST, apiCardSterge);
  server.on("/", HTTP_GET, paginaPrincipala);
  server.on("/api/stare", HTTP_GET, apiStare);
  server.on("/api/jurnal", HTTP_GET, apiJurnal);
  server.on("/jurnal.csv", HTTP_GET, descarcaJurnal);
  server.on("/jurnal_vechi.csv", HTTP_GET, descarcaJurnalVechi);
  server.on("/api/sterge-jurnal", HTTP_POST, apiStergeJurnal);
  server.on("/api/ora", HTTP_POST, apiOra);
  server.onNotFound(negasit);
  server.begin();
  Serial.println("[WEB] Server HTTP pornit pe portul 80");
}

void webActualizeaza() { server.handleClient(); }
