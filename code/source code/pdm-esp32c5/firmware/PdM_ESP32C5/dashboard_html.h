// =============================================================================
//  dashboard_html.h  -  Single-page dashboard served from flash.
//  No external CDN/scripts: works on the node's own access point with no
//  internet. Charts are drawn on <canvas> with plain JavaScript.
// =============================================================================
#pragma once
#include <Arduino.h>

static const char DASHBOARD_HTML[] PROGMEM = R"HTML(<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>PdM Node - ESP32-C5</title>
<style>
:root{color-scheme:light;--page:#f9f9f9;--surface:#ffffff;--ink:#191919;--ink2:#666666;
--grid:#e7e7e7;--axis:#c2c2c2;--border:rgba(11,11,11,.10);--s1:#257de0;--s1a:rgba(37,125,224,.14);
--good:#0aac23;--warn:#fbb315;--serious:#f18a59;--crit:#dc3c3d;--idle:#8a8a8a}
@media (prefers-color-scheme:dark){:root{color-scheme:dark;--page:#0b0b0b;--surface:#191919;--ink:#efefef;
--ink2:#9c9c9c;--grid:#303030;--axis:#474747;--border:rgba(255,255,255,.10);--s1:#338ced;--s1a:rgba(51,140,237,.18)}}
*{box-sizing:border-box}
body{margin:0;background:var(--page);color:var(--ink);font:14px/1.4 system-ui,-apple-system,"Segoe UI",Roboto,sans-serif}
header{display:flex;flex-wrap:wrap;gap:12px;align-items:center;padding:12px 16px;border-bottom:1px solid var(--border);background:var(--surface)}
header h1{font-size:16px;margin:0;font-weight:600}
.muted{color:var(--ink2)} .small{font-size:12px}
.pill{display:inline-flex;align-items:center;gap:6px;padding:4px 10px;border-radius:999px;font-weight:600;font-size:13px;border:1px solid var(--border)}
.dot{width:10px;height:10px;border-radius:50%;display:inline-block;background:var(--idle)}
main{padding:16px;display:grid;gap:16px;max-width:1280px;margin:0 auto}
.tiles{display:grid;grid-template-columns:repeat(auto-fill,minmax(140px,1fr));gap:12px}
.card{background:var(--surface);border:1px solid var(--border);border-radius:10px;padding:12px 14px}
.tile .lbl{font-size:12px;color:var(--ink2)} .tile .val{font-size:26px;font-weight:600;font-variant-numeric:tabular-nums}
.tile .unit{font-size:13px;color:var(--ink2);margin-left:3px;font-weight:400} .tile .sub{font-size:12px;color:var(--ink2)}
.bar{height:6px;border-radius:3px;background:var(--grid);margin-top:6px;overflow:hidden}.bar>i{display:block;height:100%;border-radius:3px}
.grid2{display:grid;grid-template-columns:2fr 1fr;gap:16px} @media(max-width:860px){.grid2{grid-template-columns:1fr}}
h2{font-size:14px;margin:0 0 8px;font-weight:600}
.chart{position:relative} canvas{width:100%;display:block}
.tip{position:absolute;pointer-events:none;background:var(--surface);border:1px solid var(--border);border-radius:6px;padding:4px 8px;font-size:12px;white-space:nowrap;box-shadow:0 2px 8px rgba(0,0,0,.2);display:none;z-index:2}
.trends{display:grid;grid-template-columns:1fr 1fr;gap:12px} @media(max-width:700px){.trends{grid-template-columns:1fr}}
table{border-collapse:collapse;width:100%;font-variant-numeric:tabular-nums} th,td{text-align:right;padding:4px 6px;border-bottom:1px solid var(--grid)} th:first-child,td:first-child{text-align:left}
th{color:var(--ink2);font-weight:500;font-size:12px}
ul.hints{margin:0;padding-left:18px} ul.hints li{margin:3px 0}
.btns{display:flex;flex-wrap:wrap;gap:8px}
button,.btn{font:inherit;font-size:13px;padding:7px 12px;border-radius:8px;border:1px solid var(--border);background:var(--page);color:var(--ink);cursor:pointer;text-decoration:none}
button:hover,.btn:hover{border-color:var(--s1)} button.on{background:var(--s1);color:#fff;border-color:var(--s1)}
.seg{display:inline-flex;border:1px solid var(--border);border-radius:8px;overflow:hidden} .seg button{border:0;border-radius:0}
.row{display:flex;justify-content:space-between;align-items:center;gap:8px;flex-wrap:wrap;margin-bottom:8px}
.legend{display:flex;gap:12px;font-size:12px;color:var(--ink2)}
.sw{display:inline-block;width:14px;height:2px;vertical-align:middle;margin-right:4px}
</style></head><body>
<header>
  <h1>Machine health monitor</h1>
  <span id="status" class="pill"><span class="dot"></span><span>Connecting...</span></span>
  <span id="learn" class="small muted"></span>
  <span style="flex:1"></span>
  <span class="small muted" id="conn">-</span>
</header>
<main>
  <section class="tiles">
    <div class="card tile"><div class="lbl">Health index</div><div class="val"><span id="t_health">-</span><span class="unit">/100</span></div><div class="bar"><i id="b_health"></i></div></div>
    <div class="card tile"><div class="lbl">Velocity RMS (10-500 Hz)</div><div class="val"><span id="t_vel">-</span><span class="unit">mm/s</span></div><div class="sub" id="t_zone">ISO zone -</div></div>
    <div class="card tile"><div class="lbl">Accel RMS</div><div class="val"><span id="t_acc">-</span><span class="unit">mg</span></div><div class="sub" id="t_peak">peak -</div></div>
    <div class="card tile"><div class="lbl">Kurtosis / Crest</div><div class="val"><span id="t_kurt">-</span><span class="unit" id="t_crest"></span></div><div class="sub">3.0 = normal, &gt;4.5 impacts</div></div>
    <div class="card tile"><div class="lbl">Dominant frequency</div><div class="val"><span id="t_dom">-</span><span class="unit">Hz</span></div><div class="sub" id="t_domamp">-</div></div>
    <div class="card tile"><div class="lbl">Shaft speed</div><div class="val"><span id="t_rpm">-</span><span class="unit">rpm</span></div><div class="sub" id="t_hz">-</div></div>
    <div class="card tile"><div class="lbl">Temperature</div><div class="val"><span id="t_temp">-</span><span class="unit">&deg;C</span></div><div class="sub" id="t_mput">-</div></div>
    <div class="card tile"><div class="lbl">Time to zone D (trend)</div><div class="val"><span id="t_eta">-</span><span class="unit" id="t_etau"></span></div><div class="sub" id="t_slope">-</div></div>
  </section>

  <section class="grid2">
    <div class="card">
      <div class="row"><h2>Vibration spectrum <span class="muted small" id="specaxis"></span></h2>
        <div class="legend"><span><i class="sw" style="background:var(--s1)"></i>Acceleration, mg peak</span><span><i class="sw" style="background:var(--ink2)"></i>1x / 2x / 3x running speed</span></div></div>
      <div class="chart" id="c_spec"><canvas height="260"></canvas><div class="tip"></div></div>
    </div>
    <div class="card">
      <h2>Diagnosis</h2>
      <ul class="hints" id="hints"><li class="muted">Waiting for data...</li></ul>
      <h2 style="margin-top:14px">Per axis</h2>
      <table><thead><tr><th>Axis</th><th>Vel mm/s</th><th>RMS mg</th><th>Kurt</th></tr></thead><tbody id="axes"></tbody></table>
      <h2 style="margin-top:14px">Deviation from baseline (z-score)</h2>
      <table><thead><tr><th>Feature</th><th>z</th></tr></thead><tbody id="zs"></tbody></table>
    </div>
  </section>

  <section class="card">
    <div class="row"><h2>Trends</h2>
      <div style="display:flex;gap:8px;align-items:center">
        <div class="seg" id="range"><button data-m="30">30 min</button><button data-m="60">1 h</button><button data-m="180" class="on">3 h</button></div>
        <button id="tblbtn">Show table</button>
        <a class="btn" href="/api/csv">Download CSV</a>
      </div></div>
    <div class="trends">
      <div><div class="small muted">Velocity RMS, mm/s <span>(dashed: ISO zone limits)</span></div><div class="chart" id="c_vel"><canvas height="150"></canvas><div class="tip"></div></div></div>
      <div><div class="small muted">Health index</div><div class="chart" id="c_health"><canvas height="150"></canvas><div class="tip"></div></div></div>
      <div><div class="small muted">Temperature, &deg;C</div><div class="chart" id="c_temp"><canvas height="150"></canvas><div class="tip"></div></div></div>
      <div><div class="small muted">Shaft speed, rpm</div><div class="chart" id="c_rpm"><canvas height="150"></canvas><div class="tip"></div></div></div>
    </div>
    <div id="tblwrap" style="display:none;max-height:260px;overflow:auto;margin-top:10px">
      <table><thead><tr><th>Minutes ago</th><th>Vel mm/s</th><th>Health</th><th>Temp &deg;C</th><th>rpm</th></tr></thead><tbody id="htbl"></tbody></table>
    </div>
  </section>

  <section class="card">
    <h2>Controls</h2>
    <div class="btns">
      <button id="relay">Relay: -</button>
      <button id="autotrip">Auto-trip on CRITICAL: -</button>
      <button id="ack">Acknowledge trip</button>
      <button id="rebase">Re-learn baseline</button>
    </div>
    <p class="small muted" style="margin:8px 0 0">Re-learn the baseline after maintenance, with the machine running in a known-good condition. Learning needs about 5 minutes of running time.</p>
  </section>
</main>
<script>
const $=id=>document.getElementById(id);
const css=n=>getComputedStyle(document.documentElement).getPropertyValue(n).trim();
const ST={NORMAL:['--good','✔ Normal'],WARNING:['--warn','⚠ Warning'],CRITICAL:['--crit','✖ Critical'],STOPPED:['--idle','■ Stopped']};
let live=null,hist=null,rangeMin=180;
const fmt=(v,d=1)=>v===null||v===undefined||isNaN(v)?'-':Number(v).toFixed(d);

// ---------- generic canvas chart (one series, crosshair + tooltip) ----------
function chart(id,xs,ys,o){
  const box=$(id),cv=box.querySelector('canvas'),tip=box.querySelector('.tip');
  const H=+cv.getAttribute('height');cv.style.height=H+'px';const dpr=window.devicePixelRatio||1,W=cv.clientWidth;
  cv.width=W*dpr;cv.height=H*dpr;const c=cv.getContext('2d');c.setTransform(dpr,0,0,dpr,0,0);
  const L=44,R=10,T=8,B=22,pw=W-L-R,ph=H-T-B;
  const vals=ys.filter(v=>v!==null&&!isNaN(v));
  let ymin=o.ymin!==undefined?o.ymin:Math.min(...vals,0),ymax=o.ymax!==undefined?o.ymax:Math.max(...vals,o.yfloor||1);
  (o.hlines||[]).forEach(h=>{if(o.ymax===undefined&&h.v*1.1>ymax&&h.v<ymax*3)ymax=h.v*1.1});
  if(ymax<=ymin)ymax=ymin+1;const step=niceMax((ymax-ymin)/4);ymax=ymin+Math.ceil((ymax-ymin)/step-1e-9)*step;
  const x0=o.xmin!==undefined?o.xmin:xs[0],x1=o.xmax!==undefined?o.xmax:xs[xs.length-1];
  const X=x=>L+(x-x0)/((x1-x0)||1)*pw,Y=y=>T+ph-(y-ymin)/(ymax-ymin)*ph;
  c.clearRect(0,0,W,H);c.font='11px system-ui,sans-serif';c.lineWidth=1;
  // grid + y ticks
  c.fillStyle=css('--ink2');c.textAlign='right';c.textBaseline='middle';
  for(let v=ymin;v<=ymax+step*1e-6;v+=step){const y=Y(v);c.strokeStyle=css('--grid');c.beginPath();c.moveTo(L,y);c.lineTo(W-R,y);c.stroke();c.fillText(tick(v),L-6,y)}
  c.strokeStyle=css('--axis');c.beginPath();c.moveTo(L,T+ph+.5);c.lineTo(W-R,T+ph+.5);c.stroke();
  // x ticks
  c.textBaseline='top';
  for(let i=0;i<=5;i++){const v=x0+(x1-x0)*i/5;c.textAlign=i==5?'right':i==0?'left':'center';c.fillText(o.xfmt?o.xfmt(v):tick(v),X(v),T+ph+5)}
  // reference lines
  c.setLineDash([4,4]);
  (o.hlines||[]).forEach(h=>{if(h.v>ymax)return;c.strokeStyle=css('--ink2');c.beginPath();c.moveTo(L,Y(h.v));c.lineTo(W-R,Y(h.v));c.stroke();c.textAlign='left';c.textBaseline='bottom';c.fillText(h.t,L+4,Y(h.v)-1)});
  (o.vlines||[]).forEach(h=>{if(h.v<x0||h.v>x1)return;c.strokeStyle=css('--ink2');c.beginPath();c.moveTo(X(h.v),T);c.lineTo(X(h.v),T+ph);c.stroke();c.textAlign='left';c.textBaseline='top';c.fillText(h.t,X(h.v)+3,T+2)});
  c.setLineDash([]);
  // area + line
  const pts=xs.map((x,i)=>[x,ys[i]]).filter(p=>p[1]!==null&&!isNaN(p[1])&&p[0]>=x0&&p[0]<=x1);
  if(pts.length){
    if(o.area){c.fillStyle=css('--s1a');c.beginPath();c.moveTo(X(pts[0][0]),Y(ymin));pts.forEach(p=>c.lineTo(X(p[0]),Y(p[1])));c.lineTo(X(pts[pts.length-1][0]),Y(ymin));c.closePath();c.fill()}
    c.strokeStyle=css('--s1');c.lineWidth=2;c.lineJoin='round';c.beginPath();pts.forEach((p,i)=>i?c.lineTo(X(p[0]),Y(p[1])):c.moveTo(X(p[0]),Y(p[1])));c.stroke();
  } else {c.fillStyle=css('--ink2');c.textAlign='center';c.textBaseline='middle';c.fillText('No data yet',L+pw/2,T+ph/2)}
  // hover
  box.onmousemove=e=>{if(!pts.length)return;const r=cv.getBoundingClientRect(),mx=e.clientX-r.left;
    let best=pts[0];for(const p of pts)if(Math.abs(X(p[0])-mx)<Math.abs(X(best[0])-mx))best=p;
    chart(id,xs,ys,o);const c2=cv.getContext('2d');c2.strokeStyle=css('--axis');c2.lineWidth=1;c2.beginPath();c2.moveTo(X(best[0]),T);c2.lineTo(X(best[0]),T+ph);c2.stroke();
    c2.fillStyle=css('--s1');c2.strokeStyle=css('--surface');c2.lineWidth=2;c2.beginPath();c2.arc(X(best[0]),Y(best[1]),4.5,0,7);c2.fill();c2.stroke();
    tip.style.display='block';tip.innerHTML=o.tip(best[0],best[1]);
    let tx=X(best[0])+10;if(tx+tip.offsetWidth>W)tx=X(best[0])-tip.offsetWidth-10;tip.style.left=tx+'px';tip.style.top=(T+4)+'px'};
  box.onmouseleave=()=>{tip.style.display='none';chart(id,xs,ys,o)};
}
function niceMax(v){const p=Math.pow(10,Math.floor(Math.log10(v))),m=v/p;return (m<=1?1:m<=2?2:m<=2.5?2.5:m<=5?5:10)*p}
function tick(v){const a=Math.abs(v);if(a<1e-9)return '0';return a>=1000?(v/1000).toFixed(a>=10000?0:1)+'k':a>=10?v.toFixed(0):a>=1?v.toFixed(1):v.toFixed(2)}

// ---------- live data ----------
async function getLive(){
  try{const r=await fetch('/api/live',{cache:'no-store'});live=await r.json();renderLive();$('conn').textContent=(live.ap?'AP mode':'Wi-Fi '+live.rssi+' dBm')+' · '+live.ip+' · up '+uptime(live.up)}
  catch(e){setStatus('Offline','--idle')}
}
function uptime(s){const h=Math.floor(s/3600),m=Math.floor(s%3600/60);return h+'h '+m+'m'}
function setStatus(txt,col){const p=$('status');p.querySelector('.dot').style.background=css(col);p.lastElementChild.textContent=txt}
function renderLive(){
  const d=live,st=ST[d.status]||ST.STOPPED;
  setStatus(d.mpu_ok?st[1]:'✖ Vibration sensor fault',d.mpu_ok?st[0]:'--crit');
  $('learn').textContent=d.learning?('Learning baseline '+d.learn_pct+'% (needs running machine)'):'';
  $('t_health').textContent=fmt(d.health,0);
  const hb=$('b_health');hb.style.width=Math.max(0,Math.min(100,d.health))+'%';hb.style.background=css(st[0]);
  $('t_vel').textContent=fmt(d.vel,2);$('t_zone').textContent='ISO 10816 zone '+d.zone+' (A/B '+d.iso[0]+', B/C '+d.iso[1]+', C/D '+d.iso[2]+')';
  $('t_acc').textContent=fmt(d.acc,0);$('t_peak').textContent='peak '+fmt(d.peak,0)+' mg, axis '+d.axis;
  $('t_kurt').textContent=fmt(d.kurt,2);$('t_crest').textContent=' / '+fmt(d.crest,1);
  $('t_dom').textContent=fmt(d.dom,1);$('t_domamp').textContent=fmt(d.dom_amp,1)+' mg'+(d.rpm>0?' · '+fmt(d.dom/(d.rpm/60),2)+'x':'');
  $('t_rpm').textContent=d.rpm>0?fmt(d.rpm,0):'-';$('t_hz').textContent=d.rpm>0?('1x = '+fmt(d.rpm/60,2)+' Hz'):'no speed signal';
  $('t_temp').textContent=fmt(d.temp,1);$('t_mput').textContent='IMU die '+fmt(d.mpu_temp,1)+' °C';
  if(d.eta_h!==null){$('t_eta').textContent=d.eta_h>=48?fmt(d.eta_h/24,1):fmt(d.eta_h,1);$('t_etau').textContent=d.eta_h>=48?'days':'h'}else{$('t_eta').textContent='Stable';$('t_etau').textContent=''}
  $('t_slope').textContent='trend '+(d.slope>=0?'+':'')+fmt(d.slope,3)+' mm/s per h';
  $('hints').innerHTML=d.hints.length?d.hints.map(h=>'<li>'+h+'</li>').join(''):'<li class="muted">No fault signatures detected</li>';
  $('axes').innerHTML=['X','Y','Z'].map((a,i)=>'<tr><td>'+a+(a===d.axis?' ◀':'')+'</td><td>'+fmt(d.axes[i].vel,2)+'</td><td>'+fmt(d.axes[i].rms,1)+'</td><td>'+fmt(d.axes[i].kurt,2)+'</td></tr>').join('');
  const zn={vel:'Velocity',acc:'Accel RMS',kurt:'Kurtosis',crest:'Crest factor'};
  $('zs').innerHTML=Object.keys(d.z).map(k=>'<tr><td>'+zn[k]+'</td><td>'+(d.learning&&d.learn_pct<10?'-':fmt(d.z[k],2))+'</td></tr>').join('');
  $('relay').textContent='Relay: '+(d.relay?'ON':'OFF')+(d.latched?' (tripped)':'');$('relay').classList.toggle('on',d.relay);
  $('autotrip').textContent='Auto-trip on CRITICAL: '+(d.autotrip?'ON':'OFF');$('autotrip').classList.toggle('on',d.autotrip);
  $('ack').disabled=!d.latched;
  $('specaxis').textContent='(axis '+d.axis+', '+fmt(d.df,2)+' Hz/bin)';
  const xs=d.spec.map((_,i)=>i*d.df),f1=d.rpm/60,vl=[];
  if(f1>0)[1,2,3].forEach(n=>vl.push({v:n*f1,t:n+'x'}));
  chart('c_spec',xs,d.spec,{area:true,ymin:0,yfloor:1,xmin:0,xmax:Math.min(250,xs[xs.length-1]),vlines:vl,xfmt:v=>v.toFixed(0)+' Hz',tip:(x,y)=>'<b>'+x.toFixed(1)+' Hz</b> · '+y.toFixed(2)+' mg'+(f1>0?' · '+(x/f1).toFixed(2)+'x':'')});
}

// ---------- history ----------
async function getHist(){try{const r=await fetch('/api/history',{cache:'no-store'});hist=await r.json();renderHist()}catch(e){}}
function renderHist(){
  if(!hist)return;const n=hist.n,p=hist.period,keep=Math.min(n,Math.round(rangeMin*60/p));
  const xs=[];for(let i=n-keep;i<n;i++)xs.push(-(n-1-i)*p/60);
  const sl=a=>a.slice(n-keep);const xo={xmin:-rangeMin,xmax:0,xfmt:v=>v===0?'now':Math.round(v)+'m'};
  const tipf=(u,d)=>(x,y)=>'<b>'+(x===0?'now':(-x).toFixed(1)+' min ago')+'</b> · '+y.toFixed(d)+' '+u;
  const iso=live?live.iso:[1.4,2.8,4.5];
  chart('c_vel',xs,sl(hist.vel),Object.assign({ymin:0,yfloor:0.5,hlines:[{v:iso[0],t:'A/B'},{v:iso[1],t:'B/C'},{v:iso[2],t:'C/D'}],tip:tipf('mm/s',2)},xo));
  chart('c_health',xs,sl(hist.health),Object.assign({ymin:0,ymax:100,tip:tipf('',0)},xo));
  chart('c_temp',xs,sl(hist.temp),Object.assign({ymin:undefined,yfloor:40,tip:tipf('°C',1)},xo));
  chart('c_rpm',xs,sl(hist.rpm),Object.assign({ymin:0,yfloor:100,tip:tipf('rpm',0)},xo));
  if($('tblwrap').style.display!=='none'){let h='';for(let i=n-1;i>=Math.max(0,n-60);i--)h+='<tr><td>'+((n-1-i)*p/60).toFixed(1)+'</td><td>'+fmt(hist.vel[i],2)+'</td><td>'+hist.health[i]+'</td><td>'+fmt(hist.temp[i],1)+'</td><td>'+hist.rpm[i]+'</td></tr>';$('htbl').innerHTML=h}
}

// ---------- controls ----------
const post=u=>fetch(u,{method:'POST'}).then(getLive);
$('relay').onclick=()=>post('/api/relay?on='+(live&&live.manual?0:1));
$('autotrip').onclick=()=>post('/api/autotrip?on='+(live&&live.autotrip?0:1));
$('ack').onclick=()=>post('/api/ack');
$('rebase').onclick=()=>{if(confirm('Erase the learned baseline and start learning again?'))post('/api/baseline/reset')};
$('tblbtn').onclick=()=>{const w=$('tblwrap'),s=w.style.display==='none';w.style.display=s?'block':'none';$('tblbtn').textContent=s?'Hide table':'Show table';renderHist()};
document.querySelectorAll('#range button').forEach(b=>b.onclick=()=>{document.querySelectorAll('#range button').forEach(x=>x.classList.remove('on'));b.classList.add('on');rangeMin=+b.dataset.m;renderHist()});
window.addEventListener('resize',()=>{if(live)renderLive();renderHist()});
getLive();getHist();setInterval(getLive,1000);setInterval(getHist,10000);
</script></body></html>)HTML";
