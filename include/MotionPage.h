#pragma once

const char motionPage[] PROGMEM = R"HTML(<!doctype html>
<html><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<style>
:root{color-scheme:dark;font:16px system-ui,sans-serif;background:#05080d;color:#eaf1fa}*{box-sizing:border-box}body{margin:0 auto;padding:20px;max-width:760px}
.status{border:1px solid #263548;border-radius:14px;padding:16px 20px;background:#101722;text-align:center}#state{font-size:2rem;font-weight:750;letter-spacing:.04em}#state.motion{color:#ff5364}#state.idle{color:#36db8b}.status-stats{display:grid;grid-template-columns:1fr 1fr;gap:8px;margin-top:10px;padding-top:9px;border-top:1px solid #263548}.status-stat{display:flex;justify-content:center;gap:8px;align-items:baseline}.status-stat span{color:#94a7bd;font-size:.8rem}.status-stat strong{font-size:1.1rem;font-weight:650;font-variant-numeric:tabular-nums}

section{background:#101722;border:1px solid #263548;border-radius:14px;padding:16px;margin-top:12px}canvas{width:100%;height:210px;display:block}.timeframe-title{text-align:center;font-weight:650;color:#94a7bd;margin:0 0 6px;min-height:1.2em}
.settings-panel button,.action-row button{min-height:44px;border:1px solid #405267;border-radius:9px;background:#1a2634;color:#eaf1fa;font:600 1rem system-ui;cursor:pointer;padding:0 2px}.mode-buttons button.active{background:#36db8b;color:#05080d;border-color:#36db8b}#ntfyTest:disabled{background:#242a31;color:#7a8490;border-color:#343b44;cursor:not-allowed}button.pressed{background:#36db8b!important;color:#05080d!important;border-color:#36db8b!important}
.settings-panel{display:block}.settings-panel summary{font-weight:700;padding:2px}.settings-body{padding-top:14px}.setting-pair{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:12px}.setting{min-width:0;border:1px solid #263548;border-radius:10px;padding:12px}.setting-title{text-align:center;color:#94a7bd;font-size:.78rem;font-weight:650;letter-spacing:.04em;margin-bottom:8px}.adjust{display:grid;grid-template-columns:44px minmax(0,1fr) 44px;gap:8px;align-items:center}.adjust button{padding:0}.adjust-value{display:grid;justify-items:center;gap:2px;min-width:0;white-space:nowrap;text-align:center;font-size:.85rem}.adjust-value span:first-child{color:#94a7bd}.adjust-value span:last-child{font-variant-numeric:tabular-nums;color:#cbd8e7;font-weight:700;font-size:1.05rem}.settings-panel button{width:100%}.export-grid{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:10px;margin-top:14px}.export-grid label{display:grid;gap:5px;color:#94a7bd;font-size:.8rem}.export-grid input{width:100%;min-width:0}.export-grid button{grid-column:1/-1}.settings-divider{border:0;border-top:1px solid #263548;margin:16px 0}.storage-actions{display:grid;gap:8px}.storage-actions p{margin:0}.storage-actions button{max-width:100%}.mode-buttons{display:flex;gap:7px;margin-top:14px}.mode-buttons button{flex:1;padding:0 7px;font-size:.82rem}.mode-buttons button.pending{opacity:.8;box-shadow:0 0 0 2px #f2be55 inset}.pending-note{font-size:.76rem;color:#f2be55;min-height:1em;margin:6px 2px 0}.action-row{display:grid;grid-template-columns:1fr 1fr;gap:8px;margin-top:6px}.action-row.single-action{grid-template-columns:1fr}.action-row button{font-size:.82rem}#calibrate.busy{opacity:.48;cursor:not-allowed}
@media(max-width:520px){body{padding:14px}.status{padding:14px 12px}.status-stat{gap:5px}.status-stat strong{font-size:1rem}.setting-pair,.export-grid{grid-template-columns:1fr}.export-grid button{grid-column:auto}.adjust{grid-template-columns:44px minmax(0,1fr) 44px}}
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
<div id="timeframeTitle" class="timeframe-title">Live</div><canvas id="history"></canvas><div id="graphNote" hidden></div></section>
<section><details class="settings-panel"><summary>Settings &amp; History</summary><div class="settings-body">
<div class="setting-pair">
<div class="setting"><div class="setting-title">THRESHOLD</div><div class="adjust"><button id="down" aria-label="Decrease threshold" onclick="control('down')">−</button><div class="adjust-value"><span>Current</span><span id="threshold">—</span></div><button id="up" aria-label="Increase threshold" onclick="control('up')">+</button></div></div>
<div class="setting"><div class="setting-title">CONFIRMATIONS</div><div class="adjust"><button id="hitsDown" aria-label="Decrease confirmations" onclick="control('hits_down')">−</button><div class="adjust-value"><span>Current</span><span id="hits">3</span></div><button id="hitsUp" aria-label="Increase confirmations" onclick="control('hits_up')">+</button></div></div>
</div>
<hr class="settings-divider"><p id="storage"></p>
<div class="export-grid" id="exportControls">
<label>From <input type="text" id="from" inputmode="numeric" placeholder="DD/MM/YYYY" maxlength="10" autocomplete="off"></label>
<label>To <input type="text" id="to" inputmode="numeric" placeholder="DD/MM/YYYY" maxlength="10" autocomplete="off"></label>
<button onclick="downloadCSV()">Export CSV</button>
</div>
<hr class="settings-divider"><div class="storage-actions"><button onclick="resetHistory()">Reset history</button></div>
<hr class="settings-divider"><div class="storage-actions"><button id="ntfyTest" onclick="control('ntfy_test')" disabled>Test Notification</button></div>
</div></details></section>
)HTML"
#if !CSI_HIGH_ACCURACY_MODE
"<section><div class=\"action-row single-action\"><button id=\"calibrate\" onclick=\"control('calibrate')\">CALIBRATE</button></div></section>"
#endif
R"HTML(
<script>
document.addEventListener("pointerdown",e=>{const b=e.target.closest("button");if(b&&!b.disabled){b.classList.add("pressed");clearTimeout(b._feedbackTimer);b._feedbackTimer=setTimeout(()=>b.classList.remove("pressed"),420)}});document.addEventListener("keydown",e=>{if(e.key==="Enter"||e.key===" "){const b=e.target.closest("button");if(b&&!b.disabled){b.classList.add("pressed");clearTimeout(b._feedbackTimer);b._feedbackTimer=setTimeout(()=>b.classList.remove("pressed"),420)}}});
const $=t=>document.getElementById(t);let lastData=null,updating=!1,view=0,historyData=null,historyState="idle",historyRequest=0,historyRetryAt=0;function paintActionControls(t){["down","up","hitsDown","hitsUp"].forEach((e=>$(e).disabled=t))}
function storageProblem(s){
 if(!s)return "";
 if(s.status==="mount failed")return "History unavailable. LittleFS mount failed.";
 if(s.status==="capacity")return "History unavailable. Check the flash partition layout and capacity.";
 if(s.status==="error")return "Storage write failed. Check History storage for details.";
 return "";
}
function downloadCSV(){
 const parseDate=value=>{const match=/^(\d{2})\/(\d{2})\/(\d{4})$/.exec(value.trim());if(!match)return null;const day=Number(match[1]),month=Number(match[2]),year=Number(match[3]),date=new Date(0);date.setUTCHours(0,0,0,0);date.setUTCFullYear(year,month-1,day);if(date.getUTCFullYear()!==year||date.getUTCMonth()!==month-1||date.getUTCDate()!==day)return null;return `${match[3]}${match[2]}${match[1]}`};
 const fromText=$("from").value.trim(),toText=$("to").value.trim(),from=fromText?parseDate(fromText):"",to=toText?parseDate(toText):"";
 if((fromText||toText)&&(!from||!to||from>to))return alert("Enter both dates as DD/MM/YYYY in order, or leave both empty for all history.");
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
 const unitIndex=Math.min(3,Math.max(0,Math.floor(Math.log(Math.max(1,s.total))/Math.log(1024)))),unit=["B","KB","MB","GB"][unitIndex],scale=1024**unitIndex;
 $("storage").textContent=Number(s.records).toLocaleString()+" records · "+(s.used/scale).toFixed(unitIndex?1:0)+"/"+(s.total/scale).toFixed(unitIndex?1:0)+" "+unit;
 const problem=storageProblem(s);
 if(problem)$("storage").textContent+=" · "+problem;
 if(s.mount_error)$("storage").textContent+=" · Mount error "+s.mount_error;
 if(s.format_error)$("storage").textContent+=" · Storage error "+s.format_error;
 $("exportControls").style.display=s.export?"":"none";
}
const timeframeNames=["Live","15 min","1 hour","6 hours","24 hours","7 days","31 days"];function paintTimeframe(){$("timeframeTitle").textContent=timeframeNames[view]}function cycleView(direction){view=(view+direction+7)%7;paintTimeframe();historyData=null;historyState=view?"loading":"idle";historyRetryAt=0;renderGraph();if(view)fetchHistory(true)}
$("history").addEventListener("pointerup",e=>{const r=e.currentTarget.getBoundingClientRect();cycleView(e.clientX<r.left+r.width/2?-1:1)});
async function fetchHistory(force=false){if(!view||(!force&&historyState==="loading"))return;const requestedView=view,request=++historyRequest;historyState="loading";renderGraph();try{const response=await fetch("/api/history?v="+(requestedView-1)+"&m=0",{cache:"no-store"});if(!response.ok)throw Error();const data=await response.json();if(!Array.isArray(data.history))throw Error();if(request===historyRequest&&view===requestedView){data.view=requestedView;data.at=Date.now();historyData=data;historyState=data.history.some(value=>Number.isFinite(value))?"loaded":"empty";historyRetryAt=0;renderGraph()}}catch(e){if(request===historyRequest&&view===requestedView){historyState="error";historyRetryAt=Date.now()+5000;renderGraph()}}}
function clockLabel(t){return t?new Date(1e3*(t+(lastData.offset||0))).toISOString().slice(11,16):"--:--"}function renderGraph(){
 if(!lastData)return;
 const canvas=$("history"),rect=canvas.getBoundingClientRect(),dpr=window.devicePixelRatio||1;
 const width=Math.round(rect.width*dpr),height=Math.round(rect.height*dpr);
 if(canvas.width!==width||canvas.height!==height){canvas.width=width;canvas.height=height}
 const ctx=canvas.getContext("2d");ctx.setTransform(dpr,0,0,dpr,0,0);
 const w=rect.width,h=rect.height,left=28,right=w-left-8,top=8,bottom=h-24,plotH=bottom-top;
 ctx.clearRect(0,0,w,h);
 const historical=view>0,values=historical?(historyData?.history||[]):lastData.l.map(v=>v?Math.max(0,(v-1)/104):0),peak=historical?Math.max(1,...values.filter(v=>v!==null)):1;
 ctx.strokeStyle="#344456";ctx.lineWidth=1;ctx.beginPath();ctx.moveTo(left,top);ctx.lineTo(left,bottom);ctx.lineTo(left+right,bottom);ctx.stroke();
 ctx.fillStyle="#9aadc1";ctx.font="11px system-ui";ctx.textAlign="right";ctx.fillText(String(peak),23,15);ctx.fillText("0",23,bottom);
 if(historical&&historyData){
  const end=historyData.end,start=end-values.length*historyData.step,axis=historyData.axis||[];
  for(const mark of axis){
   const x=left+right*(mark[0]*60)/(end-start);
   ctx.strokeStyle="#405267";ctx.beginPath();ctx.moveTo(x,top);ctx.lineTo(x,bottom);ctx.stroke();
   if(!mark[1])continue;
   ctx.textAlign=mark[0]===0?"left":mark[0]*60===end-start?"right":"center";ctx.fillText(mark[1],x,h-5);
  }
 }else if(!historical){const labels=["60s","45s","30s","15s","now"];for(let n=0;n<=4;n++){const x=left+right*n/4;ctx.strokeStyle="#405267";ctx.beginPath();ctx.moveTo(x,top);ctx.lineTo(x,bottom);ctx.stroke();ctx.textAlign=n===0?"left":n===4?"right":"center";ctx.fillText(labels[n],x,h-5)}}
 if(historical&&(!historyData||historyState==="empty")){ctx.fillStyle="#9aadc1";ctx.textAlign="center";ctx.fillText(historyState==="empty"?"History unavailable":historyState==="error"?"Unable to load history":"Loading history…",left+right/2,top+plotH/2);return}
 if(historical){const slotW=right/values.length;ctx.fillStyle="#39d5ff";values.forEach((v,i)=>{if(v===null)return;ctx.fillRect(left+i*slotW,bottom-Math.max(1,v/peak*plotH),Math.max(1,slotW-1),Math.max(1,v/peak*plotH))})}
 else{const y=bottom-Math.min(1,lastData.t)*plotH;ctx.save();ctx.setLineDash([5,4]);ctx.strokeStyle="#f4f7fb";ctx.beginPath();ctx.moveTo(left,y);ctx.lineTo(left+right,y);ctx.stroke();ctx.restore();if(values.length>1){ctx.strokeStyle="#39d5ff";ctx.lineWidth=2;ctx.beginPath();values.forEach((v,i)=>{const x=left+right*i/(values.length-1),py=bottom-Math.min(1,v)*plotH;i?ctx.lineTo(x,py):ctx.moveTo(x,py)});ctx.stroke()}}
}function paintCalibration(e){const c=$("calibrate");if(c){const busy=String(e).startsWith("CALIBRATING");c.disabled=busy;c.classList.toggle("busy",busy)}}async function update(){if(!updating){updating=!0;try{const t=await fetch("/api/status",{cache:"no-store"});if(!t.ok)throw Error("HTTP "+t.status);const e=await t.json();showStorage(e.storage),lastData=e,$("state").textContent=e.s,$("state").className="MOTION"===e.s?"motion":"IDLE"===e.s?"idle":"",$("last").textContent=e.now>=17e8&&e.last>=17e8&&e.now>=e.last?clockLabel(e.last):"--:--",$("peak").textContent=null===e.peak?"—":String(e.peak).padStart(2,"0")+":00–"+String((e.peak+1)%24).padStart(2,"0")+":00",$("ntfyTest").disabled=!e.ntfy_enabled,$("hits").textContent=e.hits,$("threshold").textContent=Number(e.t).toFixed(2),$("calibrate")&&($("calibrate").textContent=String(e.s).startsWith("CALIBRATING")?e.s:"CALIBRATE",paintCalibration(e.s)),paintActionControls(!1),renderGraph(),view&&(!historyData||Date.now()-historyData.at>10000)&&historyState!=="loading"&&Date.now()>=historyRetryAt&&fetchHistory()}catch(t){$("state").textContent="OFFLINE",$("state").className=""}finally{updating=!1}}}async function control(t){const e=["down","up","hitsDown","hitsUp"];e.forEach((t=>$(t).disabled=!0));try{const e=await fetch("/api/control?cmd="+t,{cache:"no-store"}),a=await e.text();if(!e.ok||a.startsWith("Could not"))throw Error(a);await update()}catch(t){}finally{e.forEach((t=>$(t).disabled=!1))}}paintTimeframe(),update(),setInterval(update,1e3),window.onresize=renderGraph;
</script></body></html>)HTML";
