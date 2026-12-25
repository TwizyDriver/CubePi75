// Webseite fuer die Handy-Bedienung (eine Datei, ohne externe Ressourcen). Wird vom ESP unter "/" ausgeliefert.
#pragma once

static const char kWebPage[] = R"HTML(<!doctype html>
<html lang="de"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>CubePi75</title>
<link rel="icon" type="image/svg+xml" href="/favicon.svg">
<style>
:root{color-scheme:dark;--bg:#0e1116;--card:#171c24;--line:#2a3340;--fg:#e8edf3;--mut:#8a96a6;--on:#1f6feb}
*{box-sizing:border-box;-webkit-tap-highlight-color:transparent}
body{margin:0 auto;max-width:640px;padding:12px 12px 40px;background:var(--bg);color:var(--fg);font:16px/1.3 system-ui,sans-serif}
.top{display:flex;align-items:center;justify-content:space-between;margin:2px 4px 6px}
.logo{height:38px;width:auto;display:block}
h1{font-size:15px;font-weight:600;color:var(--mut);margin:6px 2px}
.card{background:var(--card);border-radius:12px;padding:12px;margin:8px 0}
#now{font-size:22px;font-weight:650}
#sub{color:var(--mut);font-size:14px;margin-top:2px;min-height:1.3em}
.row{display:flex;gap:8px;margin:8px 0}
button{flex:1;min-height:48px;background:var(--card);color:var(--fg);border:1px solid var(--line);border-radius:10px;padding:8px 6px;font:inherit}
button:active{filter:brightness(1.4)}
button.on{background:var(--on);border-color:var(--on);font-weight:600}
.lab{display:flex;justify-content:space-between;color:var(--mut);font-size:14px}
input[type=range]{width:100%;height:44px;margin:4px 0 0}
#grid{display:grid;grid-template-columns:repeat(2,1fr);gap:8px}
#grid button{min-height:44px;font-size:15px}
#auto button{font-size:14px;white-space:nowrap;padding:8px 2px}
#err{background:#5a1f1f;color:#ffd7d7;border-radius:10px;padding:10px;margin:8px 0}
[hidden]{display:none!important}
details.card>summary{font-size:17px;font-weight:600;cursor:pointer;min-height:28px}
.seg{display:flex;flex-wrap:wrap;gap:6px;margin:8px 0}
.seg button{flex:1 1 40%;min-height:40px;font-size:14px}
.hint{color:var(--mut);font-size:13px;min-height:1.3em;margin:2px 0 6px}
#imgs{display:grid;grid-template-columns:repeat(3,1fr);gap:8px;margin:10px 0}
.it{background:var(--bg);border:2px solid var(--line);border-radius:10px;padding:4px;text-align:center;font-size:12px;color:var(--mut);overflow:hidden}
.it.on{border-color:var(--on);color:var(--fg)}
.it img{width:100%;aspect-ratio:1;object-fit:contain;image-rendering:pixelated;background:#000;border-radius:6px;display:block}
.it span{display:block;white-space:nowrap;overflow:hidden;text-overflow:ellipsis;margin-top:3px}
input[type=text]{width:100%;min-height:44px;background:var(--bg);color:var(--fg);border:1px solid var(--line);border-radius:10px;padding:8px 10px;font:inherit}
button.del{color:#ff9b9b}
#ist{min-height:1.3em;font-size:14px;margin:4px 0}
#ist.bad{color:#ff9b9b}
</style></head><body>
<div id="err" hidden>Keine Verbindung zum CubePi75</div>
<div class="top"><img class="logo" src="/logo.svg" alt="CubePi75"><span style="font-size:14px"><a href="/firmware" style="color:#79b8ff;text-decoration:none">Firmware</a> &nbsp;·&nbsp; <a href="/wlan" style="color:#79b8ff;text-decoration:none">WLAN ▶</a></span></div>
<div class="card"><div id="now">…</div><div id="sub"></div></div>
<div class="row"><button id="bp">◀ Zurück</button><button id="bs">Schritt</button><button id="bn">Weiter ▶</button></div>
<div class="card">
<div class="lab"><span>Helligkeit</span><span id="bv"></span></div>
<input id="br" type="range" min="0" max="100" step="1" value="50">
</div>
<div class="card">
<div class="lab"><span>Auto-Wechsel</span><span id="av"></span></div>
<div class="row" id="auto"></div>
</div>
<div class="card" id="imucard" hidden><div class="lab"><span>Lagesensor (IMU)</span><span id="iv"></span></div>
<div class="row"><button id="imub">…</button></div></div>
<div class="card" id="aucard" hidden><div class="lab"><span>Musik-Eingang</span><span id="av2"></span></div>
<div class="row"><button id="aub">…</button></div></div>
<details class="card" id="imgcard"><summary>Eigene Bilder und Logos</summary>
<div class="hint" style="margin-top:8px">Bild oder GIF hochladen. Es erscheint als Animation „Eigene Bilder“ und wird beim Hochladen gleich gezeigt.</div>
<div class="lab"><span>Darstellung für neue Bilder</span></div>
<div class="seg" id="upmode"></div>
<div class="hint" id="upmdesc"></div>
<div class="seg" id="upfit"></div>
<div class="lab"><span>Farbe</span></div>
<div class="seg" id="upfx"></div>
<div class="hint" id="upfxd"></div>
<div class="row" id="upcolrow"><input type="color" id="upcol" value="#ff8c00" style="width:100%;height:44px;border:0;background:none"></div>
<input type="text" id="upname" maxlength="31" placeholder="Name (leer = Dateiname)" autocomplete="off">
<div class="row"><button id="upbtn" class="on">Bild oder GIF auswählen …</button></div>
<input type="file" id="upfile" accept="image/*" multiple hidden>
<div id="ist"></div>
<div id="imgs"></div>
<div id="isel" hidden>
<div class="lab"><span id="isn"></span><span id="isi"></span></div>
<div class="seg" id="imode"></div>
<div class="hint" id="imdesc"></div>
<div class="seg" id="ifit"></div>
<div class="seg" id="ifx"></div>
<div class="hint" id="ifxd"></div>
<div class="row" id="icolrow"><input type="color" id="icol" value="#ff8c00" style="width:100%;height:44px;border:0;background:none"></div>
<input type="text" id="iname" maxlength="31" autocomplete="off">
<div class="row"><button id="irn">Umbenennen</button><button id="ish">Zeigen</button><button id="idel" class="del">Löschen</button></div>
</div>
</details>
<h1>Animationen</h1>
<div id="grid"></div>
<script>
"use strict";
var $=function(i){return document.getElementById(i)};
var au=-1,imu=-1,names=[],cur=-1,dragging=false,lastSend=0,lid=null,relisting=false;
var AUTO=[[0,"Aus"],[15,"15 s"],[30,"30 s"],[60,"1 min"],[300,"5 min"],[900,"15 min"]];
function pct(v){return Math.round(100*Math.sqrt(v/255))}
function val(p){return p<=0?0:Math.max(1,Math.round(255*p*p/10000))}
function err(on){$("err").hidden=!on}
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
    $("grid").innerHTML="";$("auto").innerHTML="";
    build();relisting=false;show(s);
  }).catch(function(){relisting=false});
}
function show(s){
  if(lid!==null&&s.lid!==undefined&&s.lid!==lid){relist(s);return}
  cur=s.anim;
  $("now").textContent=names[s.anim]?lab(names[s.anim]):("Nr. "+s.anim);
  var t=[];
  if(s.status)t.push(s.status);
  t.push(s.fps.toFixed(0)+" FPS");
  t.push(s.ap?"eigenes WLAN":(s.ip||"")); 
  $("sub").textContent=t.join(" · ");
  if(!dragging){$("br").value=pct(s.bright);$("bv").textContent=pct(s.bright)+" %"}
  var ic=$("imucard");
  if(s.imu===undefined||s.imu<0)ic.hidden=true;else{ic.hidden=false;imu=s.imu;var nos=s.imu===2,on=s.imu===1||s.imu===3;$("iv").textContent=nos?"nicht gefunden":(s.imu===3?"an, keine Werte":(on?"an":"aus"));$("imub").hidden=nos;$("imub").textContent=on?"IMU ausschalten":"IMU einschalten";$("imub").className=on?"on":""}
  var ac=$("aucard");
  if(s.au===undefined||s.au<0)ac.hidden=true;else{ac.hidden=false;au=s.au;$("av2").textContent=s.au===0?"aus":(s.au===2?"empfängt Ton":"wartet auf Ton");$("aub").textContent=s.au===0?"Musik-Eingang einschalten":"Musik-Eingang ausschalten";$("aub").className=s.au===0?"":"on"}
  if(s.img!==undefined&&s.img!==imgCur&&!busy)loadImgs();
  var gb=$("grid").children;
  for(var i=0;i<gb.length;i++)gb[i].className=i===s.anim?"on":"";
  var ab=$("auto").children;
  for(var j=0;j<ab.length;j++)ab[j].className=AUTO[j][0]===s.auto?"on":"";
  var al=AUTO.filter(function(a){return a[0]===s.auto});
  $("av").textContent=!s.auto?"aus":("alle "+(al.length?al[0][1]:s.auto+" s"));
}
var MODES=[[0,"Rundum","Das Bild läuft rundherum um den ganzen CubePi75."],[1,"Um die Ecke","Das Bild wird um eine Ecke gewickelt (Blick auf die obere Ecke)."],[2,"Jede Seite","Das ganze Bild steht auf jeder Fläche."],[3,"Aufrecht","Bleibt an der Schwerkraft ausgerichtet, egal wie der CubePi75 gedreht wird (braucht den Lagesensor)."]];
var FITS=[[0,"Füllen (zuschneiden)"],[1,"Einpassen (ganzes Bild)"]];
var FXS=[[0,"Original"],[1,"Invertiert"],[2,"Schwarzweiß"],[3,"Einfarbig"]];
var FXI=["Farben wie im Bild.","Alle Farben umgekehrt (Negativ).","Bild in Graustufen.","Das Bild wird in der gewählten Farbe gezeigt, die Helligkeit bleibt."];
var imgs=[],imgCur="",sel="",upMode=0,upFit=0,upFx=0,upCol="#ff8c00",busy=false;
function lab(n){return n==="bild"?"Eigene Bilder":n}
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
  var q="name="+encodeURIComponent(name)+"&mode="+upMode+"&fit="+upFit+"&fx="+upFx+"&col="+encodeURIComponent($("upcol").value);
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
function build(){
  var g=$("grid");
  names.forEach(function(n,i){
    var b=document.createElement("button");
    b.textContent=lab(n);
    b.onclick=function(){send("anim="+i)};
    g.appendChild(b);
  });
  var a=$("auto");
  AUTO.forEach(function(x){
    var b=document.createElement("button");
    b.textContent=x[1];
    b.onclick=function(){send("auto="+x[0])};
    a.appendChild(b);
  });
}
$("bn").onclick=function(){send("next=1")};
$("bp").onclick=function(){send("prev=1")};
$("bs").onclick=function(){send("step=1")};
$("aub").onclick=function(){send("audio="+(au===0?1:0))};
$("imub").onclick=function(){send("imu="+((imu===1||imu===3)?0:1))};
var br=$("br"),sendT=0;
br.oninput=function(){
  dragging=true;
  $("bv").textContent=br.value+" %";
  var now=Date.now();
  if(now-sendT>150){sendT=now;send("bright="+val(+br.value))}
};
br.onchange=function(){send("bright="+val(+br.value)).then(function(){dragging=false})};
function start(){
  get("/api/list").then(function(l){
    names=l;build();
    return get("/api/state",{cache:"no-store"});
  }).then(function(s){lid=s.lid===undefined?null:s.lid;err(false);show(s);setInterval(poll,2000)})
  .catch(function(){err(true);setTimeout(start,3000)});
}
start();
loadImgs();
</script></body></html>
)HTML";
