// LED button game table - the page served at http://192.168.4.1/ (inline, no external resources).
// Copyright (c) 2026 Hawkridge. MIT licence, see firmware/LICENSE.
#pragma once

static const char WEB_PAGE[] = R"HTML(<!doctype html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>LED Game Table</title>
<style>
body{font-family:system-ui,sans-serif;margin:0;padding:12px;background:#111;color:#eee;max-width:480px}
h1{font-size:20px;margin:0 0 8px}
.card{background:#1d1d1d;border-radius:8px;padding:10px;margin:0 0 10px}
.row{display:flex;flex-wrap:wrap;gap:6px}
button{font-size:16px;padding:10px 12px;border:0;border-radius:6px;color:#111;cursor:pointer;flex:1 1 40%}
button.g1{background:#f44}button.g2{background:#59f}button.g3{background:#f93}button.g4{background:#eee}
button.g5{background:#5d5}button.stop{background:#c22;color:#fff;flex-basis:100%}
button.sel{outline:3px solid #fff}
#status{font-size:18px}#reply{color:#aaa;min-height:1.2em}
.warn{color:#f66}
table{width:100%;border-collapse:collapse}td{padding:2px 4px}
select{font-size:16px;padding:6px}
</style></head><body>
<h1>LED Game Table</h1>
<div class="card"><div id="status">connecting...</div><div id="rail"></div><div id="reply"></div></div>
<div class="card"><div class="row">
<button class="g1" data-g="1">Whack-a-mole</button><button class="g2" data-g="2">Memory</button>
<button class="g3" data-g="3">Reaction duel</button><button class="g4" data-g="4">Lights out</button>
<button class="g5" data-g="5">Tug of war</button><button class="stop" id="stop">STOP</button>
</div></div>
<div class="card"><b>High scores</b><table id="hs"></table></div>
<div class="card"><label>Brightness <select id="bright">
<option value="25">25 %</option><option value="50">50 %</option><option value="75">75 %</option>
<option value="100">100 %</option></select></label>
<label style="margin-left:12px"><input type="checkbox" id="sound"> Sound</label></div>
<script>
var NAMES={none:"",whack:"Whack-a-mole",memory:"Memory",duel:"Reaction duel",lightsout:"Lights out",tug:"Tug of war"};
var HS=["Whack-a-mole (hits)","Memory (longest)","Duel (best ms)","Lights out (level)","Tug of war (hits)"];
var last=null,busy=false;
function q(id){return document.getElementById(id);}
function post(path){busy=true;fetch(path,{method:"POST"}).then(function(r){return r.json();}).then(show)
 .catch(function(){q("reply").textContent="no answer from the table";}).then(function(){busy=false;});}
function line(s){
 var g=NAMES[s.game]||"";
 if(s.mode=="game"){
  if(s.game=="whack")return g+": score "+s.score+", "+s.left_s+" s left";
  if(s.game=="memory")return g+": level "+s.level;
  if(s.game=="duel")return g+": player 1 "+s.p1+" - player 2 "+s.p2;
  if(s.game=="lightsout")return g+": level "+s.level;
  if(s.game=="tug")return g+": player 1 "+s.p1+" - player 2 "+s.p2+", "+s.left_s+" s left";
 }
 if(s.mode=="countdown")return g+": get ready";
 if(s.mode=="result")return "Game over: "+(s.game=="duel"?Math.floor(s.score/100)+" - "+(s.score%100):s.score);
 return {menu:"Menu: pick a game",attract:"Menu (attract)",sleep:"Sleeping: press any button",settings:"Settings",
  test_leds:"LED test",test_buttons:"Button test",test_display:"Display test",test_buzzer:"Buzzer test"}[s.mode]||s.mode;
}
function show(s){
 last=s;
 q("status").textContent=line(s);
 q("rail").innerHTML=s.rail?"":"<span class=warn>No 5 V: switch on the adapter (games paused)</span>";
 if(s.reply&&s.reply!="OK")q("reply").textContent=s.reply;
 var h="";for(var i=0;i<5;i++)h+="<tr><td>"+HS[i]+"</td><td>"+s.hs[i]+"</td></tr>";q("hs").innerHTML=h;
 if(document.activeElement!==q("bright"))q("bright").value=String(s.bright);
 q("sound").checked=s.sound;
 var bs=document.querySelectorAll("button[data-g]");
 for(var k=0;k<bs.length;k++)bs[k].className="g"+bs[k].dataset.g+(NAMES[s.game]==bs[k].textContent?" sel":"");
}
function poll(){if(!busy)fetch("/api/state").then(function(r){return r.json();}).then(show)
 .catch(function(){q("status").textContent="no answer from the table";});}
var gb=document.querySelectorAll("button[data-g]");
for(var i=0;i<gb.length;i++)gb[i].onclick=function(){post("/api/start?game="+this.dataset.g);};
q("stop").onclick=function(){post("/api/stop");};
q("bright").onchange=function(){post("/api/set?bright="+this.value);};
q("sound").onchange=function(){post("/api/set?sound="+(this.checked?1:0));};
poll();setInterval(poll,700);
</script></body></html>)HTML";
