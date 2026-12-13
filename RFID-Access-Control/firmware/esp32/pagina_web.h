/*
 * pagina_web.h - pagina HTML de monitorizare, stocata in memoria flash a ESP32.
 * Pagina nu foloseste resurse de pe Internet (functioneaza si in modul AP).
 * Se actualizeaza singura la 2 secunde prin /api/stare, /api/jurnal si /api/carduri.
 * Sectiunea "Carduri si acces" da sau ia accesul cardurilor (rutele /api/carduri/...).
 */
#ifndef PAGINA_WEB_H
#define PAGINA_WEB_H

static const char PAGINA_PRINCIPALA[] = R"rawliteral(<!DOCTYPE html>
<html lang="ro">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Acces RFID - monitorizare</title>
<style>
  :root { --fundal:#f4f5f7; --card:#fff; --text:#1d2330; --slab:#667085; --ok:#137333;
          --err:#b3261e; --warn:#a15c00; --linie:#e3e6eb; }
  * { box-sizing: border-box; }
  body { margin:0; font-family: system-ui, -apple-system, "Segoe UI", Roboto, sans-serif;
         background:var(--fundal); color:var(--text); }
  header { padding:16px; background:#1d2330; color:#fff; }
  header h1 { margin:0; font-size:1.15rem; }
  header p { margin:4px 0 0; font-size:.85rem; color:#c9ced8; }
  main { max-width:1000px; margin:0 auto; padding:16px; }
  .grila { display:grid; grid-template-columns: repeat(auto-fit, minmax(170px, 1fr)); gap:12px; }
  .card { background:var(--card); border:1px solid var(--linie); border-radius:10px; padding:12px; }
  .eticheta { font-size:.75rem; color:var(--slab); text-transform:uppercase; letter-spacing:.04em; }
  .val { font-size:1.05rem; font-weight:600; margin-top:4px; word-break:break-word; }
  .ok { color:var(--ok); } .err { color:var(--err); } .warn { color:var(--warn); }
  h2 { font-size:1rem; margin:24px 0 8px; }
  .tabel { overflow-x:auto; background:var(--card); border:1px solid var(--linie); border-radius:10px; }
  table { border-collapse:collapse; width:100%; font-size:.85rem; }
  th, td { text-align:left; padding:8px 10px; border-bottom:1px solid var(--linie); white-space:nowrap; }
  td:last-child { white-space:normal; }
  th { background:#fafbfc; color:var(--slab); font-weight:600; }
  .butoane { display:flex; flex-wrap:wrap; gap:8px; margin-top:12px; }
  a.buton, button { font:inherit; font-size:.85rem; padding:8px 12px; border-radius:8px;
         border:1px solid var(--linie); background:var(--card); color:var(--text);
         text-decoration:none; cursor:pointer; }
  button.periculos { border-color:#f1b8b4; color:var(--err); }
  button.bun { border-color:#a8d5b5; color:var(--ok); }
  td button { padding:6px 10px; margin:2px 4px 2px 0; white-space:nowrap; }
  .rand { display:flex; flex-wrap:wrap; align-items:center; gap:12px; margin-top:6px; }
  #refuzat { margin-bottom:12px; border-color:#f1b8b4; }
  #mesajCarduri { margin:8px 0 0; font-size:.85rem; min-height:1.2em; }
  #alerta { background:#fde7e6; color:var(--err); border:1px solid #f1b8b4; padding:10px 12px;
            border-radius:8px; margin-bottom:12px; }
  footer { color:var(--slab); font-size:.75rem; padding:16px; text-align:center; }
</style>
</head>
<body>
<header>
  <h1>Sistem de control al accesului RFID</h1>
  <p>Monitorizare locală prin Wi‑Fi · ESP32 + Arduino Uno · demonstrație didactică</p>
</header>
<main>
  <div id="alerta" hidden>Nu se poate contacta ESP32. Verificați conexiunea Wi‑Fi.</div>

  <div class="grila">
    <div class="card"><div class="eticheta">Ultimul card</div><div class="val" id="ultim">-</div></div>
    <div class="card"><div class="eticheta">Legătura cu Arduino</div><div class="val" id="legatura">-</div></div>
    <div class="card"><div class="eticheta">Cititor RC522</div><div class="val" id="rc522">-</div></div>
    <div class="card"><div class="eticheta">Wi‑Fi</div><div class="val" id="wifi">-</div></div>
    <div class="card"><div class="eticheta">Acordate / refuzate / eșuate</div><div class="val" id="contori">-</div></div>
    <div class="card"><div class="eticheta">Ora sistemului</div><div class="val" id="ora">-</div></div>
    <div class="card"><div class="eticheta">Pornire nr. / funcționare</div><div class="val" id="pornire">-</div></div>
    <div class="card"><div class="eticheta">UART: trimise / retransmise / invalide</div><div class="val" id="uart">-</div></div>
  </div>

  <h2>Carduri și acces</h2>
  <div class="card" id="refuzat" hidden>
    <div class="eticheta">Ultimul card refuzat (nu e în listă)</div>
    <div class="rand">
      <span class="val" id="refuzatUid">-</span>
      <button class="bun" id="daAccesRefuzat">Dă acces</button>
    </div>
  </div>
  <div class="tabel">
    <table>
      <thead><tr><th>UID</th><th>Nume</th><th>Acces</th><th>Acțiuni</th></tr></thead>
      <tbody id="carduri"></tbody>
    </table>
  </div>
  <p id="mesajCarduri"></p>
  <p id="infoCarduri" class="eticheta"></p>

  <h2>Jurnal (cele mai recente evenimente primele)</h2>
  <div class="tabel">
    <table>
      <thead><tr><th>Pornire</th><th>Moment</th><th>Eveniment</th><th>UID</th><th>Detalii</th></tr></thead>
      <tbody id="jurnal"></tbody>
    </table>
  </div>
  <div class="butoane">
    <a class="buton" href="/jurnal.csv">Descarcă jurnalul (CSV)</a>
    <a class="buton" href="/jurnal_vechi.csv">Descarcă jurnalul vechi</a>
    <button class="periculos" id="sterge">Șterge jurnalul</button>
  </div>
  <p id="flash" class="eticheta" style="margin-top:12px"></p>
</main>
<footer>UID-ul unui card RFID simplu poate fi copiat. Proiect didactic, nu sistem de securitate real.</footer>

<script>
const $ = (id) => document.getElementById(id);
let oraTrimisa = false;
let ultimeleCarduri = '';

// Cererile care modifica ceva poarta antetul X-Cerere (protectie CSRF pe ESP32).
async function trimite(url, date) {
  const r = await fetch(url, { method: 'POST',
    headers: { 'Content-Type': 'application/x-www-form-urlencoded', 'X-Cerere': '1' },
    body: new URLSearchParams(date) });
  return { ok: r.ok, text: await r.text() };
}

function arataMesaj(text, clasa) {
  const e = $('mesajCarduri');
  e.textContent = text;
  e.className = clasa || '';
}

function buton(text, clasa, laClic) {
  const b = document.createElement('button');
  b.textContent = text;
  b.className = clasa;
  b.addEventListener('click', laClic);
  return b;
}

async function actiune(url, date, textReusita) {
  try {
    const r = await trimite(url, date);
    if (!r.ok) arataMesaj('Eroare: ' + r.text, 'err');
    else if (r.text !== 'ok') arataMesaj(textReusita + ' ' + r.text, 'warn');
    else arataMesaj(textReusita, 'ok');
  } catch (e) {
    arataMesaj('Nu se poate contacta ESP32.', 'err');
  }
  ultimeleCarduri = '';
  actualizeaza();
}

function schimbaAcces(c, acces) {
  actiune('/api/carduri/acces', { uid: c.uid, acces: acces ? '1' : '0' },
    (acces ? 'Acces dat: ' : 'Acces luat: ') + c.nume + ' (' + c.uid + ').');
}

function stergeCard(c) {
  if (!confirm('Scoți din listă cardul „' + c.nume + '” (' + c.uid + ')?')) return;
  actiune('/api/carduri/sterge', { uid: c.uid }, 'Card scos din listă: ' + c.uid + '.');
}

async function incarcaCarduri() {
  const r = await fetch('/api/carduri', { cache: 'no-store' });
  if (!r.ok) throw new Error('HTTP ' + r.status);
  const text = await r.text();
  if (text === ultimeleCarduri) return;  // nimic nou: nu refacem tabelul sub degetul utilizatorului
  ultimeleCarduri = text;
  const d = JSON.parse(text);

  $('refuzat').hidden = !d.ultim_refuzat;
  $('refuzatUid').textContent = d.ultim_refuzat;

  const corp = $('carduri');
  corp.replaceChildren();
  if (d.carduri.length === 0) {
    const tr = document.createElement('tr');
    const td = document.createElement('td');
    td.colSpan = 4;
    td.textContent = 'Niciun card în listă. Apropiați un card de cititor, apoi „Dă acces”.';
    tr.appendChild(td);
    corp.appendChild(tr);
  }
  d.carduri.forEach((c) => {
    const tr = document.createElement('tr');
    [c.uid, c.nume].forEach((v) => {
      const td = document.createElement('td');
      td.textContent = v;
      tr.appendChild(td);
    });
    const tdAcces = document.createElement('td');
    tdAcces.textContent = c.acces ? 'DA' : 'NU';
    tdAcces.className = c.acces ? 'ok' : 'err';
    tr.appendChild(tdAcces);
    const tdButoane = document.createElement('td');
    tdButoane.append(
      c.acces ? buton('Ia accesul', 'periculos', () => schimbaAcces(c, false))
              : buton('Dă acces', 'bun', () => schimbaAcces(c, true)),
      buton('Șterge', '', () => stergeCard(c)));
    tr.appendChild(tdButoane);
    corp.appendChild(tr);
  });
  $('infoCarduri').textContent = d.carduri.length + ' / ' + d.max + ' carduri în listă' +
    (d.salvat ? ' · salvate în flash' : ' · ATENȚIE: lista nu e salvată în flash');
}

$('daAccesRefuzat').addEventListener('click', () => {
  const uid = $('refuzatUid').textContent;
  const nume = prompt('Nume pentru cardul ' + uid + ' (cel mult 40 de caractere):', 'Card nou');
  if (nume === null) return;
  actiune('/api/carduri/adauga', { uid: uid, nume: nume.trim() },
    'Cardul ' + uid + ' are acum acces.');
});

function seteaza(id, text, clasa) {
  const e = $(id);
  e.textContent = text;
  e.className = 'val' + (clasa ? ' ' + clasa : '');
}

function clasaEveniment(ev) {
  if (ev.startsWith('ACCES_ACORDAT') || ev === 'LEGATURA_OK' || ev === 'RC522_OK') return 'ok';
  if (ev.startsWith('ACCES_REFUZAT')) return 'err';
  if (ev.includes('ESUAT') || ev.includes('PIERDUTA') || ev.includes('EROARE') || ev.includes('DECONECTAT')) return 'warn';
  return '';
}

function durata(s) {
  const h = Math.floor(s / 3600), m = Math.floor((s % 3600) / 60);
  return (h ? h + ' h ' : '') + m + ' min ' + (s % 60) + ' s';
}

async function actualizeaza() {
  try {
    const r = await fetch('/api/stare', { cache: 'no-store' });
    if (!r.ok) throw new Error('HTTP ' + r.status);
    const s = await r.json();

    const rez = s.ultim_rezultat;
    seteaza('ultim', s.ultim_uid + ' · ' + rez,
      rez.startsWith('ACORDAT') ? 'ok' : rez.startsWith('REFUZAT') ? 'err' : rez.startsWith('ESUAT') ? 'warn' : '');
    seteaza('legatura', s.legatura_ok ? 'conectat' : 'NU RĂSPUNDE', s.legatura_ok ? 'ok' : 'err');
    seteaza('rc522', s.rc522_ok ? 'OK (versiune ' + s.rc522_versiune + ')' : 'EROARE (' + s.rc522_versiune + ')',
      s.rc522_ok ? 'ok' : 'err');
    let w = s.wifi_mod + ' · ' + (s.wifi_activ ? s.ip : 'inactiv');
    if (s.wifi_mod === 'STA' && s.wifi_activ) w += ' · ' + s.rssi + ' dBm';
    if (s.wifi_mod === 'AP' && s.wifi_activ) w += ' · ' + s.clienti_ap + ' client(i)';
    seteaza('wifi', w, s.wifi_activ ? 'ok' : 'err');
    seteaza('contori', s.acordate + ' / ' + s.refuzate + ' / ' + s.esuate);
    seteaza('ora', s.ora_valida ? s.ora : 'nesetată');
    seteaza('pornire', '#' + s.pornire + ' (' + s.motiv_pornire + ') · ' + durata(s.uptime_s));
    seteaza('uart', s.cadre_trimise + ' / ' + s.retransmisii + ' / ' + s.cadre_invalide);
    $('flash').textContent = s.jurnal_flash
      ? 'Flash LittleFS: ' + s.flash_folosit + ' / ' + s.flash_total + ' octeți folosiți · ' + s.carduri_autorizate + ' carduri cu acces'
      : 'ATENȚIE: LittleFS indisponibil, jurnalul nu se păstrează după repornire.';

    if (!s.ora_valida && !oraTrimisa) {
      oraTrimisa = true;  // ESP32 nu are ceas cu baterie: îi trimitem ora browserului
      trimite('/api/ora', { epoch: Math.floor(Date.now() / 1000) });
    }

    await incarcaCarduri();

    const t = await (await fetch('/api/jurnal', { cache: 'no-store' })).text();
    const corp = $('jurnal');
    corp.replaceChildren();
    t.trim().split('\n').filter((l) => l.length > 0).reverse().forEach((linie) => {
      const c = linie.split(';');
      const moment = (c[2] && c[2] !== '-') ? c[2] : '+' + c[1] + ' s de la pornire';
      const celule = [c[0], moment, c[3] || '', c[4] || '', c.slice(5).join(';')];
      const tr = document.createElement('tr');
      celule.forEach((v, i) => {
        const td = document.createElement('td');
        td.textContent = v;  // textContent: nu interpretam HTML venit din date
        if (i === 2) td.className = clasaEveniment(v);
        tr.appendChild(td);
      });
      corp.appendChild(tr);
    });
    $('alerta').hidden = true;
  } catch (e) {
    $('alerta').hidden = false;
  }
}

$('sterge').addEventListener('click', async () => {
  if (!confirm('Ștergeți definitiv jurnalul din memoria ESP32?')) return;
  await trimite('/api/sterge-jurnal', {});
  actualizeaza();
});

actualizeaza();
setInterval(actualizeaza, 2000);
</script>
</body>
</html>
)rawliteral";

#endif  // PAGINA_WEB_H
