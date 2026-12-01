// Self-contained page served by Node A at "/" (T07). No external resources:
// it must work on a LAN without Internet access.
#pragma once

#include <Arduino.h>

const char INDEX_HTML[] PROGMEM = R"HTML(<!doctype html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Smart Garden - Node A</title>
<style>
:root{--bg:#f4f6f3;--card:#fff;--ink:#1d2a22;--muted:#607068;--line:#dde4df;--accent:#2f7d4f;--bad:#b3261e}
@media(prefers-color-scheme:dark){:root{--bg:#121815;--card:#1b231f;--ink:#e6ede8;--muted:#93a39a;--line:#2c3832;--accent:#5dbb85;--bad:#f2867d}}
*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--ink);font:15px/1.45 system-ui,sans-serif}
header{padding:14px 16px;background:var(--card);border-bottom:1px solid var(--line)}
h1{font-size:17px;margin:0}.sub{color:var(--muted);font-size:13px}
main{max-width:900px;margin:0 auto;padding:14px;display:grid;gap:14px;grid-template-columns:repeat(auto-fit,minmax(270px,1fr))}
section{background:var(--card);border:1px solid var(--line);border-radius:10px;padding:12px 14px}
h2{font-size:15px;margin:0 0 8px}dl{display:grid;grid-template-columns:auto 1fr;gap:3px 12px;margin:0}
dt{color:var(--muted)}dd{margin:0;text-align:right;font-variant-numeric:tabular-nums}
.row{display:flex;flex-wrap:wrap;gap:6px;margin-top:6px}.row b{width:100%;font-weight:500;color:var(--muted);font-size:13px}
button{font:inherit;font-size:13px;padding:6px 10px;border-radius:6px;border:1px solid var(--line);background:var(--bg);color:var(--ink)}
button.p{background:var(--accent);border-color:var(--accent);color:#fff}#msg{min-height:1.2em;font-size:13px;color:var(--muted)}
</style></head><body>
<header><h1>Smart Garden &middot; Node A</h1><div class="sub" id="sub">loading...</div></header>
<main>
<section><h2>Garden</h2><dl id="a"></dl></section>
<section><h2>Tank &amp; security (Node B)</h2><dl id="b"></dl></section>
<section><h2>Control</h2>
<div class="row"><b>Pump</b><button class="p" data-c='{"method":"setPump","params":{"on":true,"duration":15}}'>Water 15 s</button><button data-c='{"method":"setPump","params":{"on":false}}'>Stop</button></div>
<div class="row"><b>Fan</b><button data-c='{"method":"setFan","params":{"level":0}}'>Off</button><button data-c='{"method":"setFan","params":{"level":50}}'>50 %</button><button data-c='{"method":"setFan","params":{"level":100}}'>100 %</button></div>
<div class="row"><b>Grow light</b><button data-c='{"method":"setGrowLight","params":{"on":true}}'>On</button><button data-c='{"method":"setGrowLight","params":{"on":false}}'>Off</button></div>
<div class="row"><b>Mode</b><button data-c='{"method":"setMode","params":{"mode":"auto"}}'>Auto</button><button data-c='{"method":"setMode","params":{"mode":"manual"}}'>Manual</button></div>
<div class="row"><b>Shade (Node B)</b><button data-c='{"method":"setShade","params":{"angle":0}}'>0&deg;</button><button data-c='{"method":"setShade","params":{"angle":90}}'>90&deg;</button><button data-c='{"method":"setShade","params":{"angle":180}}'>180&deg;</button><button data-c='{"method":"buzz","params":{"ms":500}}'>Beep</button></div>
<p id="msg"></p></section>
<section><h2>Simulation</h2><p class="sub" id="sim">-</p>
<div class="row"><b>Soil</b><button data-s="sim soil 20">Dry 20 %</button><button data-s="sim soil 60">Moist 60 %</button><button data-s="sim soil real">Real</button></div>
<div class="row"><b>Light</b><button data-s="sim light 10">Dark 10 %</button><button data-s="sim light 70">Bright 70 %</button><button data-s="sim light real">Real</button></div>
<div class="row"><b>Tank</b><button data-s="sim tank 5">Low 5 %</button><button data-s="sim tank refill">Refill</button><button data-s="sim tank real">Real</button></div>
<div class="row"><b>Flame / air</b><button data-s="sim flame 1">Flame</button><button data-s="sim flame 0">No flame</button><button data-s="sim air 2.2">Bad air</button><button data-s="sim air 1">Clean air</button></div>
<div class="row"><input id="simtxt" placeholder="sim soil 35" style="flex:1;font:inherit;padding:5px"><button class="p" id="simgo">Run</button></div>
</section>
</main>
<script>
async function sim(t){const r=await fetch("/api/sim",{method:"POST",body:t});const j=await r.json();
document.getElementById("sim").textContent=j.reply;setTimeout(load,300)}
document.addEventListener("click",e=>{const b=e.target.closest("button[data-s]");if(b)sim(b.dataset.s)});
document.getElementById("simgo").onclick=()=>sim(document.getElementById("simtxt").value);
const A=[["temperature","Temperature"," &deg;C"],["humidity","Humidity"," %"],["soil","Soil moisture"," %"],["light","Light"," %"],["tank_pct","Tank"," %"],["pump","Pump",""],["fan","Fan"," %"],["grow_light","Grow light",""],["mode","Mode",""],["last_deny","Last refusal",""],["sensor_error","Sensor error",""],["rssi","Wi-Fi"," dBm"],["sim","Simulated",""]];
const B=[["tank_pct","Tank level"," %"],["tank_cm","Water distance"," cm"],["motion","Motion",""],["motion_count","Motion events",""],["shade","Shade"," &deg;"],["espnow_loss_pct","ESP-NOW loss"," %"],["flame","Flame",""],["air_ratio","Air vs clean"," x"],["air_mv","MQ-135"," mV"],["sim","Simulated",""]];
function fmt(v){return v===true?"ON":v===false?"OFF":v===""?"none":v}
function fill(id,f,d){const e=document.getElementById(id);if(!d){e.innerHTML="<dt>No data</dt><dd></dd>";return}
e.innerHTML=f.filter(x=>d[x[0]]!==undefined).map(x=>"<dt>"+x[1]+"</dt><dd>"+fmt(d[x[0]])+x[2]+"</dd>").join("")}
async function load(){try{const s=await(await fetch("/api/state")).json();fill("a",A,s.node_a);fill("b",B,s.node_b);document.getElementById("sim").textContent=s.sim;
document.getElementById("sub").textContent="fw "+s.fw+" · gateway "+(s.gateway_online?"online":"offline")+" · up "+Math.round(s.uptime_s/60)+" min"}catch(e){document.getElementById("sub").textContent="offline"}}
document.addEventListener("click",async e=>{const b=e.target.closest("button[data-c]");if(!b)return;
const r=await fetch("/api/cmd",{method:"POST",body:b.dataset.c});const j=await r.json();
document.getElementById("msg").textContent=j.ok?"Done":j.pending?"Sent to Node B":"Refused: "+j.error;setTimeout(load,300)});
load();setInterval(load,2000);
</script></body></html>)HTML";
