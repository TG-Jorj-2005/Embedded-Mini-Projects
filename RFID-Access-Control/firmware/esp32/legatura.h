/*
 * legatura.h - legatura UART cu Arduino: transmisie, confirmari (ACK),
 * retransmisii, heartbeat (PING) si detectarea pierderii legaturii.
 *
 * Principiu "stop-and-wait": la un moment dat exista cel mult o comanda
 * neconfirmata. Comenzile GRANT/DENY au prioritate fata de PING.
 */
#ifndef LEGATURA_H
#define LEGATURA_H

#include <Arduino.h>
#include "protocol.h"

enum EvenimentLegatura : uint8_t {
  EV_COMANDA_CONFIRMATA,  // Arduino a trimis ACK pentru GRANT/DENY
  EV_COMANDA_ESUATA,      // NR_MAX_INCERCARI fara ACK (sau NAK repetat)
  EV_ARDUINO_PORNIT,      // am primit READY
  EV_USA_BLOCATA,         // am primit DONE
  EV_LEGATURA_PIERDUTA,
  EV_LEGATURA_OK
};

typedef void (*CallbackLegatura)(EvenimentLegatura ev, TipMesaj tip, uint16_t seq);

struct StatisticiLegatura {
  uint32_t cadreTrimise = 0;
  uint32_t retransmisii = 0;
  uint32_t comenziEsuate = 0;
  uint32_t nakPrimite = 0;
  uint32_t cadreInvalide = 0;
  uint32_t pingRatate = 0;
};

class LegaturaArduino {
 public:
  void begin(HardwareSerial& port, int8_t pinRx, int8_t pinTx, CallbackLegatura cb);
  // GRANT (cu durata) sau DENY. Intoarce false daca o alta comanda asteapta confirmare.
  bool trimiteComanda(TipMesaj tip, uint16_t durataMs);
  // Trimite text brut (pentru testarea tratarii cadrelor invalide din consola).
  void trimiteBrut(const char* text);
  // De apelat cat mai des din loop().
  void actualizeaza();

  bool conectat() const { return _conectat; }
  bool ocupat() const { return _asteptare.activ && _asteptare.tip != TIP_PING; }
  const StatisticiLegatura& statistici() const { return _stat; }

 private:
  struct Asteptare {
    bool activ;
    TipMesaj tip;
    uint16_t seq;
    uint16_t valoare;
    uint8_t incercari;
    unsigned long tTrimis;
  };

  HardwareSerial* _port = nullptr;
  CallbackLegatura _cb = nullptr;
  CititorLinii _cititor;
  Asteptare _asteptare = {false, TIP_NECUNOSCUT, 0, 0, 0, 0};
  uint16_t _seq = 0;
  uint8_t _pingRatateConsecutiv = 0;
  bool _conectat = false;
  unsigned long _tUltimPing = 0;
  StatisticiLegatura _stat;

  uint16_t urmatorulSeq();
  void transmite();
  void proceseaza(const char* linie);
  void reincearcaSauEsueaza();
  void semnDeViata();
  void declaraPierduta();
  void anunta(EvenimentLegatura ev, TipMesaj tip, uint16_t seq) {
    if (_cb) _cb(ev, tip, seq);
  }
};

#endif  // LEGATURA_H
