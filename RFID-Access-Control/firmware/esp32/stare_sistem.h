/*
 * stare_sistem.h - informatii de stare afisate pe pagina web si in consola
 */
#ifndef STARE_SISTEM_H
#define STARE_SISTEM_H

#include <stdint.h>

struct StareSistem {
  bool     rc522Ok = false;
  uint8_t  rc522Versiune = 0;   // registrul VersionReg al MFRC522
  uint32_t acordate = 0;        // accese acordate si confirmate de Arduino
  uint32_t refuzate = 0;        // carduri necunoscute
  uint32_t esuate = 0;          // card autorizat, dar Arduino nu a confirmat
  char     ultimUid[32] = "-";
  char     ultimRezultat[24] = "-";
  char     ultimRefuzat[32] = "";   // ultimul card refuzat (necunoscut sau fara acces)
  char     motivPornire[20] = "-";
};

extern StareSistem sistem;  // definit in esp32.ino

#endif  // STARE_SISTEM_H
