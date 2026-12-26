// Webseite fuer die Handy-Bedienung (eine Datei, ohne externe Ressourcen). Wird vom Pi unter "/" ausgeliefert.
// Aufbau wie die App: "Laeuft gerade", Musik, Eigene Bilder, Animationen mit Suche/Kategorien/Favoriten; Einstellungen auf einer eigenen Ansicht.
#pragma once

static const char kWebPage[] = R"HTML(<!doctype html>
<html lang="de"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>CubePi75</title>
<link rel="icon" type="image/svg+xml" href="/favicon.svg">
<style>
:root{color-scheme:dark;--bg:#0e1016;--card:#1a1c28;--btn:#303346;--chip:#282b3c;--line:#2e3144;--fg:#e6e6f0;--mut:#8c8ca0;--on:#b050ff;--good:#46d278;--warn:#ffb020;--bad:#ff505a}
*{box-sizing:border-box;-webkit-tap-highlight-color:transparent}
body{margin:0 auto;max-width:640px;padding:10px 14px 40px;background:var(--bg);color:var(--fg);font:16px/1.3 system-ui,sans-serif}
a{color:#79b8ff;text-decoration:none}
.top{display:flex;align-items:center;justify-content:space-between;margin:2px 0 8px;gap:8px}
.logo{height:38px;width:auto;display:block}
.stat{display:flex;align-items:center;gap:7px;color:var(--mut);font-size:14px}
.dot{width:10px;height:10px;border-radius:50%;background:var(--bad)}
.dot.ok{background:var(--good)}
#gear{flex:none;width:44px;min-height:44px;font-size:22px;padding:0;background:none;border:0;color:var(--mut)}
h2{font-size:18px;font-weight:650;margin:16px 2px 8px}
h3{font-size:16px;font-weight:650;margin:0 0 6px}
.card{background:var(--card);border-radius:16px;padding:12px 14px;margin:0 0 10px}
.now{background:#221e36;border:1px solid rgba(176,80,255,.43);border-radius:20px;padding:14px 16px 12px;margin:0 0 10px}
.small{font-size:11px;letter-spacing:.12em;color:var(--mut)}
#now{font-size:26px;font-weight:700;margin-top:2px}
#sub{color:var(--mut);font-size:14px;min-height:1.3em}
#info{color:var(--mut);font-size:12px;min-height:1.3em;margin-top:2px}
.row{display:flex;gap:8px;margin:10px 0 0}
button{flex:1;min-height:46px;background:var(--btn);color:var(--fg);border:0;border-radius:12px;padding:8px 10px;font:inherit}
button:active{filter:brightness(1.35)}
button.on{background:var(--on);color:#fff;font-weight:600}
button:disabled{opacity:.5}
.lab{display:flex;justify-content:space-between;align-items:center;color:var(--mut);font-size:13px}
.lab b{color:var(--fg);font-weight:600;font-size:15px}
input[type=range]{width:100%;height:40px;margin:2px 0 0;accent-color:var(--on)}
.chips{display:flex;flex-wrap:wrap;gap:8px;margin:6px 0 0}
.chips button,.cats button{flex:none;min-height:36px;border-radius:18px;background:var(--chip);padding:6px 14px;font-size:14px}
.chips button.on,.cats button.on{background:var(--on);color:#fff}
#auto{gap:6px}#auto button{padding:6px 9px}
.cats{display:flex;gap:8px;overflow-x:auto;padding-bottom:6px;margin:0 -14px 8px;padding-left:14px;padding-right:14px;scrollbar-width:none}
.cats::-webkit-scrollbar{display:none}
input[type=search],input[type=text]{width:100%;min-height:44px;background:var(--card);color:var(--fg);border:0;border-radius:14px;padding:8px 14px;font:inherit}
input[type=search]{margin:0 0 10px}
input[type=number],input[type=time]{min-height:44px;background:var(--bg);color:var(--fg);border:0;border-radius:12px;padding:6px 10px;font:inherit;width:100%;box-sizing:border-box}
select{flex:1;min-width:0;min-height:40px;background:var(--btn);color:var(--fg);border:0;border-radius:12px;padding:6px 10px;font:inherit;max-width:100%}
.alr{background:var(--bg);border-radius:12px;padding:8px;margin:8px 0 0}
.ringbar{background:#8a2f00;color:#fff}
#hint{color:var(--mut);font-size:13px;margin:2px 2px 8px}
#grid{display:grid;grid-template-columns:repeat(2,1fr);gap:10px}
.tile{position:relative;background:#1e2030;border:2px solid transparent;border-radius:14px;padding:12px 38px 10px 14px;min-height:68px;cursor:pointer;user-select:none}
.tile.on{background:#3a245a;border-color:var(--on)}
.tile .t{font-size:15px;font-weight:600;display:-webkit-box;-webkit-line-clamp:2;-webkit-box-orient:vertical;overflow:hidden}
.tile .c{font-size:12px;color:var(--mut);margin-top:2px}
.tile.on .c{color:#d6aaff}
.tile .st{position:absolute;right:2px;top:2px;width:38px;height:38px;display:flex;align-items:center;justify-content:center;font-size:19px;color:#5b5e78}
.tile .st.f{color:var(--warn)}
#err{background:#5a1f1f;color:#ffd7d7;border-radius:12px;padding:10px 14px;margin:0 0 10px}
[hidden]{display:none!important}
details.card>summary{font-size:16px;font-weight:650;cursor:pointer;min-height:28px;list-style:none}
details.card>summary::-webkit-details-marker{display:none}
details.card>summary::after{content:" ›";color:var(--mut)}
details.card[open]>summary::after{content:" ⌄"}
.sub{color:var(--mut);font-size:13px}
.seg{display:flex;flex-wrap:wrap;gap:8px;margin:8px 0}
.seg button{flex:none;min-height:38px;border-radius:18px;background:var(--chip);padding:6px 14px;font-size:14px}
.seg button.on{background:var(--on);color:#fff}
.hint{color:var(--mut);font-size:13px;min-height:1.3em;margin:2px 0 6px}
#imgs{display:grid;grid-template-columns:repeat(3,1fr);gap:8px;margin:10px 0}
.it{background:var(--bg);border:2px solid var(--line);border-radius:12px;padding:4px;text-align:center;font-size:12px;color:var(--mut);overflow:hidden;cursor:pointer}
.it.on{border-color:var(--on);color:var(--fg)}
.it img{width:100%;aspect-ratio:1;object-fit:contain;image-rendering:pixelated;background:#000;border-radius:8px;display:block}
.it span{display:block;white-space:nowrap;overflow:hidden;text-overflow:ellipsis;margin-top:3px}
button.del{color:var(--bad)}
#ist{min-height:1.3em;font-size:14px;margin:4px 0}
#ist.bad{color:var(--bad)}
.link{display:block;padding:12px 0;border-top:1px solid var(--line);font-size:16px}
.link:first-of-type{border-top:0}
.link small{display:block;color:var(--mut);font-size:13px}
.hdr{display:flex;align-items:center;gap:6px;margin:2px 0 12px;font-size:24px;font-weight:700}
.hdr button{flex:none;width:44px;min-height:44px;background:none;font-size:34px;line-height:1;padding:0 0 4px;color:var(--fg)}
.tst{display:block;width:100%;text-align:left;background:#242636;border-radius:10px;margin:0 0 6px;min-height:40px;font-size:14px}
</style></head><body>
<div id="err" hidden>Keine Verbindung zum CubePi75</div>

<div id="v1">
<div class="card ringbar" id="ringbar" hidden><b id="ringtxt"></b><div class="row"><button id="ringok" class="on">Quittieren</button><button id="ringsn">Schlummern 5 min</button></div></div>
<div class="top"><img class="logo" src="/logo.svg" alt="CubePi75"><span class="stat"><i class="dot" id="dot"></i><span id="conn">Suche …</span></span><button id="gear" title="Einstellungen">⚙</button></div>
<div class="now">
<div class="small">LÄUFT GERADE</div>
<div id="now">…</div><div id="sub"></div><div id="info"></div>
<div class="row"><button id="bp">◀ Zurück</button><button id="bn">Weiter ▶</button></div>
<div class="lab" style="margin-top:12px"><span>Helligkeit</span><b id="bv"></b></div>
<input id="br" type="range" min="0" max="100" step="1" value="50">
<div class="lab"><span>Automatisch wechseln</span><span id="av"></span></div>
<div class="chips" id="auto"></div>
</div>
<div class="card" id="aucard" hidden><div class="lab"><b>Musik-Eingang</b><span id="av2"></span></div>
<div class="sub" style="margin-top:2px">Der CubePi75 reagiert auf Ton (Handy-App oder Windows-PC).</div>
<div class="row"><button id="aub">…</button></div></div>
<details class="card" id="imgcard" hidden><summary>Eigene Bilder und Logos</summary>
<div class="hint" style="margin-top:8px">Bild oder GIF hochladen. Es erscheint als Animation „Eigene Bilder“ und wird beim Hochladen gleich gezeigt.</div>
<div class="lab"><span>Darstellung für neue Bilder</span></div>
<div class="seg" id="upmode"></div>
<div class="hint" id="upmdesc"></div>
<div class="seg" id="upfit"></div>
<div class="lab"><span>Farbe</span></div>
<div class="seg" id="upfx"></div>
<div class="hint" id="upfxd"></div>
<div class="row" id="upcolrow"><input type="color" id="upcol" value="#ff8c00" style="width:100%;height:44px;border:0;background:none"></div>
<div class="lab"><span>Bewegung</span></div>
<div class="seg" id="upmv"></div>
<div class="hint" id="upmvd"></div>
<input type="text" id="upname" maxlength="31" placeholder="Name (leer = Dateiname)" autocomplete="off" style="background:var(--bg)">
<div class="row"><button id="upbtn" class="on">Bild oder GIF auswählen …</button></div>
<input type="file" id="upfile" accept="image/*" multiple hidden>
<div id="ist"></div>
<div id="imgs"></div>
<div id="isel" hidden>
<div class="lab"><b id="isn"></b><span id="isi"></span></div>
<div class="seg" id="imode"></div>
<div class="hint" id="imdesc"></div>
<div class="seg" id="ifit"></div>
<div class="seg" id="ifx"></div>
<div class="hint" id="ifxd"></div>
<div class="row" id="icolrow"><input type="color" id="icol" value="#ff8c00" style="width:100%;height:44px;border:0;background:none"></div>
<div class="lab"><span>Bewegung</span></div>
<div class="seg" id="imv"></div>
<div class="hint" id="imvd"></div>
<input type="text" id="iname" maxlength="31" autocomplete="off" style="background:var(--bg)">
<div class="row"><button id="irn">Umbenennen</button><button id="ish">Zeigen</button><button id="idel" class="del">Löschen</button></div>
</div>
</details>
<details class="card" id="livecard" hidden><summary>Uhr und Wetter</summary>
<div class="hint" style="margin-top:8px">Das Wetter kommt aus dem Internet (Open-Meteo, ohne Anmeldung). Der Würfel braucht dafür WLAN mit Internet und schickt nur die Koordinaten des Orts.</div>
<div class="lab"><b>Ort</b><span id="lvplace"></span></div>
<input type="text" id="lvq" maxlength="60" placeholder="Ortsname oder PLZ" autocomplete="off" style="background:var(--bg);margin-top:6px">
<div class="row"><button id="lvsearch" class="on">Suchen</button><button id="lvclear">Ort löschen</button></div>
<div id="lvres" class="seg"></div>
<div id="lvstat" class="hint"></div>
<div id="lvinfo" class="hint"></div>
<div class="lab"><span>Wetterseiten (Temperatur immer)</span></div>
<div class="seg" id="lvopts"></div>
<div class="lab"><span>Sekunden pro Wetterseite</span><b id="lvwpv"></b></div>
<input type="range" id="lvwp" min="3" max="30" step="1">
<div class="lab"><span>Wetter abrufen alle</span><b id="lvrfv"></b></div>
<input type="range" id="lvrf" min="5" max="120" step="5">
<div class="lab"><span>Uhr zeigt abwechselnd</span></div>
<div class="seg" id="lvpages"></div>
<div class="lab"><span>Sekunden pro Uhrseite</span><b id="lvcpv"></b></div>
<input type="range" id="lvcp" min="3" max="60" step="1">
<div class="lab"><span>Übergang zwischen den Seiten</span></div>
<div class="seg" id="lvfx"></div>
<div class="row"><button id="lvnow">Wetter jetzt abrufen</button></div>
</details>
<details class="card" id="timercard"><summary>Timer und Wecker</summary>
<div class="lab" style="margin-top:8px"><b>Timer</b><span id="tmstat"></span></div>
<div class="seg" id="tmpre"></div>
<div class="row"><input type="number" id="tmm" min="0" max="5999" inputmode="numeric" placeholder="Minuten"><input type="number" id="tms" min="0" max="59" inputmode="numeric" placeholder="Sekunden"></div>
<div class="row"><button id="tmgo" class="on">Start als Sanduhr</button><button id="tmgo2">Start als Zahl</button></div>
<div class="row" id="tmctl" hidden><button id="tmpa">Pause</button><button id="tmplus">+1 min</button><button id="tmstop" class="del">Stopp</button></div>
<div id="tmmsg" class="hint"></div>
<div class="lab"><b>Wecker</b><span>klingelt, bis du ihn quittierst (max. 5 min)</span></div>
<div id="alist"></div>
<div class="row"><button id="aladd">Wecker hinzufügen</button></div>
<div class="lab" style="margin-top:12px"><b>Sanduhr</b></div>
<div class="seg" id="sdmode"></div>
<div class="lab"><span>Dauer der Vorführung (ohne Timer)</span><b id="sddv"></b></div>
<input type="range" id="sdd" min="5" max="600" step="5">
</details>
<details class="card" id="nightcard"><summary>Nachtruhe</summary>
<div id="nsent" style="margin-top:8px;font-size:15px"></div>
<div class="row"><button id="ntog">Aus</button></div>
<div class="hint" style="margin-top:10px">Würfel ausschalten um</div>
<div class="row"><input type="time" id="noff" value="22:00"></div>
<div class="hint" style="margin-top:10px">Würfel wieder einschalten um</div>
<div class="row"><input type="time" id="non" value="06:30"></div>
<div class="hint" style="margin-top:10px">An diesen Abenden (nichts gewählt = jeden Abend)</div>
<div class="seg" id="ndays"></div>
<div class="hint" style="margin-top:10px">Morgens beim Einschalten</div>
<div class="row"><select id="nbr"></select><select id="nan"></select></div>
</details>
<details class="card" id="plancard"><summary>Weitere Zeitregeln</summary>
<div class="hint" style="margin-top:8px">Für Sonderfälle (bis zu 6 Regeln). Ab der eingestellten Uhrzeit (an den gewählten Tagen) macht der Würfel, was die Regel sagt: dunkel werden, oder anschalten mit bestimmter Helligkeit und Animation. Die jeweils zuletzt begonnene Regel gilt, auch nach einem Neustart. Eine Bedienung per Handy schaltet den Würfel sofort wieder an.</div>
<div id="plstat" class="hint"></div>
<div id="pllist"></div>
<div class="row"><button id="pladd">Regel hinzufügen</button></div>
</details>
<h2>Animationen</h2>
<input type="search" id="q" placeholder="Animation suchen …" autocomplete="off">
<div class="cats" id="cats"></div>
<div id="hint" hidden></div>
<div id="grid"></div>
</div>

<div id="v2" hidden>
<div class="hdr"><button id="back" title="Zurück">‹</button><span>Einstellungen</span></div>
<div class="card" id="imucard" hidden><h3>Lagesensor</h3>
<div class="lab"><span>Kippen und Schütteln erkennen</span><span id="iv"></span></div>
<div class="row"><button id="imub">…</button></div></div>
<div class="card"><h3>Verbindung</h3>
<a class="link" href="/wlan">WLAN des CubePi75 einrichten<small>Heimnetz wählen oder eigenen Hotspot nutzen</small></a>
<a class="link" href="/controller">Controller koppeln<small>Bluetooth-Gamepad (z. B. 8BitDo) für die Spiele</small></a></div>
<div class="card"><h3>Firmware und System</h3>
<div class="sub" id="fwv">Version …</div>
<a class="link" href="/firmware">Firmware aktualisieren, herunterfahren, neu starten<small>Zip-Datei der Pi-Software hochladen</small></a></div>
<details class="card"><summary>Test- und Kalibriermuster</summary>
<div class="sub" style="margin:8px 0">Zum Einrichten des CubePi75. Ein Tipp startet das Muster.</div>
<div id="tests"></div>
<div class="row"><button id="bs">Nächster Schritt des Musters</button></div></details>
<div class="card"><h3>Über</h3><div class="sub">CubePi75 · Firmware <span id="ver2">…</span></div></div>
</div>

<script>
"use strict";
var $=function(i){return document.getElementById(i)};
var au=-1,imu=-1,names=[],cur=-1,dragging=false,lastSend=0,lid=null,relisting=false,entries=[],selCat="",filter="",lastAnim=-2,okConn=false;
var AUTO=[[0,"Aus"],[15,"15 s"],[30,"30 s"],[60,"1 min"],[300,"5 min"],[900,"15 min"]];
var CATS=["Bilder","Natur","Weltraum","Physik","Muster","Spiele","Hologramme","Musik","Licht","Shader","Weitere"];
var CAT={regen:["Regen","Natur"],feuer:["Feuer","Natur"],blitze:["Blitze","Natur"],wasser:["Wasser","Natur"],schnee:["Schnee","Natur"],aurora:["Polarlicht","Natur"],
gluehwuermchen:["Glühwürmchen","Natur"],wellen:["Wellen","Natur"],rauch:["Rauch","Natur"],seifenblase:["Seifenblase","Natur"],korallen:["Korallen","Natur"],schwarm:["Schwarm","Natur"],
auge:["Auge","Natur"],marmor:["Marmor","Natur"],galaxie:["Galaxie","Weltraum"],sterne:["Sternenhimmel","Weltraum"],schwarzesloch:["Schwarzes Loch","Weltraum"],
supernova:["Supernova","Weltraum"],planet:["Planet","Weltraum"],sternschnuppen:["Sternschnuppen","Weltraum"],sternenstaub:["Sternenstaub","Weltraum"],
sand:["Sand","Physik"],sandflach:["Sand flach","Physik"],sandhaufen:["Sandhaufen","Physik"],murmeln:["Murmeln","Physik"],flummis:["Flummis","Physik"],
stroemung:["Strömung","Physik"],lorenz:["Lorenz","Physik"],attraktor:["Attraktor","Physik"],kuramoto:["Kuramoto","Physik"],
zufallsfarben:["Zufallsfarben","Muster"],muster:["Muster","Muster"],physarum:["Physarum","Muster"],lenia:["Lenia","Muster"],spirograph:["Spirograph","Muster"],
kaleidoskop:["Kaleidoskop","Muster"],moire:["Moiré","Muster"],chladni:["Chladni","Muster"],buntglas:["Buntglas","Muster"],voronoi:["Voronoi","Muster"],
zyklisch:["Zyklisch","Muster"],gehirn:["Gehirn","Muster"],hodgepodge:["Hodgepodge","Muster"],reaktion:["Reaktion","Muster"],leben:["Spiel des Lebens","Muster"],
ameise:["Ameise","Muster"],tesserakt:["Tesserakt","Muster"],schaltkreis:["Schaltkreis","Muster"],glasfaser:["Glasfaser","Muster"],
pacman:["Pac-Man","Spiele"],pacmanunten:["Pac-Man unten","Spiele"],pacman6:["Pac-Man 6","Spiele"],schlange:["Schlange","Spiele"],tron:["Tron","Spiele"],zauberwuerfel:["Zauberwürfel","Spiele"],
hologramm:["Hologramm","Hologramme"],holoformen:["Holo-Formen","Hologramme"],holoraster:["Holo-Raster","Hologramme"],
startlogo:["Startlogo","Hologramme"],reaktorkern:["Reaktorkern","Hologramme"],bild:["Eigene Bilder","Bilder"],musik:["Musik","Musik"],musikkreis:["Musikkreis","Musik"],musikschock:["Schockwelle","Musik"],musikfall:["Wasserfall","Musik"],musikfluessig:["Flüssigkeit","Musik"],
musikwarp:["Sternenflug","Musik"],musikmandala:["Mandala","Musik"],musikfeuerwerk:["Musik-Feuerwerk","Musik"],musikbass:["Bassdrum","Musik"],musikplasma:["Audio-Plasma","Musik"],
musikleben:["Musik-Leben","Musik"],musikwelle:["Oszilloskop","Musik"],
lichterkette:["Lichterkette","Licht"],zuckerstange:["Zuckerstange","Licht"],feuerwerk:["Feuerwerk","Licht"],plasmakugel:["Plasmakugel","Licht"],
digitaluhr:["Digitaluhr","Weitere"],ringuhr:["Ringuhr","Weitere"],wetter:["Wetter","Weitere"],kantenlauf:["Kantenlauf","Licht"],wuerfeln:["Würfeln","Spiele"],tageshimmel:["Tageshimmel","Natur"],wetterszene:["Wetterszene","Natur"],kamin:["Kamin","Natur"],unterwasser:["Unterwasser","Natur"],fraktal:["Fraktal","Muster"],tetris:["Tetris","Spiele"],pong:["Pong","Spiele"],sanduhr:["Sanduhr","Weitere"],timer:["Timer","Weitere"],messwerte:["Messwerte","Weitere"],stadion:["Stadion","Weitere"],energie:["Energie","Weitere"]};
var SHD={plasma:"Plasma",nebel:"Nebel",tiefe:"Tiefe (schwer)",feuer:"Feuer",tunnel:"Tunnel",wellen:"Wellen",lava:"Lavalampe",logo:"Logo-Show",matrix:"Matrix",seifenblase:"Seifenblase",
marmor:"Marmor",kaleidoskop:"Kaleidoskop",moire:"Moiré",chladni:"Chladni",buntglas:"Buntglas",galaxie:"Galaxie",tesserakt:"Tesserakt",sterne:"Sternenhimmel",plasmasturm:"Plasma-Sturm",
sternhaufen:"Sternhaufen",kern:"Glühender Kern"};
function pretty(s){s=s.replace(/_/g," ");return s.charAt(0).toUpperCase()+s.slice(1)}
// Roh-Name vom CubePi75 -> {i, raw, t (Titel), c (Kategorie), h (versteckt: Test)}
function describe(i,raw){
  if(raw.indexOf("test: ")===0)return{i:i,raw:raw,t:"Test · "+raw.slice(6),c:"Test",h:true};
  if(raw==="kalibrierbild")return{i:i,raw:raw,t:"Kalibrierbild",c:"Test",h:true};
  if(raw.indexOf("gl: ")===0){
    var n=raw.slice(4);
    if(/-original$/.test(n)){var b=n.replace(/-original$/,"");return{i:i,raw:raw,t:"Shader · "+(SHD[b]||pretty(n))+" (Vergleich)",c:"Test",h:true}}
    if(n==="position")return{i:i,raw:raw,t:"Shader · Positionstest",c:"Test",h:true};
    return{i:i,raw:raw,t:SHD[n]||pretty(n),c:"Shader",h:false};
  }
  var k=CAT[raw];
  return k?{i:i,raw:raw,t:k[0],c:k[1],h:false}:{i:i,raw:raw,t:pretty(raw),c:"Weitere",h:false};
}
function favs(){try{return JSON.parse(localStorage.getItem("cubeFavs")||"[]")}catch(e){return[]}}
function setFavs(a){try{localStorage.setItem("cubeFavs",JSON.stringify(a))}catch(e){}}
function toggleFav(raw){var f=favs(),k=f.indexOf(raw);if(k>=0)f.splice(k,1);else f.push(raw);setFavs(f)}
function pct(v){return Math.round(100*Math.sqrt(v/255))}
function val(p){return p<=0?0:Math.max(1,Math.round(255*p*p/10000))}
function err(on){okConn=!on;$("err").hidden=!on;$("dot").className="dot"+(on?"":" ok");$("conn").textContent=on?"Nicht verbunden":"Verbunden"}
function get(url,opt){
  var c=new AbortController(),t=setTimeout(function(){c.abort()},4000);
  opt=opt||{};opt.signal=c.signal;
  return fetch(url,opt).then(function(r){clearTimeout(t);return r.json()},function(e){clearTimeout(t);throw e});
}
function send(q){
  lastSend=Date.now();
  return get("/api/set?"+q,{method:"POST"}).then(function(s){err(false);show(s)}).catch(function(){err(true)});
}
function relist(s){
  if(relisting)return;
  relisting=true;
  get("/api/list").then(function(l){
    names=l;lid=s.lid;
    build();relisting=false;show(s);
  }).catch(function(){relisting=false});
}
function title(i){var e=entries[i];return e?e.t:("Nr. "+i)}
var pend=null;
function show(s){
  if(pend){if(s.anim===pend.i||Date.now()-pend.t>2500)pend=null;else s.anim=pend.i}
  if(lid!==null&&s.lid!==undefined&&s.lid!==lid){relist(s);return}
  cur=s.anim;
  $("now").textContent=title(s.anim);
  var vis=entries.filter(function(e){return!e.h}),pos=0;
  for(var k=0;k<vis.length;k++)if(vis[k].i===s.anim)pos=k+1;
  $("sub").textContent=(entries[s.anim]&&entries[s.anim].h?"Testmuster":(pos?"Animation "+pos+" von "+vis.length:""))+(s.status?" · "+s.status:"");
  var t=[s.fps.toFixed(0)+" FPS",s.ap?"eigenes WLAN":(s.ip||"")];
  $("info").textContent=t.join(" · ");
  $("fwv").textContent="Version "+(s.ver||"unbekannt");$("ver2").textContent=s.ver||"unbekannt";
  if(!dragging){$("br").value=pct(s.bright);$("bv").textContent=pct(s.bright)+" %"}
  var ic=$("imucard");
  if(s.imu===undefined||s.imu<0)ic.hidden=true;else{ic.hidden=false;imu=s.imu;var nos=s.imu===2,on=s.imu===1||s.imu===3;$("iv").textContent=nos?"nicht gefunden":(s.imu===3?"an, keine Werte":(on?"an":"aus"));$("imub").hidden=nos;$("imub").textContent=on?"IMU ausschalten":"IMU einschalten";$("imub").className=on?"on":""}
  var ac=$("aucard");
  if(s.au===undefined||s.au<0)ac.hidden=true;else{ac.hidden=false;au=s.au;$("av2").textContent=s.au===0?"aus":(s.au===2?"empfängt Ton":"wartet auf Ton");$("aub").textContent=s.au===0?"Musik-Eingang einschalten":"Musik-Eingang ausschalten";$("aub").className=s.au===0?"":"on"}
  if(s.img!==undefined&&s.img!==imgCur&&!busy)loadImgs();
  if(s.anim!==lastAnim){lastAnim=s.anim;renderGrid();renderTests()}
  var ab=$("auto").children;
  for(var j=0;j<ab.length;j++)ab[j].className=AUTO[j][0]===s.auto?"on":"";
  var al=AUTO.filter(function(a){return a[0]===s.auto});
  $("av").textContent=!s.auto?"aus":("alle "+(al.length?al[0][1]:s.auto+" s"));
}
var MODES=[[0,"Rundum","Das Bild läuft rundherum um den ganzen CubePi75."],[1,"Um die Ecke","Das Bild wird um eine Ecke gewickelt (Blick auf die obere Ecke)."],[2,"Jede Seite","Das ganze Bild steht auf jeder Fläche."],[3,"Aufrecht","Bleibt an der Schwerkraft ausgerichtet, egal wie der CubePi75 gedreht wird (braucht den Lagesensor)."]];
var FITS=[[0,"Füllen (zuschneiden)"],[1,"Einpassen (ganzes Bild)"]];
var FXS=[[0,"Original"],[1,"Invertiert"],[2,"Schwarzweiß"],[3,"Einfarbig"]];
var FXI=["Farben wie im Bild.","Alle Farben umgekehrt (Negativ).","Bild in Graustufen.","Das Bild wird in der gewählten Farbe gezeigt, die Helligkeit bleibt."];
var MVS=[[0,"Keine"],[1,"Drehen"],[2,"Wippen"],[3,"Staub"],[4,"Explosion"],[5,"Wirbel"],[6,"Glitch"],[7,"Wellen"],[8,"Pulsieren"],[9,"Glanz"],[10,"Zufall"]];
var MVI=["Das Bild steht still.","Das Bild dreht sich langsam um die Hochachse des Würfels.","Das Bild wippt sanft hin und her.","Das Bild bleibt kurz stehen, zerfällt zu Staub und baut sich wieder auf.","Das Bild zerplatzt nach außen und fliegt wieder zusammen.","Das Bild löst sich in einem Wirbel auf und baut sich wieder auf.","Das Bild stört sich kurz mit Digitalfehlern und verschwindet im Rauschen.","Wellen laufen durch das Bild.","Das Bild pulsiert in der Helligkeit.","Ein Glanzlicht läuft über das Bild.","Die Effekte wechseln nach und nach von selbst."];
var imgs=[],imgCur="",sel="",upMode=0,upFit=0,upFx=0,upMv=0,upCol="#ff8c00",busy=false;
function ist(t,bad){var e=$("ist");e.textContent=t;e.className=bad?"bad":""}
function segs(id,list,cur,fn){
  var e=$(id);e.innerHTML="";
  list.forEach(function(x){
    var b=document.createElement("button");b.textContent=x[1];b.className=x[0]===cur?"on":"";
    b.onclick=function(){fn(x[0])};e.appendChild(b);
  });
}
function mdesc(m){return MODES[m]?MODES[m][2]:""}
function drawUp(){
  segs("upmode",MODES,upMode,function(m){upMode=m;drawUp()});
  segs("upfit",FITS,upFit,function(f){upFit=f;drawUp()});
  $("upmdesc").textContent=mdesc(upMode);
  segs("upfx",FXS,upFx,function(f){upFx=f;drawUp()});
  $("upfxd").textContent=FXI[upFx];
  $("upcolrow").hidden=upFx!==3;
  segs("upmv",MVS,upMv,function(v){upMv=v;drawUp()});
  $("upmvd").textContent=MVI[upMv];
}
function findImg(id){for(var i=0;i<imgs.length;i++)if(imgs[i].id===id)return imgs[i];return null}
function renderImgs(l){
  imgs=l.imgs||[];imgCur=l.cur||"";
  if(!findImg(sel))sel=findImg(imgCur)?imgCur:(imgs.length?imgs[0].id:"");
  var g=$("imgs");g.innerHTML="";
  imgs.forEach(function(m){
    var d=document.createElement("div");d.className="it"+(m.id===imgCur?" on":"");
    var im=document.createElement("img");im.src="/api/img/thumb?id="+m.id+"&v="+m.fx+m.col;im.alt="";
    var sp=document.createElement("span");sp.textContent=m.name;
    d.appendChild(im);d.appendChild(sp);
    d.onclick=function(){sel=m.id;get("/api/img/show?id="+m.id).then(function(j){err(false);renderImgs(j);poll()}).catch(function(){err(true)})};
    g.appendChild(d);
  });
  var m=findImg(sel),p=$("isel");
  p.hidden=!m;
  if(m){
    $("isn").textContent=m.name;
    $("isi").textContent=m.w+"×"+m.h+(m.n>1?" · "+m.n+" Bilder":"");
    segs("imode",MODES,m.mode,function(v){setImg("mode="+v)});
    segs("ifit",FITS,m.fit,function(f){setImg("fit="+f)});
    segs("ifx",FXS,m.fx,function(f){setImg("fx="+f+"&col="+encodeURIComponent($("icol").value))});
    $("ifxd").textContent=FXI[m.fx];
    $("icolrow").hidden=m.fx!==3;
    segs("imv",MVS,m.mv||0,function(v){setImg("mv="+v)});
    $("imvd").textContent=MVI[m.mv||0];
    $("icol").value="#"+m.col;
    $("imdesc").textContent=mdesc(m.mode);
    if(document.activeElement!==$("iname"))$("iname").value=m.name;
  }
}
function loadImgs(){return get("/api/img/list",{cache:"no-store"}).then(renderImgs).catch(function(){})}
function setImg(q){
  if(!sel)return;
  get("/api/img/set?id="+sel+"&"+q,{method:"POST"}).then(function(j){err(false);renderImgs(j);poll()}).catch(function(){err(true)});
}
function post(url,body){
  var c=new AbortController(),t=setTimeout(function(){c.abort()},90000);
  return fetch(url,{method:"POST",body:body,signal:c.signal}).then(function(r){
    clearTimeout(t);
    return r.json().then(function(j){if(!r.ok||j.error)throw new Error(j.error||("Fehler "+r.status));return j},function(){throw new Error("Fehler "+r.status)});
  },function(e){clearTimeout(t);throw new Error(e&&e.name==="AbortError"?"Zeitüberschreitung":"Keine Verbindung")});
}
function toRGB(file){
  return new Promise(function(res,rej){
    var u=URL.createObjectURL(file),im=new Image();
    im.onload=function(){
      var w=im.naturalWidth||256,h=im.naturalHeight||256,k=Math.min(1,256/Math.max(w,h));
      var cw=Math.max(1,Math.round(w*k)),ch=Math.max(1,Math.round(h*k));
      var c=document.createElement("canvas");c.width=cw;c.height=ch;
      var x=c.getContext("2d");x.fillStyle="#000";x.fillRect(0,0,cw,ch);
      x.imageSmoothingQuality="high";x.drawImage(im,0,0,cw,ch);
      var d=x.getImageData(0,0,cw,ch).data,o=new Uint8Array(cw*ch*3);
      for(var i=0,j=0;i<d.length;i+=4,j+=3){o[j]=d[i];o[j+1]=d[i+1];o[j+2]=d[i+2]}
      URL.revokeObjectURL(u);res({w:cw,h:ch,data:o});
    };
    im.onerror=function(){URL.revokeObjectURL(u);rej(new Error("Datei nicht lesbar"))};
    im.src=u;
  });
}
function upOne(file,name){
  var q="name="+encodeURIComponent(name)+"&mode="+upMode+"&fit="+upFit+"&fx="+upFx+"&mv="+upMv+"&col="+encodeURIComponent($("upcol").value);
  return file.slice(0,6).arrayBuffer().then(function(b){
    var s=String.fromCharCode.apply(null,new Uint8Array(b));
    if(s.indexOf("GIF8")===0){
      if(file.size>12000000)throw new Error("GIF ist größer als 12 MB");
      return post("/api/img/up?"+q+"&kind=gif",file);
    }
    return toRGB(file).then(function(r){return post("/api/img/up?"+q+"&kind=rgb&w="+r.w+"&h="+r.h,r.data)});
  });
}
function upAll(files){
  if(busy||!files.length)return;
  busy=true;$("upbtn").disabled=true;
  var list=Array.prototype.slice.call(files),single=list.length===1&&$("upname").value.trim()!=="",done=0,fails=[];
  list.reduce(function(p,f,i){
    return p.then(function(){
      ist("Lade hoch "+(i+1)+" von "+list.length+": "+f.name+" …");
      var nm=single?$("upname").value.trim():f.name.replace(/\.[^.]*$/,"");
      return upOne(f,nm||"Bild").then(function(j){done++;sel=j["new"]||sel;renderImgs(j)},function(e){fails.push(f.name+": "+e.message)});
    });
  },Promise.resolve()).then(function(){
    busy=false;$("upbtn").disabled=false;$("upfile").value="";
    if(done)$("upname").value="";
    ist((done?done+" hochgeladen. ":"")+fails.join(" · "),fails.length>0);
    poll();
  });
}
$("icol").onchange=function(){setImg("fx=3&col="+encodeURIComponent($("icol").value))};
$("upbtn").onclick=function(){$("upfile").click()};
$("upfile").onchange=function(){upAll(this.files)};
$("irn").onclick=function(){var n=$("iname").value.trim();if(n)setImg("name="+encodeURIComponent(n))};
$("ish").onclick=function(){if(sel)get("/api/img/show?id="+sel).then(function(j){err(false);renderImgs(j);poll()}).catch(function(){err(true)})};
$("idel").onclick=function(){
  var m=findImg(sel);if(!m||!confirm("„"+m.name+"“ löschen?"))return;
  get("/api/img/del?id="+sel,{method:"POST"}).then(function(j){err(false);renderImgs(j)}).catch(function(){err(true)});
};
drawUp();
function poll(){
  if(Date.now()-lastSend<1500||dragging)return;
  get("/api/state",{cache:"no-store"}).then(function(s){err(false);show(s)}).catch(function(){err(true)});
}
// ---- Animationen: Kategorien, Suche, Favoriten
function renderCats(){
  var c=$("cats");c.innerHTML="";
  function add(text,key){var b=document.createElement("button");b.textContent=text;b.className=selCat===key?"on":"";b.onclick=function(){selCat=key;$("q").value="";filter="";renderCats();renderGrid()};c.appendChild(b)}
  add("★ Favoriten","fav");add("Alle","all");
  var have={};entries.forEach(function(e){if(!e.h)have[e.c]=1});
  CATS.forEach(function(k){if(have[k])add(k,k)});
}
function renderGrid(){
  var g=$("grid");g.innerHTML="";
  var fv=favs(),q=filter,vis=entries.filter(function(e){return!e.h});
  var list=vis.filter(function(e){
    if(q)return e.t.toLowerCase().indexOf(q)>=0||e.c.toLowerCase().indexOf(q)>=0;
    if(selCat==="fav")return fv.indexOf(e.raw)>=0;
    if(selCat==="all"||!selCat)return true;
    return e.c===selCat;
  }).sort(function(a,b){return a.t.toLowerCase().localeCompare(b.t.toLowerCase(),"de")});
  var h=$("hint"),m="";
  if(!entries.length)m="Noch keine Verbindung. Die Animationen erscheinen, sobald der CubePi75 antwortet.";
  else if(!list.length&&q)m="Nichts gefunden.";
  else if(!list.length&&selCat==="fav")m="Noch keine Favoriten. Den Stern an einer Animation antippen, dann erscheint sie hier.";
  else if(selCat==="all"&&!fv.length&&!q)m="Tipp: Mit dem Stern merkst du dir Lieblings-Animationen (nur in diesem Browser).";
  h.textContent=m;h.hidden=!m;
  list.forEach(function(e){
    var d=document.createElement("div");d.className="tile"+(e.i===cur?" on":"");
    var t=document.createElement("div");t.className="t";t.textContent=e.t;
    var c=document.createElement("div");c.className="c";c.textContent=e.c+(e.i===cur?" · läuft":"");
    var s=document.createElement("div");var f=fv.indexOf(e.raw)>=0;s.className="st"+(f?" f":"");s.textContent=f?"★":"☆";s.title="Favorit";
    s.onclick=function(ev){ev.stopPropagation();toggleFav(e.raw);if(selCat==="fav"&&!q)renderGrid();else{var n=favs().indexOf(e.raw)>=0;s.className="st"+(n?" f":"");s.textContent=n?"★":"☆"}};
    d.appendChild(t);d.appendChild(c);d.appendChild(s);
    d.onclick=function(){pend={i:e.i,t:Date.now()};send("anim="+e.i)};
    g.appendChild(d);
  });
}
function renderTests(){
  var b=$("tests");b.innerHTML="";
  entries.forEach(function(e){
    if(!e.h)return;
    var x=document.createElement("button");x.className="tst"+(e.i===cur?" on":"");x.textContent=e.t;x.onclick=function(){pend={i:e.i,t:Date.now()};send("anim="+e.i)};b.appendChild(x);
  });
}
function build(){
  entries=names.map(function(n,i){return describe(i,n)});
  if(!selCat){var fv=favs();selCat=entries.some(function(e){return!e.h&&fv.indexOf(e.raw)>=0})?"fav":"all"}
  var a=$("auto");a.innerHTML="";
  AUTO.forEach(function(x){
    var b=document.createElement("button");
    b.textContent=x[1];
    b.onclick=function(){send("auto="+x[0])};
    a.appendChild(b);
  });
  renderCats();lastAnim=-2;renderGrid();renderTests();
  $("imgcard").hidden=!entries.some(function(e){return e.raw==="bild"});
  $("livecard").hidden=!entries.some(function(e){return e.raw==="wetter"||e.raw==="digitaluhr"});
}
$("q").oninput=function(){filter=this.value.trim().toLowerCase();renderGrid()};
$("bn").onclick=function(){send("next=1")};
$("bp").onclick=function(){send("prev=1")};
$("bs").onclick=function(){send("step=1")};
$("aub").onclick=function(){send("audio="+(au===0?1:0))};
$("imub").onclick=function(){send("imu="+((imu===1||imu===3)?0:1))};
function view(v2){$("v1").hidden=v2;$("v2").hidden=!v2;window.scrollTo(0,0);try{history.replaceState(null,"",v2?"#einstellungen":location.pathname)}catch(e){}}
$("gear").onclick=function(){view(true)};
$("back").onclick=function(){view(false)};
var br=$("br"),sendT=0;
br.oninput=function(){
  dragging=true;
  $("bv").textContent=br.value+" %";
  var now=Date.now();
  if(now-sendT>150){sendT=now;send("bright="+val(+br.value))}
};
br.onchange=function(){send("bright="+val(+br.value)).then(function(){dragging=false})};
var live=null,lvT=0;
function lvGet(u,post,ms){
  var c=new AbortController(),t=setTimeout(function(){c.abort()},ms||5000);
  return fetch(u,{method:post?"POST":"GET",signal:c.signal,cache:"no-store"}).then(function(r){clearTimeout(t);return r.json()},function(e){clearTimeout(t);throw e});
}
function lvMsg(t,bad){var e=$("lvstat");e.textContent=t;e.style.color=bad?"var(--bad)":""}
function lvInfo(t,bad){var e=$("lvinfo");e.textContent=t;e.style.color=bad?"var(--bad)":""}
function lvRender(j){
  live=j;var w=j.weather,c=j.clock;
  $("lvplace").textContent=w.has_place?w.place:"nicht eingestellt";
  var ft=[[1,"Uhrzeit"],[2,"Datum"],[4,"Temperatur"]];
  var e=$("lvpages");e.innerHTML="";
  ft.forEach(function(x){var b=document.createElement("button");b.textContent=x[1];b.className=(c.pages&x[0])?"on":"";
    b.onclick=function(){var n=c.pages^x[0];if(n)lvSet("pages="+n)};e.appendChild(b)});
  var wo=[["minmax","Tief/Hoch"],["rain","Regen"],["wind","Wind"],["tomorrow","Morgen"]];
  e=$("lvopts");e.innerHTML="";
  wo.forEach(function(x){var b=document.createElement("button");b.textContent=x[1];b.className=w[x[0]]?"on":"";
    b.onclick=function(){lvSet(x[0]+"="+(w[x[0]]?0:1))};e.appendChild(b)});
  segs("lvfx",[[0,"Überblenden"],[3,"Staub"],[4,"Explosion"],[5,"Wirbel"],[6,"Glitch"],[10,"Zufall"]],c.fx,function(v){lvSet("fx="+v)});
  if(!lvT){
    $("lvwp").value=w.wpage;$("lvrf").value=w.refresh;$("lvcp").value=c.cpage;
  }
  $("lvwpv").textContent=$("lvwp").value+" s";$("lvrfv").textContent=$("lvrf").value+" min";$("lvcpv").textContent=$("lvcp").value+" s";
  if(w.ok){
    var d=Math.round(w.age_s/60);
    lvInfo("Aktuell: "+Math.round(w.temp)+" °C, Tief/Hoch "+Math.round(w.tmin)+"/"+Math.round(w.tmax)+" °C, Regen "+w.rain_pct+" %, Wind "+Math.round(w.wind_kmh)+" km/h "+w.wind_dir+(w.tom?(", morgen "+Math.round(w.tom.tmin)+"/"+Math.round(w.tom.tmax)+" °C"):"")+" (vor "+(d<1?"weniger als 1":d)+" min abgerufen)");
  }else if(!w.has_place)lvInfo("Noch kein Ort eingestellt: Name oder Postleitzahl eingeben und suchen.");
  else lvInfo(w.error?("Kein Wetter: "+w.error):"Wetter wird abgerufen …",!!w.error);
}
function lvLoad(){return lvGet("/api/live").then(function(j){lvRender(j)}).catch(function(){})}
function lvSet(q){return lvGet("/api/live/set?"+q,true).then(function(j){if(j.error)lvMsg(j.error,true);else lvRender(j)}).catch(function(){lvMsg("Keine Verbindung zum CubePi75",true)})}
function lvSlider(id,key,unit){
  var r=$(id);
  r.oninput=function(){lvT=1;$(id+"v").textContent=r.value+unit};
  r.onchange=function(){lvSet(key+"="+r.value).then(function(){lvT=0})};
}
lvSlider("lvwp","wpage"," s");lvSlider("lvrf","refresh"," min");lvSlider("lvcp","cpage"," s");
$("lvsearch").onclick=function(){
  var q=$("lvq").value.trim();
  if(q.length<2){lvMsg("Bitte mindestens 2 Zeichen eingeben.",true);return}
  lvMsg("Suche …");$("lvres").innerHTML="";$("lvsearch").disabled=true;
  lvGet("/api/live/search?q="+encodeURIComponent(q),false,30000).then(function(j){
    $("lvsearch").disabled=false;
    if(j.error){lvMsg(j.error,true);return}
    if(!j.results.length){lvMsg("Nichts gefunden. Anderen Namen oder die Postleitzahl probieren.",true);return}
    lvMsg("Ort antippen zum Übernehmen:");
    j.results.forEach(function(p){
      var b=document.createElement("button");b.textContent=p.label;
      b.onclick=function(){
        $("lvres").innerHTML="";
        lvSet("place="+encodeURIComponent(p.label)+"&lat="+p.lat+"&lon="+p.lon);
      };
      $("lvres").appendChild(b);
    });
  }).catch(function(){$("lvsearch").disabled=false;lvMsg("Suche fehlgeschlagen (Zeitüberschreitung oder keine Verbindung)",true)});
};
$("lvq").onkeydown=function(e){if(e.key==="Enter")$("lvsearch").onclick()};
$("lvclear").onclick=function(){$("lvres").innerHTML="";lvSet("clear=1")};
$("lvnow").onclick=function(){lvMsg("Wird abgerufen …");lvGet("/api/live/refresh",true).then(function(j){lvRender(j);setTimeout(lvLoad,4000)}).catch(function(){})};
$("livecard").ontoggle=function(){if(this.open)lvLoad()};
setInterval(function(){if(!$("livecard").hidden&&$("livecard").open&&!lvT)lvLoad()},6000);

var al=null,alT=0,alSig="";
function pad2(n){return(n<10?"0":"")+n}
function fmtT(sec){sec=Math.max(0,Math.ceil(sec));var h=Math.floor(sec/3600),m=Math.floor(sec/60)%60,s=sec%60;return h?(h+":"+pad2(m)+":"+pad2(s)):(pad2(m)+":"+pad2(s))}
function alApi(u){return lvGet(u,true).then(function(j){if(j.error){$("tmmsg").textContent=j.error;$("tmmsg").style.color="var(--bad)"}else{$("tmmsg").textContent="";alRender(j)}}).catch(function(){$("tmmsg").textContent="Keine Verbindung zum CubePi75";$("tmmsg").style.color="var(--bad)"})}
function alLoad(){return lvGet("/api/alarm").then(function(j){alRender(j)}).catch(function(){})}
var DAYS=["Mo","Di","Mi","Do","Fr","Sa","So"];
function alRender(j){
  al=j;var t=j.timer,r=j.ring;
  $("ringbar").hidden=!r.on;
  if(r.on)$("ringtxt").textContent=r.kind===1?"Timer abgelaufen":("Wecker "+pad2(r.h)+":"+pad2(r.m));
  $("tmstat").textContent=t.active?((t.running?"läuft ":"pausiert ")+fmtT(t.left)):(j.snooze>0?("Schlummern: noch "+fmtT(j.snooze)):"kein Timer");
  $("tmctl").hidden=!t.active;
  $("tmpa").textContent=t.running?"Pause":"Weiter";
  var pre=[[60,"1 min"],[180,"3 min"],[300,"5 min"],[600,"10 min"],[900,"15 min"],[1800,"30 min"],[3600,"1 h"]];
  var e=$("tmpre");if(!e.firstChild)pre.forEach(function(x){var b=document.createElement("button");b.textContent=x[1];b.onclick=function(){alApi("/api/timer/start?s="+x[0]+"&view=sanduhr")};e.appendChild(b)});
  var sig=JSON.stringify([j.alarms,j.plans]);
  if(!alT&&sig!==alSig){alSig=sig;
    var L=$("alist");L.innerHTML="";
    j.alarms.forEach(function(a){
      if(!(a.on||a.h!==7||a.m!==0||a.days!==0))return;
      var d=document.createElement("div");d.className="alr";
      var r1=document.createElement("div");r1.className="row";r1.style.marginTop="0";
      var tb=document.createElement("button");tb.textContent=a.on?"An":"Aus";tb.className=a.on?"on":"";tb.style.flex="none";tb.style.minWidth="64px";
      tb.onclick=function(){alApi("/api/alarm/set?i="+a.i+"&on="+(a.on?0:1))};
      var ti=document.createElement("input");ti.type="time";ti.value=pad2(a.h)+":"+pad2(a.m);
      ti.onchange=function(){var p=ti.value.split(":");if(p.length===2)alApi("/api/alarm/set?i="+a.i+"&h="+(+p[0])+"&m="+(+p[1]))};
      var db=document.createElement("button");db.textContent="Löschen";db.className="del";db.style.flex="none";
      db.onclick=function(){alApi("/api/alarm/clear?i="+a.i)};
      r1.appendChild(tb);r1.appendChild(ti);r1.appendChild(db);d.appendChild(r1);
      var sg=document.createElement("div");sg.className="seg";sg.style.marginTop="8px";
      DAYS.forEach(function(n,k){var b=document.createElement("button");b.textContent=n;b.className=(a.days&(1<<k))?"on":"";b.style.padding="6px 10px";
        b.onclick=function(){alApi("/api/alarm/set?i="+a.i+"&days="+(a.days^(1<<k)))};sg.appendChild(b)});
      d.appendChild(sg);
      var hh=document.createElement("div");hh.className="hint";hh.textContent=a.days?"wiederholt an den markierten Tagen":"einmalig (schaltet sich danach aus)";d.appendChild(hh);
      L.appendChild(d);
    });
    plRender(j);
  }
  $("plstat").textContent=j.blank?"Der Würfel ist gerade durch den Zeitplan dunkel.":"";
  segs("sdmode",[[0,"Bunt"],[1,"Schichten"],[2,"Einfarbig"]],j.sand.mode,function(v){alApi("/api/sand/set?mode="+v)});
  if(!alT)$("sdd").value=Math.min(600,j.sand.dur);
  $("sddv").textContent=$("sdd").value+" s";
}
function tmDur(){return Math.max(0,+$("tmm").value||0)*60+Math.max(0,+$("tms").value||0)}
function tmGo(v){var s=tmDur();if(s<1){$("tmmsg").textContent="Bitte eine Dauer eingeben oder oben antippen.";$("tmmsg").style.color="var(--bad)";return}alApi("/api/timer/start?s="+s+"&view="+v)}
$("tmgo").onclick=function(){tmGo("sanduhr")};
$("tmgo2").onclick=function(){tmGo("zahl")};
$("tmpa").onclick=function(){alApi(al&&al.timer.running?"/api/timer/pause":"/api/timer/resume")};
$("tmplus").onclick=function(){alApi("/api/timer/add?s=60")};
$("tmstop").onclick=function(){alApi("/api/timer/stop")};
$("ringok").onclick=function(){alApi("/api/alarm/dismiss")};
$("ringsn").onclick=function(){alApi("/api/alarm/snooze?min=5")};
$("aladd").onclick=function(){
  if(!al)return;
  var free=-1;al.alarms.forEach(function(a){if(free<0&&!(a.on||a.h!==7||a.m!==0||a.days!==0))free=a.i});
  if(free<0){$("tmmsg").textContent="Alle 8 Wecker sind belegt.";$("tmmsg").style.color="var(--bad)";return}
  alApi("/api/alarm/set?i="+free+"&on=1&h=7&m=0&days=31");
};
$("sdd").oninput=function(){alT=1;$("sddv").textContent=$("sdd").value+" s"};
$("sdd").onchange=function(){alApi("/api/sand/set?dur="+$("sdd").value).then(function(){alT=0})};

function plRender(j){
  nightRender(j);
  var L=$("pllist");L.innerHTML="";var used=0;
  j.plans.forEach(function(p){
    if(p.i>=6)return;
    if(!(p.on||p.h!==22||p.m!==0||p.days!==0||p.off||p.bright||p.anim))return;
    used++;
    var d=document.createElement("div");d.className="alr";
    var r1=document.createElement("div");r1.className="row";r1.style.marginTop="0";
    var tb=document.createElement("button");tb.textContent=p.on?"An":"Aus";tb.className=p.on?"on":"";tb.style.flex="none";tb.style.minWidth="64px";
    tb.onclick=function(){alApi("/api/plan/set?i="+p.i+"&on="+(p.on?0:1))};
    var ti=document.createElement("input");ti.type="time";ti.value=pad2(p.h)+":"+pad2(p.m);
    ti.onchange=function(){var q=ti.value.split(":");if(q.length===2)alApi("/api/plan/set?i="+p.i+"&h="+(+q[0])+"&m="+(+q[1]))};
    var db=document.createElement("button");db.textContent="Löschen";db.className="del";db.style.flex="none";
    db.onclick=function(){alApi("/api/plan/clear?i="+p.i)};
    r1.appendChild(tb);r1.appendChild(ti);r1.appendChild(db);d.appendChild(r1);
    var sg=document.createElement("div");sg.className="seg";sg.style.marginTop="8px";
    DAYS.forEach(function(n,k){var b=document.createElement("button");b.textContent=n;b.className=(p.days&(1<<k))?"on":"";b.style.padding="6px 10px";
      b.onclick=function(){alApi("/api/plan/set?i="+p.i+"&days="+(p.days^(1<<k)))};sg.appendChild(b)});
    d.appendChild(sg);
    var hh=document.createElement("div");hh.className="hint";hh.textContent=p.days?"an den markierten Tagen":"jeden Tag";d.appendChild(hh);
    var md=document.createElement("div");md.className="seg";
    [["off","Würfel aus"],["on","Würfel an"]].forEach(function(x){var b=document.createElement("button");b.textContent=x[1];b.className=((x[0]==="off")===!!p.off)?"on":"";
      b.onclick=function(){alApi("/api/plan/set?i="+p.i+"&mode="+x[0])};md.appendChild(b)});
    d.appendChild(md);
    if(!p.off){
      var r3=document.createElement("div");r3.className="row";
      var sb=document.createElement("select");
      [[0,"Helligkeit unverändert"],[10,"10 %"],[25,"25 %"],[50,"50 %"],[75,"75 %"],[100,"100 %"]].forEach(function(x){var o=document.createElement("option");o.value=x[0];o.textContent=x[1];if(x[0]===p.bright)o.selected=true;sb.appendChild(o)});
      sb.onchange=function(){alApi("/api/plan/set?i="+p.i+"&bright="+sb.value)};
      var sa=document.createElement("select");
      var o0=document.createElement("option");o0.value="";o0.textContent="Animation unverändert";sa.appendChild(o0);
      var known=false;
      entries.filter(function(e){return!e.h}).forEach(function(e){var o=document.createElement("option");o.value=e.raw;o.textContent=e.t;if(e.raw===p.anim){o.selected=true;known=true}sa.appendChild(o)});
      if(p.anim&&!known){var ox=document.createElement("option");ox.value=p.anim;ox.textContent=p.anim;ox.selected=true;sa.appendChild(ox)}
      sa.onchange=function(){alApi("/api/plan/set?i="+p.i+"&anim="+encodeURIComponent(sa.value||""))};
      r3.appendChild(sb);r3.appendChild(sa);d.appendChild(r3);
    }
    L.appendChild(d);
  });
  if(!used){var e=document.createElement("div");e.className="hint";e.textContent="Noch keine Regel. Beispiel: 22:00 Würfel aus, 06:30 Würfel an mit Digitaluhr.";L.appendChild(e)}
}

function rot1(d){return d?(((d<<1)&127)|((d>>6)&1)):0}
function nightGet(){
  var o={on:0,h1:22,m1:0,h2:6,m2:30,days:0,bright:0,anim:"",used:false};
  if(!al)return o;
  var a=al.plans[6],b=al.plans[7];
  if(a&&b&&(a.on||b.on||a.off||a.h!==22||b.h!==22||b.anim||b.bright)){
    o.used=true;o.on=(a.on&&b.on)?1:0;o.h1=a.h;o.m1=a.m;o.h2=b.h;o.m2=b.m;o.days=a.days;o.bright=b.bright;o.anim=b.anim;
  }
  return o;
}
function nightSet(o){
  alApi("/api/plan/set?i=6&on="+o.on+"&h="+o.h1+"&m="+o.m1+"&days="+o.days+"&mode=off");
  alApi("/api/plan/set?i=7&on="+o.on+"&h="+o.h2+"&m="+o.m2+"&days="+rot1(o.days)+"&mode=on&bright="+o.bright+"&anim="+encodeURIComponent(o.anim||""));
}
function nightRender(j){
  var o=nightGet();
  $("ntog").textContent=o.on?"Nachtruhe ist an":"Nachtruhe ist aus";$("ntog").className=o.on?"on":"";
  $("noff").value=pad2(o.h1)+":"+pad2(o.m1);$("non").value=pad2(o.h2)+":"+pad2(o.m2);
  var dn=["Mo","Di","Mi","Do","Fr","Sa","So"];
  $("nsent").textContent=o.on?("Der Würfel ist von "+pad2(o.h1)+":"+pad2(o.m1)+" bis "+pad2(o.h2)+":"+pad2(o.m2)+" aus"+(o.days?" (nur an den markierten Abenden).":"."))
    :"Der Würfel läuft rund um die Uhr. Schalte die Nachtruhe ein, damit er nachts dunkel ist.";
  var D=$("ndays");D.innerHTML="";
  dn.forEach(function(n,k){var b=document.createElement("button");b.textContent=n;b.className=(o.days&(1<<k))?"on":"";
    b.onclick=function(){var q=nightGet();q.days^=(1<<k);q.on=1;nightSet(q)};D.appendChild(b)});
  var sb=$("nbr");sb.innerHTML="";
  [[0,"Helligkeit unverändert"],[10,"10 %"],[25,"25 %"],[50,"50 %"],[75,"75 %"],[100,"100 %"]].forEach(function(x){var op=document.createElement("option");op.value=x[0];op.textContent=x[1];if(x[0]===o.bright)op.selected=true;sb.appendChild(op)});
  var sa=$("nan");sa.innerHTML="";
  var o0=document.createElement("option");o0.value="";o0.textContent="Animation unverändert";sa.appendChild(o0);
  var known=false;
  entries.filter(function(e){return!e.h}).forEach(function(e){var op=document.createElement("option");op.value=e.raw;op.textContent=e.t;if(e.raw===o.anim){op.selected=true;known=true}sa.appendChild(op)});
  if(o.anim&&!known){var ox=document.createElement("option");ox.value=o.anim;ox.textContent=o.anim;ox.selected=true;sa.appendChild(ox)}
}
function nightTime(id,hk,mk){
  $(id).onchange=function(){var q=$(id).value.split(":");if(q.length!==2)return;var o=nightGet();o[hk]=+q[0];o[mk]=+q[1];o.on=1;nightSet(o)};
}
nightTime("noff","h1","m1");nightTime("non","h2","m2");
$("ntog").onclick=function(){var o=nightGet();o.on=o.on?0:1;nightSet(o)};
$("nbr").onchange=function(){var o=nightGet();o.bright=+$("nbr").value;nightSet(o)};
$("nan").onchange=function(){var o=nightGet();o.anim=$("nan").value;nightSet(o)};
$("nightcard").ontoggle=function(){if(this.open)alLoad()};
$("pladd").onclick=function(){
  if(!al)return;
  var free=-1;al.plans.forEach(function(p){if(free<0&&p.i<6&&!(p.on||p.h!==22||p.m!==0||p.days!==0||p.off||p.bright||p.anim))free=p.i});
  if(free<0){$("tmmsg").textContent="Alle 6 Regeln sind belegt.";$("tmmsg").style.color="var(--bad)";return}
  alApi("/api/plan/set?i="+free+"&on=1&h=22&m=0&days=0&mode=off");
};
$("plancard").ontoggle=function(){if(this.open)alLoad()};
$("timercard").ontoggle=function(){if(this.open)alLoad()};
setInterval(function(){if(!alT)alLoad()},3000);
setInterval(function(){if(($("timercard").open||$("plancard").open||$("nightcard").open)&&!alT)alLoad()},1000);
function start(){
  get("/api/list").then(function(l){
    names=l;build();
    return get("/api/state",{cache:"no-store"});
  }).then(function(s){lid=s.lid===undefined?null:s.lid;err(false);show(s);setInterval(poll,2000)})
  .catch(function(){err(true);setTimeout(start,3000)});
}
if(location.hash==="#einstellungen")view(true);
start();
loadImgs();
</script></body></html>
)HTML";
