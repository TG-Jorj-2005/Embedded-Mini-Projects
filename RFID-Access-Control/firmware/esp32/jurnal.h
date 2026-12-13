/*
 * jurnal.h - jurnalul evenimentelor
 *
 * - ultimele JURNAL_LINII_RAM evenimente stau in RAM (pagina web, consola);
 * - toate evenimentele se adauga in fisierul /jurnal.csv din memoria flash
 *   (sistemul de fisiere LittleFS), deci se pastreaza dupa repornire;
 * - numarul de porniri se pastreaza in NVS (biblioteca Preferences).
 *
 * Format linie (CSV cu ';'):  pornire;secunde;data_ora;eveniment;uid;detalii
 */
#ifndef JURNAL_H
#define JURNAL_H

#include <Arduino.h>

#define JURNAL_CALE        "/jurnal.csv"
#define JURNAL_CALE_VECHI  "/jurnal_vechi.csv"

void jurnalInit();
void jurnalAdauga(const char* eveniment, const char* uid, const char* detalii);
void jurnalSterge();
void jurnalTextRecent(String& rezultat);  // ultimele linii, cea mai veche prima
void jurnalAfiseaza(Print& iesire);

bool     jurnalFlashDisponibil();
size_t   jurnalFlashFolosit();
size_t   jurnalFlashTotal();
uint32_t jurnalNumarPornire();

bool jurnalOraValida();
void jurnalOraCurenta(char* buf, size_t cap);  // "AAAA-LL-ZZ hh:mm:ss" sau "-"

#endif  // JURNAL_H
