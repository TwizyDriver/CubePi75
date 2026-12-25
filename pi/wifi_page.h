// WLAN-Seite des Wuerfels (eine Datei, ohne externe Ressourcen): Netze suchen, verbinden, vergessen. Gehoert zu cube-net.sh.
#pragma once

static const char kWifiPage[] = R"HTML(<!doctype html>
<html lang="de"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>CubePi75 · WLAN</title>
<link rel="icon" type="image/svg+xml" href="/favicon.svg">
<style>
:root{color-scheme:dark;--bg:#0e1116;--card:#171c24;--line:#2a3340;--fg:#e8edf3;--mut:#8a96a6;--on:#1f6feb;--ok:#2ea043;--bad:#da3633}
*{box-sizing:border-box;-webkit-tap-highlight-color:transparent}
body{margin:0 auto;max-width:640px;padding:12px 12px 40px;background:var(--bg);color:var(--fg);font:16px/1.3 system-ui,sans-serif}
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
.net{display:flex;align-items:center;gap:10px;padding:12px 4px;border-top:1px solid var(--line);cursor:pointer}
.net:first-child{border-top:0}
.net .n{flex:1;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
.net .s{color:var(--mut);font-size:13px;white-space:nowrap}
.bars{display:inline-flex;gap:2px;align-items:flex-end;height:16px}
.bars i{display:block;width:4px;background:#3a4656;border-radius:1px}
.bars i.f{background:#7ee787}
input[type=text],input[type=password]{width:100%;min-height:46px;background:#0e1116;color:var(--fg);border:1px solid var(--line);border-radius:10px;padding:8px 10px;font:inherit;margin:6px 0}
.row{display:flex;gap:8px;margin-top:6px}
.row>*{flex:1}
label.chk{display:flex;align-items:center;gap:8px;color:var(--mut);font-size:14px;margin:4px 0}
#note{color:var(--mut);font-size:13px;margin-top:8px}
#err{background:#5a1f1f;color:#ffd7d7;border-radius:10px;padding:10px;margin:8px 0}
</style></head><body>
<div style="display:flex;align-items:center;justify-content:space-between;margin:2px 0 6px"><img src="/logo.svg" alt="CubePi75" style="height:38px;width:auto;display:block"><a href="/">◀ Steuerung</a></div>
<div id="err" hidden>Keine Verbindung zum CubePi75. Wenn du gerade ein WLAN gewählt hast, ist das normal: der Hotspot ist kurz weg.</div>
<h1>Zustand</h1>
<div class="card"><div id="st">…</div><div id="info"></div><div id="res"></div></div>
<h1>Netze in Reichweite</h1>
<div class="card">
  <div id="nets"><div class="s">…</div></div>
  <div class="row"><button id="scan">Neu suchen</button></div>
  <div id="note"></div>
</div>
<div class="card" id="form" hidden>
  <div id="fname" style="font-weight:650"></div>
  <div id="fsec" class="s" style="color:var(--mut);font-size:14px"></div>
  <input id="fssid" type="text" placeholder="Netzname" autocapitalize="none" autocomplete="off" spellcheck="false" hidden>
  <input id="fpw" type="password" placeholder="Passwort" autocapitalize="none" autocomplete="off">
  <label class="chk"><input id="fshow" type="checkbox"> Passwort anzeigen</label>
  <label class="chk" id="fhidw" hidden><input id="fhid" type="checkbox"> verstecktes Netz</label>
  <div class="row"><button id="fcancel">Abbrechen</button><button id="fgo" class="go">Verbinden</button></div>
</div>
<h1>Anderes Netz</h1>
<div class="card"><div class="row"><button id="manual">Name selbst eingeben</button></div></div>
<h1>Gespeicherte Netze</h1>
<div class="card"><div id="saved"></div></div>
<script>
var $=function(i){return document.getElementById(i)};
var cur=null,pending=false,sel=null;
function esc(t){var d=document.createElement("div");d.textContent=t;return d.innerHTML}
function api(body){
  return fetch("/api/wlan",{method:"POST",headers:{"Content-Type":"application/x-www-form-urlencoded"},body:body}).then(function(r){return r.json()});
}
function enc(o){return Object.keys(o).map(function(k){return encodeURIComponent(k)+"="+encodeURIComponent(o[k])}).join("&")}
function bars(sig){
  var n=sig>=75?4:sig>=55?3:sig>=35?2:1,h="";
  for(var i=1;i<=4;i++)h+='<i class="'+(i<=n?"f":"")+'" style="height:'+(4+i*3)+'px"></i>';
  return '<span class="bars">'+h+'</span>';
}
function show(s){
  cur=s;
  var hot=s.status==="hotspot",ok=s.status==="verbunden";
  $("st").textContent=!s.available?"cube-net ist nicht eingerichtet":ok?"Verbunden":hot?"Hotspot aktiv (kein WLAN)":"Suche …";
  $("st").style.color=ok?"#7ee787":hot?"#ffa657":"";
  $("info").textContent=s.info||"";
  var r=s.result||"",k=r.split(" ")[0],t=r.substring(k.length+1);
  var cls=k==="ok"?"ok":k==="fehler"?"bad":k==="verbinde"||k==="info"?"run":"";
  var txt=k==="verbinde"?"Verbinde mit "+t+" …":k==="ok"?"✓ "+t:k==="fehler"?"✗ "+t:t;
  $("res").className=cls;$("res").textContent=r?txt:"";
  $("note").textContent=hot?"Hotspot-Betrieb: Die Liste stammt vom letzten Suchlauf. „Neu suchen“ schaltet den Hotspot für etwa 10 s ab, das Handy verbindet sich danach von selbst neu.":"";
  var h="";
  (s.nets||[]).forEach(function(n,i){
    h+='<div class="net" data-i="'+i+'"><div class="n">'+esc(n.ssid)+'</div><div class="s">'+(n.sec?"🔒 ":"")+'</div>'+bars(n.sig)+'</div>';
  });
  $("nets").innerHTML=h||'<div class="s" style="color:var(--mut)">Keine Netze gefunden. „Neu suchen“ drücken.</div>';
  Array.prototype.forEach.call(document.querySelectorAll(".net"),function(e){e.onclick=function(){choose(cur.nets[+e.getAttribute("data-i")])}});
  var sv="";
  (s.saved||[]).forEach(function(n,i){
    sv+='<div class="net" style="cursor:default"><div class="n">'+esc(n)+'</div><button data-f="'+i+'">Vergessen</button></div>';
  });
  $("saved").innerHTML=sv||'<div style="color:var(--mut)">keine</div>';
  Array.prototype.forEach.call(document.querySelectorAll("button[data-f]"),function(b){
    b.onclick=function(){
      var nm=cur.saved[+b.getAttribute("data-f")];
      if(confirm("„"+nm+"“ vergessen?"))api(enc({act:"forget",name:nm})).then(poll);
    }
  });
  $("scan").disabled=s.busy||!s.available;
}
function choose(n){
  sel=n;
  $("form").hidden=false;
  $("fname").textContent=n.ssid;
  $("fsec").textContent=n.sec?"gesichert ("+n.sec+")":"offenes Netz";
  $("fssid").hidden=true;$("fhidw").hidden=true;
  $("fpw").hidden=!n.sec;$("fshow").parentNode.hidden=!n.sec;
  $("fpw").value="";$("fpw").type="password";$("fshow").checked=false;
  $("form").scrollIntoView({behavior:"smooth"});
  if(n.sec)$("fpw").focus();
}
$("manual").onclick=function(){
  sel={manual:true};
  $("form").hidden=false;
  $("fname").textContent="Anderes Netz";$("fsec").textContent="";
  $("fssid").hidden=false;$("fssid").value="";$("fhidw").hidden=false;$("fhid").checked=false;
  $("fpw").hidden=false;$("fshow").parentNode.hidden=false;
  $("fpw").value="";$("fpw").type="password";$("fshow").checked=false;
  $("form").scrollIntoView({behavior:"smooth"});$("fssid").focus();
};
$("fshow").onchange=function(){$("fpw").type=$("fshow").checked?"text":"password"};
$("fcancel").onclick=function(){$("form").hidden=true;sel=null};
$("fgo").onclick=function(){
  if(!sel)return;
  var ssid=sel.manual?$("fssid").value:sel.ssid;
  var pw=$("fpw").hidden?"":$("fpw").value;
  if(!ssid){alert("Bitte den Netznamen eingeben.");return}
  if(pw&&(pw.length<8||pw.length>63)){alert("Das Passwort muss 8 bis 63 Zeichen haben.");return}
  $("fgo").disabled=true;
  api(enc({act:"connect",ssid:ssid,password:pw,hidden:(sel.manual&&$("fhid").checked)?"1":"0"})).then(function(r){
    $("fgo").disabled=false;
    if(!r.ok){alert(r.error);return}
    $("form").hidden=true;sel=null;
    $("res").className="run";
    $("res").textContent="Auftrag gesendet. Das Handy verliert jetzt kurz die Verbindung zum Hotspot.";
    alert("Verbinde mit „"+ssid+"“.\n\nBei Erfolg zeigt der CubePi75 das grüne WLAN-Symbol, der Hotspot ist dann aus. Danach erreichst du ihn im Heimnetz unter http://Cube75.local\n\nBei einem Fehler ist der Hotspot nach etwa 20 bis 40 s wieder da. Dann das Handy neu verbinden und diese Seite öffnen: oben steht der Grund.");
  }).catch(function(){});
};
$("scan").onclick=function(){
  if(cur&&cur.status==="hotspot"&&!confirm("Für die Suche wird der Hotspot kurz abgeschaltet (ca. 10 s). Fortfahren?"))return;
  api(enc({act:"scan"})).then(function(r){if(!r.ok)alert(r.error);poll()}).catch(function(){});
};
function poll(){
  fetch("/api/wlan",{cache:"no-store"}).then(function(r){return r.json()}).then(function(s){$("err").hidden=true;show(s)}).catch(function(){$("err").hidden=false});
}
poll();setInterval(poll,3000);
</script></body></html>
)HTML";
