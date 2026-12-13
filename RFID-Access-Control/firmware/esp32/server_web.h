/*
 * server_web.h - interfata web de monitorizare (server HTTP pe portul 80)
 *
 * Rute (toate cer autentificare HTTP Basic, vezi config.h):
 *   GET  /                    pagina de monitorizare
 *   GET  /api/stare           starea sistemului (JSON)
 *   GET  /api/jurnal          ultimele evenimente (text, o linie per eveniment)
 *   GET  /jurnal.csv          descarcare jurnal complet din flash
 *   GET  /jurnal_vechi.csv    descarcare jurnal rotit
 *   POST /api/sterge-jurnal   sterge jurnalul
 *   POST /api/ora             seteaza ora din browser (epoch=<secunde>), doar daca ceasul nu e setat
 *   GET  /api/carduri         lista cardurilor + ultimul card refuzat (JSON)
 *   POST /api/carduri/adauga  uid=<UID>&nume=<nume>   card nou cu acces (sau da acces unuia existent)
 *   POST /api/carduri/acces   uid=<UID>&acces=1|0     da sau ia accesul
 *   POST /api/carduri/sterge  uid=<UID>               scoate cardul din lista
 *
 * Rutele POST cer si antetul "X-Cerere: 1", pus de pagina (protectie CSRF).
 */
#ifndef SERVER_WEB_H
#define SERVER_WEB_H

void webInit();
void webActualizeaza();

#endif  // SERVER_WEB_H
