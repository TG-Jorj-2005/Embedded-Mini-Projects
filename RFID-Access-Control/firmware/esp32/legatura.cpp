/*
 * legatura.cpp - implementarea legaturii UART ESP32 -> Arduino
 */
#include "legatura.h"
#include "config.h"

void LegaturaArduino::begin(HardwareSerial& port, int8_t pinRx, int8_t pinTx,
                            CallbackLegatura cb) {
  _port = &port;
  _cb = cb;
  _port->begin(PROTO_BAUD, SERIAL_8N1, pinRx, pinTx);
  // SEQ de pornire aleator: dupa o repornire a ESP32, Arduino (care poate sa nu fi
  // repornit) nu va confunda prima comanda noua cu o retransmisie a ultimei comenzi vechi.
  _seq = (uint16_t)random(1, 30001);
  _tUltimPing = millis();
}

uint16_t LegaturaArduino::urmatorulSeq() {
  if (++_seq == 0) _seq = 1;  // 0 este rezervat
  return _seq;
}

bool LegaturaArduino::trimiteComanda(TipMesaj tip, uint16_t durataMs) {
  if (tip != TIP_GRANT && tip != TIP_DENY) return false;
  if (ocupat()) return false;
  // Un PING in asteptare este abandonat: comanda reala are prioritate.
  _asteptare = {true, tip, urmatorulSeq(), durataMs, 0, 0};
  transmite();
  return true;
}

void LegaturaArduino::trimiteBrut(const char* text) {
  _port->print(text);
  _port->print('\n');
  Serial.printf("[UART] -> (brut) %s\n", text);
}

void LegaturaArduino::transmite() {
  char extra[8] = "";
  if (_asteptare.tip == TIP_GRANT) snprintf(extra, sizeof(extra), "%u", _asteptare.valoare);

  char buf[PROTO_LUNGIME_MAX + 2];
  size_t n = protoConstruieste(buf, sizeof(buf), _asteptare.tip, _asteptare.seq, extra);
  if (n == 0) {  // nu se poate intampla cu parametrii din config.h, dar nu blocam sistemul
    _asteptare.activ = false;
    return;
  }
  _port->write((const uint8_t*)buf, n);
  _asteptare.incercari++;
  _asteptare.tTrimis = millis();
  // Heartbeat-ul se masoara de la ULTIMA transmisie (orice cadru), nu de la ultimul PING:
  // PING apare doar dupa INTERVAL_PING_MS de liniste. Astfel nu soseste un PING exact
  // cand Arduino tocmai executa un GRANT (si isi redeseneaza ecranul, cateva zeci de ms).
  _tUltimPing = _asteptare.tTrimis;
  _stat.cadreTrimise++;
  if (_asteptare.incercari > 1) _stat.retransmisii++;

  if (_asteptare.tip != TIP_PING || AFISEAZA_PING) {
    Serial.printf("[UART] -> %s", buf);  // buf se termina cu '\n'
    if (_asteptare.incercari > 1) {
      Serial.printf("[UART]    (retransmisia %u)\n", (unsigned)(_asteptare.incercari - 1));
    }
  }
}

void LegaturaArduino::actualizeaza() {
  // 1. Receptie
  while (_port->available()) {
    RezultatCitire r = _cititor.adauga((char)_port->read());
    if (r == CITIRE_LINIE) {
      proceseaza(_cititor.linie());
    } else if (r == CITIRE_PREA_LUNGA) {
      _stat.cadreInvalide++;
      Serial.println("[UART] <- linie prea lunga, ignorata");
    }
  }

  // millis() se citeste proaspat la fiecare comparatie: momentele tTrimis/_tUltimPing pot
  // fi setate chiar mai sus (retransmisie la NAK), iar "acum - t" fara semn ar deveni urias.

  // 2. Timeout pentru comanda in asteptare
  if (_asteptare.activ && millis() - _asteptare.tTrimis >= TIMEOUT_ACK_MS) {
    if (_asteptare.tip == TIP_PING) {
      _asteptare.activ = false;
      _stat.pingRatate++;
      if (++_pingRatateConsecutiv >= PING_RATATE_MAX) declaraPierduta();
    } else {
      reincearcaSauEsueaza();
    }
  }

  // 3. Heartbeat: PING doar cand nu asteptam nimic altceva si nu am transmis nimic
  //    de INTERVAL_PING_MS (transmite() actualizeaza _tUltimPing)
  if (!_asteptare.activ && millis() - _tUltimPing >= INTERVAL_PING_MS) {
    _asteptare = {true, TIP_PING, urmatorulSeq(), 0, 0, 0};
    transmite();
  }
}

