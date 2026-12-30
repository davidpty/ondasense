#pragma once

const char motionPage[] PROGMEM = R"HTML(<!doctype html>
<html><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<style>
:root{color-scheme:dark;font:16px system-ui,sans-serif;background:#05080d;color:#eaf1fa}*{box-sizing:border-box}body{margin:0 auto;padding:20px;max-width:760px}
.status{border:1px solid #263548;border-radius:14px;padding:16px 20px;background:#101722;text-align:center}#state{font-size:2rem;font-weight:750;letter-spacing:.04em}#state.motion{color:#ff5364}#state.idle{color:#36db8b}.status-stats{display:grid;grid-template-columns:1fr 1fr;gap:8px;margin-top:10px;padding-top:9px;border-top:1px solid #263548}.status-stat{display:flex;justify-content:center;gap:8px;align-items:baseline}.status-stat span{color:#94a7bd;font-size:.8rem}.status-stat strong{font-size:1.1rem;font-weight:650;font-variant-numeric:tabular-nums}

section{background:#101722;border:1px solid #263548;border-radius:14px;padding:16px;margin-top:12px}canvas{width:100%;height:210px;display:block}
.setting-group button{min-height:44px;border:1px solid #405267;border-radius:9px;background:#1a2634;color:#eaf1fa;font:600 1rem system-ui;cursor:pointer;padding:0 2px}.mode-buttons button.active{background:#36db8b;color:#05080d;border-color:#36db8b}#ntfyTest:disabled{background:#242a31;color:#7a8490;border-color:#343b44;cursor:not-allowed}button.pressed{background:#36db8b!important;color:#05080d!important;border-color:#36db8b!important}
.settings{display:grid;grid-template-columns:1fr;gap:10px;text-transform:uppercase}.setting-group{border:1px solid #263548;border-radius:10px;padding:12px;min-width:0}.setting-pair{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:14px}.setting{min-width:0}.adjust{display:grid;grid-template-columns:96px minmax(0,1fr) 96px;gap:7px;align-items:center}.adjust button{padding:0}.adjust-value{display:flex;justify-content:center;align-items:baseline;gap:5px;min-width:0;white-space:nowrap;text-align:center;font-size:.9rem}.adjust-value span:first-child{color:#94a7bd}.adjust-value span:last-child{font-variant-numeric:tabular-nums;color:#cbd8e7;font-weight:650}.setting-group button{width:100%}.mode-buttons{display:flex;gap:7px;margin-top:14px}.mode-buttons button{flex:1;padding:0 7px;font-size:.82rem}.mode-buttons button.pending{opacity:.8;box-shadow:0 0 0 2px #f2be55 inset}.pending-note{font-size:.76rem;color:#f2be55;min-height:1em;margin:6px 2px 0}.action-row{display:grid;grid-template-columns:1fr 1fr;gap:8px;margin-top:6px}.action-row button{font-size:.82rem}#calibrate.busy{opacity:.48;cursor:not-allowed}
@media(max-width:520px){body{padding:14px}.status{padding:14px 12px}.status-stat{gap:5px}.status-stat strong{font-size:1rem}.setting-pair{grid-template-columns:1fr}.adjust{grid-template-columns:56px minmax(0,1fr) 56px}.adjust-value{font-size:.85rem}}
.history-controls{display:flex;gap:8px;align-items:center;flex-wrap:wrap;margin-bottom:10px}
.history-controls select,.history-controls button,.history-controls input{font:inherit;color:inherit;background:#1a2634;border:1px solid #405267;border-radius:8px;padding:8px;max-width:100%}
.history-controls button{cursor:pointer}
#storage,#graphNote{font-size:.85rem;color:#9aadc1}
#graphNote{margin-top:8px}
details summary{cursor:pointer}
details .history-controls{margin-top:10px}
</style></head><body>
<div class="status"><div id="state">CONNECTING</div><div class="status-stats"><div class="status-stat"><span>LAST</span><strong id="last">--:--</strong></div><div class="status-stat"><span>PEAK</span><strong id="peak">—</strong></div></div></div>
<section>
<canvas id="history"></canvas><div id="graphNote" hidden></div></section>
<div class="settings">
<section class="setting-group"><div class="setting-pair">
<div class="setting"><div class="adjust"><button id="down" aria-label="Decrease threshold" onclick="control('down')">−</button><div class="adjust-value"><span>Threshold</span><span id="threshold">—</span></div><button id="up" aria-label="Increase threshold" onclick="control('up')">+</button></div></div>
<div class="setting"><div class="adjust"><button id="hitsDown" aria-label="Decrease confirmations" onclick="control('hits_down')">−</button><div class="adjust-value"><span>Confirmations</span><span id="hits">3</span></div><button id="hitsUp" aria-label="Increase confirmations" onclick="control('hits_up')">+</button></div></div>
</div>
)HTML"
#if CSI_HIGH_ACCURACY_MODE
"<div class=\"action-row\"><button id=\"ntfyTest\" onclick=\"control('ntfy_test')\" disabled>TEST NOTIFICATION</button></div></section>"
#else
"<div class=\"action-row\"><button id=\"calibrate\" onclick=\"control('calibrate')\">CALIBRATE</button><button id=\"ntfyTest\" onclick=\"control('ntfy_test')\" disabled>TEST NOTIFICATION</button></div></section>"
#endif
R"HTML(
</div>
<section><details><summary>History storage</summary>
<p id="storage"></p>
<div class="history-controls" id="exportControls">
<label>From (UTC) <input type="date" id="from"></label>
<label>To (UTC) <input type="date" id="to"></label>
<button onclick="downloadCSV()">Export CSV</button>
</div>
<div class="history-controls"><button onclick="resetHistory()">Reset history</button></div>
</details></section>
<script>
document.addEventListener("pointerdown",e=>{const b=e.target.closest("button");if(b&&!b.disabled){b.classList.add("pressed");clearTimeout(b._feedbackTimer);b._feedbackTimer=setTimeout(()=>b.classList.remove("pressed"),420)}});document.addEventListener("keydown",e=>{if(e.key==="Enter"||e.key===" "){const b=e.target.closest("button");if(b&&!b.disabled){b.classList.add("pressed");clearTimeout(b._feedbackTimer);b._feedbackTimer=setTimeout(()=>b.classList.remove("pressed"),420)}}});
const $=t=>document.getElementById(t);let lastData=null,updating=!1;function paintActionControls(t){["down","up","hitsDown","hitsUp"].forEach((e=>$(e).disabled=t))}
function storageProblem(s){
 if(!s)return "";
 if(s.status==="mount failed")return "History unavailable. LittleFS mount failed.";
 if(s.status==="capacity")return "History unavailable. Check the flash partition layout and capacity.";
 if(s.status==="error")return "Storage write failed. Check History storage for details.";
 if(s.clock_ready===false)return "Waiting for clock synchronization. Check Wi-Fi and time server access.";
 if(s.status==="starting"||s.status==="resetting")return "Preparing history storage…";
 return "";
}
function downloadCSV(){
 const from=$("from").value.replaceAll("-",""),to=$("to").value.replaceAll("-","");
 if((from||to)&&(!from||!to||from>to))return alert("Select both dates in order or leave both empty for all history.");
 location.href="/api/history.csv"+(from?"?from="+from+"&to="+to:"");
}
async function resetHistory(){
 if(!confirm("Permanently delete all activity history? Settings and credentials will be kept."))return;
 try{
  const token=await fetch("/api/history-token",{cache:"no-store"});
  if(!token.ok)throw Error();
  const response=await fetch("/api/history-reset?token="+await token.text(),{method:"POST"});
  if(!response.ok)throw Error();
  $("storage").textContent="Reset requested";
 }catch(e){alert("History reset failed. Check storage status.")}
}
function showStorage(s){
 if(!s)return;
 $("storage").textContent=s.status+" · "+Math.round(s.used/1024)+" of "+Math.round(s.total/1024)+" KiB used · "+s.retention_days+" days · "+(s.indexing?"Indexing":s.records+" records");
 const problem=storageProblem(s);
 if(problem)$("storage").textContent+=" · "+problem;
 if(s.mount_error)$("storage").textContent+=" · Mount error "+s.mount_error;
 if(s.format_error)$("storage").textContent+=" · Storage error "+s.format_error;
 $("exportControls").style.display=s.export?"":"none";
}
function clockLabel(t){return t?new Date(1e3*(t+(lastData.offset||0))).toISOString().slice(11,16):"--:--"}function renderGraph(){
 if(!lastData)return;
 const canvas=$("history"),rect=canvas.getBoundingClientRect(),dpr=window.devicePixelRatio||1;
 const width=Math.round(rect.width*dpr),height=Math.round(rect.height*dpr);
 if(canvas.width!==width||canvas.height!==height){canvas.width=width;canvas.height=height}
 const ctx=canvas.getContext("2d");ctx.setTransform(dpr,0,0,dpr,0,0);
 const w=rect.width,h=rect.height,left=28,right=w-left-8,top=8,bottom=h-24,plotH=bottom-top,peak=1;
 ctx.clearRect(0,0,w,h);ctx.strokeStyle="#344456";ctx.lineWidth=1;ctx.beginPath();ctx.moveTo(left,top);ctx.lineTo(left,bottom);ctx.lineTo(left+right,bottom);ctx.stroke();
 ctx.fillStyle="#9aadc1";ctx.font="11px system-ui";ctx.textAlign="right";ctx.fillText("1",23,15);ctx.fillText("0",23,bottom);
 for(let n=0;n<=4;n++){const x=left+right*n/4;ctx.strokeStyle="#405267";ctx.beginPath();ctx.moveTo(x,top);ctx.lineTo(x,bottom);ctx.stroke();ctx.textAlign=n===0?"left":n===4?"right":"center";ctx.fillText(["30s","22s","15s","7s","now"][n],x,h-5)}
 const values=lastData.l.map(v=>v?Math.max(0,(v-1)/104):0),y=bottom-Math.min(1,lastData.t/peak)*plotH;
 ctx.save();ctx.setLineDash([5,4]);ctx.strokeStyle="#f4f7fb";ctx.beginPath();ctx.moveTo(left,y);ctx.lineTo(left+right,y);ctx.stroke();ctx.restore();
 if(values.length>1){ctx.strokeStyle="#39d5ff";ctx.lineWidth=2;ctx.beginPath();values.forEach((v,i)=>{const x=left+right*i/(values.length-1),py=bottom-Math.min(1,v/peak)*plotH;i?ctx.lineTo(x,py):ctx.moveTo(x,py)});ctx.stroke()}
 }function paintCalibration(e){const c=$("calibrate");if(c){const busy=String(e).startsWith("CALIBRATING");c.disabled=busy;c.classList.toggle("busy",busy)}}async function update(){if(!updating){updating=!0;try{const t=await fetch("/api/status",{cache:"no-store"});if(!t.ok)throw Error("HTTP "+t.status);const e=await t.json();showStorage(e.storage),lastData=e,$("state").textContent=e.s,$("state").className="MOTION"===e.s?"motion":"IDLE"===e.s?"idle":"",$("last").textContent=e.now>=17e8&&e.last>=17e8&&e.now>=e.last?clockLabel(e.last):"--:--",$("peak").textContent=null===e.peak?"—":String(e.peak).padStart(2,"0")+":00–"+String((e.peak+1)%24).padStart(2,"0")+":00",$("ntfyTest").disabled=!e.ntfy_enabled,$("hits").textContent=e.hits,$("threshold").textContent=Number(e.t).toFixed(2),$("calibrate")&&($("calibrate").textContent=String(e.s).startsWith("CALIBRATING")?e.s:"CALIBRATE",paintCalibration(e.s)),paintActionControls(!1),renderGraph()}catch(t){$("state").textContent="OFFLINE",$("state").className=""}finally{updating=!1}}}async function control(t){const e=["down","up","hitsDown","hitsUp"];e.forEach((t=>$(t).disabled=!0));try{const e=await fetch("/api/control?cmd="+t,{cache:"no-store"}),a=await e.text();if(!e.ok||a.startsWith("Could not"))throw Error(a);await update()}catch(t){}finally{e.forEach((t=>$(t).disabled=!1))}}update(),setInterval(update,1e3),window.onresize=renderGraph;
</script></body></html>)HTML";
