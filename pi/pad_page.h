// Controller-Seite des Wuerfels (eine Datei, ohne externe Ressourcen): Bluetooth-Controller suchen, koppeln, verbinden, vergessen. Gehoert zu cube-pad.sh.
#pragma once

static const char kPadPage[] = R"HTML(<!doctype html>
<html lang="de"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>CubePi75 · Controller</title>
<link rel="icon" type="image/svg+xml" href="/favicon.svg">
<style>
:root{color-scheme:dark;--bg:#0e1116;--card:#171c24;--line:#2a3340;--fg:#e8edf3;--mut:#8a96a6;--on:#1f6feb}
*{box-sizing:border-box;-webkit-tap-highlight-color:transparent}
body{margin:0 auto;max-width:640px;padding:12px 12px 40px;background:var(--bg);color:var(--fg);font:16px/1.35 system-ui,sans-serif}
a{color:#79b8ff;text-decoration:none}
h1{font-size:15px;font-weight:600;color:var(--mut);margin:14px 2px 6px}
.card{background:var(--card);border-radius:12px;padding:12px;margin:8px 0}
#st{font-size:20px;font-weight:650}
#info{color:var(--mut);font-size:14px;margin-top:2px;min-height:1.3em}
#res{margin-top:8px;font-size:15px;min-height:1.2em}
.ok{color:#7ee787}.bad{color:#ff9b97}.run{color:#e3b341}
button{min-height:46px;background:var(--card);color:var(--fg);border:1px solid var(--line);border-radius:10px;padding:8px 12px;font:inherit}
button:active{filter:brightness(1.4)}
button.go{background:var(--on);border-color:var(--on);font-weight:600}
button:disabled{opacity:.5}
.dev{display:flex;align-items:center;gap:10px;padding:10px 2px;border-top:1px solid var(--line)}
.dev:first-child{border-top:0}
.dev .n{flex:1;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
.dev .s{color:var(--mut);font-size:13px}
ol{margin:6px 0 0 20px;padding:0;color:var(--mut);font-size:14px}
li{margin:3px 0}
.keys{display:flex;flex-wrap:wrap;gap:6px;margin-top:8px}
.keys span{min-width:44px;text-align:center;padding:4px 8px;border-radius:8px;background:#222a35;color:var(--mut);font-size:13px}
.keys span.d{background:var(--on);color:#fff}
.sw{position:relative;width:54px;height:32px;flex:none}
.sw input{opacity:0;width:100%;height:100%;margin:0;position:absolute;z-index:1}
.sw span{position:absolute;inset:0;border-radius:16px;background:#3a4452;transition:.15s}
.sw span:after{content:'';position:absolute;left:3px;top:3px;width:26px;height:26px;border-radius:50%;background:#fff;transition:.15s}
.sw input:checked+span{background:var(--on)}
.sw input:checked+span:after{left:25px}
.sw input:disabled+span{opacity:.5}
</style></head><body>
<p><a href="/">&larr; zurück</a></p>
<div class="card"><div id="st">…</div><div id="info"></div>
<div class="keys" id="keys"></div>
<div id="last" class="s" style="color:var(--mut);font-size:13px;margin-top:6px"></div></div>
<div class="card" style="display:flex;align-items:center;gap:12px"><div style="flex:1"><div style="font-weight:650">Bluetooth</div><div id="btinfo" style="color:var(--mut);font-size:14px">…</div></div><label class="sw"><input type="checkbox" id="bt" disabled><span></span></label></div>
<h1>Controller koppeln</h1>
<div class="card">
<ol>
<li>8BitDo SN30 Pro: <b>Start + B</b> zum Einschalten (D-Input-Modus, LED 1 blinkt), danach die <b>Pair-Taste</b> oben 3 Sekunden halten, bis die LEDs von links nach rechts laufen.</li>
<li>Hier auf <b>Suchen</b> tippen und bei dem Controller <b>Koppeln</b> wählen.</li>
<li>Danach verbindet er sich nach dem Einschalten (Start) von selbst wieder.</li>
</ol>
<div style="margin-top:10px"><button class="go" id="scan">Suchen (12 s)</button></div>
<div id="res"></div></div>
<h1>Gefundene Geräte</h1>
<div class="card" id="devs"><div class="s" style="color:var(--mut)">noch nichts gesucht</div></div>
<div id="othw" style="display:none"><button id="oth">Andere Bluetooth-Geräte anzeigen</button></div>
<div class="card" style="color:var(--mut);font-size:14px">In den Spielen steuert das Steuerkreuz (oder der linke Stick), die großen Tasten sind die Aktionen, <b>L/R</b> wechselt die Fläche, <b>Start</b> schaltet die nächste Animation, <b>Select</b> die vorige.</div>
<script>
var $=function(i){return document.getElementById(i)};
var showAll=false,last=null,btUntil=0;
var KEYS=[[1,"unten"],[2,"rechts"],[4,"oben"],[8,"links"],[16,"L"],[32,"R"],[64,"Start"],[128,"Select"],[256,"◀"],[512,"▶"],[1024,"▲"],[2048,"▼"]];
function api(act,mac){
  var b="act="+act+(mac?"&mac="+encodeURIComponent(mac):"");
  var x=new XMLHttpRequest();x.open("POST","/api/pad");x.setRequestHeader("Content-Type","application/x-www-form-urlencoded");
  x.onload=function(){try{var j=JSON.parse(x.responseText);if(!j.ok){$("res").className="res bad";$("res").textContent=j.error||"Fehler"}}catch(e){}poll()};
  x.onerror=function(){$("res").className="bad";$("res").textContent="Keine Verbindung zum Würfel"};
  x.send(b);
}
function render(j){
  last=j;
  $("st").textContent=j.on?"Controller verbunden":"Kein Controller verbunden";
  $("st").style.color=j.on?"#7ee787":"";
  $("info").textContent=j.on?j.name:(j.setup?"Einschalten (Start-Taste) oder unten koppeln":"cube-pad.sh fehlt");
  var k=$("keys");k.innerHTML="";
  if(j.on)KEYS.forEach(function(e){var s=document.createElement("span");s.textContent=e[1];if(j.held&e[0])s.className="d";k.appendChild(s)});
  $("last").textContent=j.on&&j.last?"Zuletzt gedrückte Taste: Code 0x"+j.last.toString(16)+" (zur Fehlersuche)":"";
  var r=j.result||"",w=r.split(" ")[0],t=r.substring(w.length+1);
  $("res").className=w==="ok"?"ok":(w==="fehler"?"bad":"run");
  $("res").textContent=t;
  if(Date.now()>btUntil||!j.busy){$("bt").checked=j.bt===1}
  $("bt").disabled=j.bt<0||j.busy||!j.setup;
  $("btinfo").textContent=j.bt<0?"Kein Bluetooth-Adapter im Pi (config.txt: dtoverlay=disable-bt entfernen)":(j.bt===1?"eingeschaltet":"ausgeschaltet – Controller und Koppeln gehen erst nach dem Einschalten");
  $("scan").disabled=j.busy||!j.setup||j.bt!==1;
  var d=$("devs");d.innerHTML="";
  var n=0,hid=0;
  j.devices.forEach(function(v){
    if(!v.pad&&!v.paired&&!showAll){hid++;return}
    n++;
    var row=document.createElement("div");row.className="dev";
    var nm=document.createElement("div");nm.className="n";nm.textContent=v.name||v.mac;row.appendChild(nm);
    var s=document.createElement("div");s.className="s";s.textContent=v.connected?"verbunden":(v.paired?"gekoppelt":(v.pad?"Controller":""));row.appendChild(s);
    function btn(txt,act,go){var b=document.createElement("button");b.textContent=txt;if(go)b.className="go";b.disabled=j.busy;b.onclick=function(){api(act,v.mac)};row.appendChild(b)}
    if(!v.paired)btn("Koppeln","pair",true);
    else{if(!v.connected)btn("Verbinden","connect",true);btn("Vergessen","forget",false)}
    d.appendChild(row);
  });
  if(!n)d.innerHTML='<div class="s" style="color:var(--mut)">'+(j.devices.length?"Nur andere Geräte gefunden (Knopf unten)":"noch nichts gefunden")+'</div>';
  $("othw").style.display=hid?"block":"none";
}
$("oth").onclick=function(){showAll=true;if(last)render(last)};
$("scan").onclick=function(){api("scan")};
$("bt").onchange=function(){btUntil=Date.now()+8000;api(this.checked?"bt_on":"bt_off")};
function poll(){
  var x=new XMLHttpRequest();x.open("GET","/api/pad");
  x.onload=function(){try{render(JSON.parse(x.responseText))}catch(e){}};
  x.send();
}
poll();setInterval(poll,1000);
</script></body></html>
)HTML";