void LegaturaArduino::reincearcaSauEsueaza() {
  if (_asteptare.incercari < NR_MAX_INCERCARI) {
    transmite();
    return;
  }
  TipMesaj tip = _asteptare.tip;
  uint16_t seq = _asteptare.seq;
  _asteptare.activ = false;
  _stat.comenziEsuate++;
  Serial.printf("[UART] %s,%u NECONFIRMAT dupa %u incercari\n", protoNumeTip(tip), (unsigned)seq,
                (unsigned)NR_MAX_INCERCARI);
  declaraPierduta();
  anunta(EV_COMANDA_ESUATA, tip, seq);
}

void LegaturaArduino::semnDeViata() {
  _pingRatateConsecutiv = 0;
  if (!_conectat) {
    _conectat = true;
    anunta(EV_LEGATURA_OK, TIP_NECUNOSCUT, 0);
  }
}

void LegaturaArduino::declaraPierduta() {
  if (_conectat) {
    _conectat = false;
    anunta(EV_LEGATURA_PIERDUTA, TIP_NECUNOSCUT, 0);
  }
}

void LegaturaArduino::proceseaza(const char* linie) {
  Mesaj m;
  RezultatDecodare r = protoDecodeaza(linie, m);
  if (r != REZ_OK) {
    // ESP32 nu raspunde cu NAK: mesajele Arduino -> ESP32 sunt fie raspunsuri
    // (ACK/NAK, recuperate prin retransmisia comenzii), fie informative (READY/DONE).
    _stat.cadreInvalide++;
    Serial.printf("[UART] <- cadru invalid (%s): %s\n", protoCodEroare(r), linie);
    return;
  }

  bool ePing = (m.tip == TIP_ACK && _asteptare.activ && _asteptare.tip == TIP_PING);
  if (!ePing || AFISEAZA_PING) Serial.printf("[UART] <- %s\n", linie);

  switch (m.tip) {
    case TIP_ACK:
      semnDeViata();
      if (_asteptare.activ && m.seq == _asteptare.seq) {
        TipMesaj tip = _asteptare.tip;
        _asteptare.activ = false;
        if (tip != TIP_PING) anunta(EV_COMANDA_CONFIRMATA, tip, m.seq);
      }
      // ACK cu alt SEQ = raspuns intarziat la o comanda deja rezolvata: ignorat
      break;

    case TIP_NAK:
      semnDeViata();  // Arduino raspunde, deci e viu
      _stat.nakPrimite++;
      if (_asteptare.activ && (m.seq == _asteptare.seq || m.seq == 0)) {
        if (_asteptare.tip == TIP_PING) {
          _asteptare.activ = false;
        } else {
          reincearcaSauEsueaza();  // retransmitem imediat, fara sa asteptam timeout-ul
        }
      }
      break;

    case TIP_READY:
      semnDeViata();
      anunta(EV_ARDUINO_PORNIT, m.tip, m.seq);
      break;

    case TIP_DONE:
      semnDeViata();
      anunta(EV_USA_BLOCATA, m.tip, m.seq);
      break;

    default:
      // GRANT/DENY/PING nu au voie sa vina de la Arduino
      _stat.cadreInvalide++;
      Serial.printf("[UART] <- mesaj nepermis in sensul Arduino -> ESP32: %s\n", linie);
      break;
  }
}
