// Firmware-Seite des Wuerfels (eine Datei, ohne externe Ressourcen): Version anzeigen, Zip-Datei der Pi-Software hochladen und
// den Fortschritt (Hochladen, Pruefen, Bauen, Neustart) verfolgen. Gehoert zu cube-update.sh.
#pragma once

static const char kFwPage[] = R"HTML(<!doctype html>
<html lang="de"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>CubePi75 · Firmware</title>
<link rel="icon" type="image/svg+xml" href="/favicon.svg">
<style>
:root{color-scheme:dark;--bg:#0e1116;--card:#171c24;--line:#2a3340;--fg:#e8edf3;--mut:#8a96a6;--on:#1f6feb}
*{box-sizing:border-box;-webkit-tap-highlight-color:transparent}
body{margin:0 auto;max-width:640px;padding:12px 12px 40px;background:var(--bg);color:var(--fg);font:16px/1.3 system-ui,sans-serif}
a{color:#79b8ff;text-decoration:none}
h1{font-size:15px;font-weight:600;color:var(--mut);margin:14px 2px 6px}
.card{background:var(--card);border-radius:12px;padding:12px;margin:8px 0}
#ver{font-size:26px;font-weight:700}
.mut{color:var(--mut);font-size:14px}
button{min-height:46px;width:100%;background:var(--card);color:var(--fg);border:1px solid var(--line);border-radius:10px;padding:8px 12px;font:inherit}
button.go{background:var(--on);border-color:var(--on);font-weight:600}
button:disabled{opacity:.5}
input[type=file]{width:100%;margin:6px 0;color:var(--mut)}
.bar{height:14px;background:#0e1116;border:1px solid var(--line);border-radius:8px;overflow:hidden;margin:10px 0 6px}
.bar>i{display:block;height:100%;width:0;background:#e3b341;transition:width .4s}
#msg{font-size:17px;font-weight:600;min-height:1.3em}
.ok{color:#7ee787}.bad{color:#ff9b97}.run{color:#e3b341}
</style></head><body>
<div style="display:flex;align-items:center;justify-content:space-between;margin:2px 0 6px"><img src="/logo.svg" alt="CubePi75" style="height:38px;width:auto;display:block"><a href="/">◀ Steuerung</a></div>
<h1>Installierte Firmware</h1>
<div class="card"><div id="ver">…</div><div class="mut" id="sub"></div></div>
<h1>Neue Firmware</h1>
<div class="card" id="up">
  <div class="mut">Zip-Datei der Pi-Software wählen (z. B. pitest.zip). Der CubePi75 baut sie selbst und zeigt den Fortschritt als Prozentzahl. Dauer: Sekunden bis wenige Minuten, bei Fehlern bleibt die alte Version.</div>
  <input id="file" type="file" accept=".zip,application/zip">
  <button id="go" class="go" disabled>Hochladen und installieren</button>
</div>
<div class="card" id="prog" hidden>
  <div id="msg">…</div>
  <div class="bar"><i id="b"></i></div>
  <div class="mut" id="pt"></div>
</div>
<div id="sys" hidden>
<h1>System</h1>
<div class="card">
  <div class="mut">Den Pi sauber herunterfahren, bevor der Strom getrennt wird (schont die SD-Karte), oder neu starten.</div>
  <div style="display:flex;gap:10px;margin:8px 0 4px">
    <button id="pbo" class="go" style="background:#da3633;border-color:#da3633;flex:1">Herunterfahren</button>
    <button id="pbr" style="flex:1">Neustart</button>
  </div>
  <div id="pm" style="font-size:16px;font-weight:600;min-height:1.3em"></div>
</div>
</div>
<div class="mut" id="dbg" style="margin:8px 0;font-size:11px;opacity:.6"></div>
<script>
var $=function(i){return document.getElementById(i)};
var oldVer=null,busy=false,watching=false,lostSince=0,clickT=0;
var NAMES={upload:"Hochladen",check:"Prüfen",build:"Bauen",swap:"Einsetzen",restart:"Neustart",done:"Fertig",error:"Fehler"};
function show(s){
  $("ver").textContent="Version "+s.ver;
  $("sys").hidden=!s.power;
  $("sub").textContent=s.available?"":"Update-Skript fehlt auf dem CubePi75";
  var ph=s.phase;
  if(!watching&&!s.running)return;
  $("prog").hidden=false;
  var run=s.running;
  $("msg").className=ph==="error"?"bad":ph==="done"?"ok":"run";
  $("msg").textContent=(NAMES[ph]||ph)+(s.text?": "+s.text:"");
  $("b").style.width=s.pct+"%";
  $("b").style.background=ph==="error"?"#da3633":ph==="done"?"#2ea043":"#e3b341";
  $("pt").textContent=s.pct+" %";
  if(ph==="done"){
    if(oldVer!==null&&s.ver===oldVer)$("pt").textContent="100 % (Version unverändert: "+s.ver+")";
    watching=false;busy=false;$("go").disabled=!$("file").files.length;
  }
  if(ph==="error"){watching=false;busy=false;$("go").disabled=!$("file").files.length}
}
var inflight=0,wasLost=false;
function poll(){
  // nie mehrere Abfragen gleichzeitig; eine haengende (Neustart, Verbindung weg) nach 4 s abbrechen, sonst blockiert sie alle weiteren
  if(inflight&&Date.now()-inflight<6000)return;
  inflight=Date.now();
  var ac=window.AbortController?new AbortController():null;
  var to=setTimeout(function(){if(ac)ac.abort()},4000);
  function end(){clearTimeout(to);inflight=0}
  fetch("/api/fw?t="+Date.now(),{cache:"no-store",signal:ac?ac.signal:undefined}).then(function(r){return r.json()}).then(function(s){
    end();
    if(lostSince)wasLost=true;
    lostSince=0;if(oldVer===null)oldVer=s.ver;
    $("dbg").textContent="Abfrage "+new Date().toLocaleTimeString()+": "+s.phase+" "+s.pct+" %, Alter "+s.age+" s, Version "+s.ver+(watching?", beobachte":"");
    // "fertig"/"Fehler" von einem frueheren Update (Datei liegt noch da) ist nicht unser Ergebnis: ignorieren
    if(watching&&(s.phase==="done"||s.phase==="error")&&s.age*1000>Date.now()-clickT+2500)return;
    // Statusdatei nach dem Neustart weg (z. B. Strom aus/an), aber neue Version laeuft: das Update ist fertig
    if(watching&&!s.running&&s.phase!=="error"&&s.phase!=="done"){
      if(wasLost&&s.ver!==oldVer)s={ver:s.ver,phase:"done",pct:100,text:"Version "+s.ver,running:false,available:s.available,age:0};
      else if(s.phase==="none")return;
    }
    show(s);
  }).catch(function(){
    end();
    // beim Neustart ist der CubePi75 etwa 10 bis 30 s nicht erreichbar
    if(watching){
      if(!lostSince)lostSince=Date.now();
      $("prog").hidden=false;$("msg").className="run";$("msg").textContent="Neustart: CubePi75 startet neu …";
      if(Date.now()-lostSince>120000){$("msg").className="bad";$("msg").textContent="CubePi75 antwortet nicht mehr. Bitte Strom aus/an und Seite neu laden.";watching=false}
    }
  });
}
$("file").onchange=function(){$("go").disabled=busy||!$("file").files.length};
$("go").onclick=function(){
  var f=$("file").files[0];if(!f)return;
  if(!confirm("Firmware „"+f.name+"“ installieren? Der CubePi75 startet danach neu."))return;
  clickT=Date.now();busy=true;watching=true;$("go").disabled=true;$("prog").hidden=false;
  $("msg").className="run";$("msg").textContent="Hochladen …";$("b").style.width="0";$("b").style.background="#e3b341";
  var x=new XMLHttpRequest();
  x.open("POST","/api/fw/up");
  x.setRequestHeader("Content-Type","application/octet-stream");
  x.upload.onprogress=function(e){if(e.lengthComputable){var p=Math.round(100*e.loaded/e.total);$("pt").textContent="Hochladen "+p+" %";$("b").style.width=(p/10)+"%"}};
  x.onload=function(){
    var r=null;try{r=JSON.parse(x.responseText)}catch(e){}
    if(!r||!r.ok){busy=false;watching=false;$("go").disabled=false;$("msg").className="bad";$("msg").textContent="Fehler: "+(r&&r.error?r.error:"Antwort fehlt");}
  };
  x.onerror=function(){busy=false;watching=false;$("go").disabled=false;$("msg").className="bad";$("msg").textContent="Upload fehlgeschlagen (Verbindung weg?)"};
  x.send(f);
};
var pwrAct="",pwrLost=0;
function power(act){
  if(!confirm(act==="shutdown"?"CubePi75 jetzt herunterfahren? Danach erst nach etwa 20 s den Strom trennen.":"CubePi75 jetzt neu starten?"))return;
  $("pbo").disabled=true;$("pbr").disabled=true;
  $("pm").className="run";$("pm").textContent="Sende Befehl …";
  var x=new XMLHttpRequest();x.open("POST","/api/power");x.setRequestHeader("Content-Type","text/plain");
  x.onload=function(){
    var r=null;try{r=JSON.parse(x.responseText)}catch(e){}
    if(r&&r.ok){pwrAct=act;pwrLost=0;$("pm").textContent=act==="shutdown"?"Fährt herunter …":"Startet neu …"}
    else{$("pbo").disabled=false;$("pbr").disabled=false;$("pm").className="bad";$("pm").textContent="Fehler: "+(r&&r.error?r.error:"Antwort fehlt")}
  };
  x.onerror=function(){$("pbo").disabled=false;$("pbr").disabled=false;$("pm").className="bad";$("pm").textContent="Keine Verbindung zum CubePi75"};
  x.send(act);
}
$("pbo").onclick=function(){power("shutdown")};
$("pbr").onclick=function(){power("reboot")};
function pwrTick(){
  if(!pwrAct)return;
  var ac=window.AbortController?new AbortController():null;
  var to=setTimeout(function(){if(ac)ac.abort()},3000);
  fetch("/api/fw?t="+Date.now(),{cache:"no-store",signal:ac?ac.signal:undefined}).then(function(r){return r.json()}).then(function(s){
    clearTimeout(to);
    if(pwrLost&&pwrAct==="reboot"){pwrAct="";$("pm").className="ok";$("pm").textContent="CubePi75 läuft wieder (Version "+s.ver+")";$("pbo").disabled=false;$("pbr").disabled=false}
  }).catch(function(){
    clearTimeout(to);
    if(!pwrLost)pwrLost=Date.now();
    if(pwrAct==="shutdown"){pwrAct="";$("pm").className="ok";$("pm").textContent="Heruntergefahren. Noch etwa 20 s warten, dann kann der Strom getrennt werden."}
    else if(Date.now()-pwrLost>120000){pwrAct="";$("pm").className="bad";$("pm").textContent="CubePi75 antwortet nicht. Bitte Strom aus/an.";$("pbo").disabled=false;$("pbr").disabled=false}
  });
}
setInterval(pwrTick,2000);
poll();setInterval(poll,1500);
</script></body></html>
)HTML";
