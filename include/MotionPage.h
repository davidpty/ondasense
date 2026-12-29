#pragma once

const char motionPage[] PROGMEM = R"HTML(<!doctype html>
<html><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<style>
:root{color-scheme:dark;font:16px system-ui,sans-serif;background:#05080d;color:#eaf1fa}*{box-sizing:border-box}body{margin:0 auto;padding:20px;max-width:760px}
.status{border:1px solid #263548;border-radius:14px;padding:16px 20px;background:#101722;text-align:center}#state{font-size:2rem;font-weight:750;letter-spacing:.04em}#state.motion{color:#ff5364}#state.idle{color:#36db8b}.status-stats{display:grid;grid-template-columns:1fr 1fr;gap:8px;margin-top:10px;padding-top:9px;border-top:1px solid #263548}.status-stat{display:flex;justify-content:center;gap:8px;align-items:baseline}.status-stat span{color:#94a7bd;font-size:.8rem}.status-stat strong{font-size:1.1rem;font-weight:650;font-variant-numeric:tabular-nums}

section{background:#101722;border:1px solid #263548;border-radius:14px;padding:16px;margin-top:12px}canvas{width:100%;height:210px;display:block}
.ranges{display:grid;grid-template-columns:repeat(5,minmax(0,1fr));gap:7px}.ranges button,.setting-group button{min-height:44px;border:1px solid #405267;border-radius:9px;background:#1a2634;color:#eaf1fa;font:600 1rem system-ui;cursor:pointer;padding:0 2px}.ranges button.active,.mode-buttons button.active{background:#36db8b;color:#05080d;border-color:#36db8b}#ntfyTest:disabled{background:#242a31;color:#7a8490;border-color:#343b44;cursor:not-allowed}button.pressed{background:#36db8b!important;color:#05080d!important;border-color:#36db8b!important}
.settings{display:grid;grid-template-columns:1fr;gap:10px;text-transform:uppercase}.setting-group{border:1px solid #263548;border-radius:10px;padding:12px;min-width:0}.setting-pair{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:14px}.setting{min-width:0}.adjust{display:grid;grid-template-columns:96px minmax(0,1fr) 96px;gap:7px;align-items:center}.adjust button{padding:0}.adjust-value{display:flex;justify-content:center;align-items:baseline;gap:5px;min-width:0;white-space:nowrap;text-align:center;font-size:.9rem}.adjust-value span:first-child{color:#94a7bd}.adjust-value span:last-child{font-variant-numeric:tabular-nums;color:#cbd8e7;font-weight:650}.setting-group button{width:100%}.mode-buttons{display:flex;gap:7px;margin-top:14px}.mode-buttons button{flex:1;padding:0 7px;font-size:.82rem}.mode-buttons button.pending{opacity:.8;box-shadow:0 0 0 2px #f2be55 inset}.pending-note{font-size:.76rem;color:#f2be55;min-height:1em;margin:6px 2px 0}.action-row{display:grid;grid-template-columns:1fr 1fr;gap:8px;margin-top:6px}.action-row button{font-size:.82rem}#calibrate.busy{opacity:.48;cursor:not-allowed}
@media(max-width:520px){body{padding:14px}.status{padding:14px 12px}.status-stat{gap:5px}.status-stat strong{font-size:1rem}.ranges{grid-template-columns:repeat(5,minmax(0,1fr));gap:5px}.setting-pair{grid-template-columns:1fr}.adjust{grid-template-columns:56px minmax(0,1fr) 56px}.adjust-value{font-size:.85rem}}
</style></head><body>
<div class="status"><div id="state">CONNECTING</div><div class="status-stats"><div class="status-stat"><span>LAST</span><strong id="last">--:--</strong></div><div class="status-stat"><span>PEAK</span><strong id="peak">—</strong></div></div></div>
<section><canvas id="history"></canvas></section>
<section><div class="ranges" aria-label="History range">
<button data-view="-1" onclick="selectView(-1)">NOW</button><button data-view="0" onclick="selectView(0)">1H</button><button data-view="1" onclick="selectView(1)">6H</button><button data-view="2" onclick="selectView(2)">24H</button><button data-view="3" onclick="selectView(3)">7D</button>
</div></section>
<div class="settings">
<section class="setting-group"><div class="setting-pair">
<div class="setting"><div class="adjust"><button id="down" aria-label="Decrease threshold" onclick="control('down')">−</button><div class="adjust-value"><span>Threshold</span><span id="threshold">—</span></div><button id="up" aria-label="Increase threshold" onclick="control('up')">+</button></div></div>
<div class="setting"><div class="adjust"><button id="hitsDown" aria-label="Decrease confirmations" onclick="control('hits_down')">−</button><div class="adjust-value"><span>Confirmations</span><span id="hits">3</span></div><button id="hitsUp" aria-label="Increase confirmations" onclick="control('hits_up')">+</button></div></div>
</div><div class="mode-buttons"><button id="lw" onclick="setMode('lw')">LIGHTWEIGHT</button><button id="ha" onclick="setMode('ha')">HIGH ACCURACY</button></div><div id="modePending" class="pending-note"></div><div class="action-row"><button id="calibrate" onclick="control('calibrate')">CALIBRATE</button><button id="ntfyTest" onclick="control('ntfy_test')" disabled>TEST NOTIFICATION</button></div></section>
</div>
<script>
document.addEventListener("pointerdown",e=>{const b=e.target.closest("button");if(b&&!b.disabled){b.classList.add("pressed");clearTimeout(b._feedbackTimer);b._feedbackTimer=setTimeout(()=>b.classList.remove("pressed"),420)}});document.addEventListener("keydown",e=>{if(e.key==="Enter"||e.key===" "){const b=e.target.closest("button");if(b&&!b.disabled){b.classList.add("pressed");clearTimeout(b._feedbackTimer);b._feedbackTimer=setTimeout(()=>b.classList.remove("pressed"),420)}}});
const $=t=>document.getElementById(t);let view=-1,lastData=null,lastHistoryAt=0,historyLoading=!1,updating=!1,pendingMode="",pendingModeSince=0;function paintActionControls(t){["down","up","hitsDown","hitsUp"].forEach((e=>$(e).disabled=t))}function paintViews(t){document.querySelectorAll("[data-view]").forEach((e=>{const a=Number(e.dataset.view)===view;e.classList.toggle("active",a),e.disabled=t&&-1!==Number(e.dataset.view)}))}function selectView(t){view=t,paintViews(!1),renderGraph(),view>=0&&fetchHistory()}async function fetchHistory(){if(!historyLoading){historyLoading=!0;try{const t=await fetch("/api/history",{cache:"no-store"});if(!t.ok)throw Error("HTTP "+t.status);const e=await t.json();lastData&&(lastData.history=e.history,lastHistoryAt=Date.now(),renderGraph())}catch(t){}finally{historyLoading=!1}}}function clockLabel(t){return t?new Date(1e3*(t+(lastData.offset||0))).toISOString().slice(11,16):"--:--"}function renderGraph(){
 if(!lastData)return;
 const canvas=$("history"),rect=canvas.getBoundingClientRect(),dpr=window.devicePixelRatio||1;
 const width=Math.round(rect.width*dpr),height=Math.round(rect.height*dpr);
 if(canvas.width!==width||canvas.height!==height){canvas.width=width;canvas.height=height}
 const ctx=canvas.getContext("2d");ctx.setTransform(dpr,0,0,dpr,0,0);
 const w=rect.width,h=rect.height,left=28,right=w-left-8,top=8,bottom=h-24,plotH=bottom-top;
 ctx.clearRect(0,0,w,h);
 const live=view<0,offset=lastData.offset||0,history=lastData.history||[];
 let values=[],start=0,end=0,step=3600;
 if(live){values=lastData.l.map(v=>v?Math.max(0,(v-1)/104):0)}
 else{
  const duration=[3600,21600,86400,604800][view],unit=view===0?600:view<=2?3600:86400;
  const localNow=lastData.now+offset;
  end=Math.floor(localNow/unit)*unit+unit-offset;
  start=end-duration;step=unit;
  const slots=duration/600,newestBucket=Math.floor(lastData.now/600),firstBucket=Math.floor(start/600);
  values=Array.from({length:slots},(_,i)=>{const id=firstBucket+i,index=history.length-1-(newestBucket-id);return index>=0&&index<history.length?history[index]:0});
  if(view===3){const columns=Math.max(1,Math.floor(right)),grouped=Array(columns).fill(0);values.forEach((v,i)=>{grouped[Math.min(columns-1,Math.floor(i*columns/values.length))]+=v});values=grouped}
 }
 const peak=live?1:Math.max(1,...values);
 ctx.strokeStyle="#344456";ctx.lineWidth=1;ctx.beginPath();ctx.moveTo(left,top);ctx.lineTo(left,bottom);ctx.lineTo(left+right,bottom);ctx.stroke();
 ctx.fillStyle="#9aadc1";ctx.font="11px system-ui";ctx.textAlign="right";ctx.fillText(String(Number(peak.toFixed(2))),23,15);ctx.fillText("0",23,bottom);
 const labelTime=(epoch,format)=>{const date=new Date((epoch+offset)*1000);return format==="weekday"?["Sun","Mon","Tue","Wed","Thu","Fri","Sat"][date.getUTCDay()]:format==="date"?String(date.getUTCMonth()+1).padStart(2,"0")+"/"+String(date.getUTCDate()).padStart(2,"0"):String(date.getUTCHours()).padStart(2,"0")+":"+String(format==="tenmin"?date.getUTCMinutes():0).padStart(2,"0")};
 const tickStep=!live&&view===0?600:!live&&view===2?3600:step,ticks=live?4:(end-start)/tickStep;
 for(let n=0;n<=ticks;n++){
  const x=left+right*n/ticks;
  ctx.strokeStyle="#405267";ctx.lineWidth=n===0||n===ticks?1.5:1;ctx.beginPath();ctx.moveTo(x,top);ctx.lineTo(x,bottom);ctx.stroke();ctx.lineWidth=1;
  ctx.strokeStyle="#60748a";ctx.beginPath();ctx.moveTo(x,bottom);ctx.lineTo(x,bottom+4);ctx.stroke();
  let label="",labelX=x;
  if(live)label=["30s","22s","15s","7s","now"][n];else if(view===2){if(n%6===0||n===ticks)label=labelTime(start+n*tickStep,n===0||n===ticks?"date":"hour")}else if(view===3){if(n<ticks){label=labelTime(start+n*tickStep+43200,"weekday");labelX=left+right*(n+.5)/ticks}}else label=labelTime(start+n*tickStep,view===0?"tenmin":"hour");
  if(view===3&&n===ticks)continue;
  ctx.textAlign=view===3?"center":n===0?"left":n===ticks?"right":"center";ctx.fillText(label,labelX,h-5);
 }
 if(live){
  const y=bottom-Math.min(1,lastData.t/peak)*plotH;ctx.save();ctx.setLineDash([5,4]);ctx.strokeStyle="#f4f7fb";ctx.beginPath();ctx.moveTo(left,y);ctx.lineTo(left+right,y);ctx.stroke();ctx.restore();
  if(values.length>1){ctx.strokeStyle="#39d5ff";ctx.lineWidth=2;ctx.beginPath();values.forEach((v,i)=>{const x=left+right*i/(values.length-1),y=bottom-Math.min(1,v/peak)*plotH;i?ctx.lineTo(x,y):ctx.moveTo(x,y)});ctx.stroke()}
 }else{
  const slotW=right/values.length,barW=Math.max(1,slotW-1);ctx.fillStyle="#39d5ff";
  values.forEach((v,i)=>{if(v){const barH=Math.max(2,v/peak*plotH);ctx.fillRect(left+i*slotW,bottom-barH,barW,barH)}})
 }
}function paintMode(t){$("lw").classList.toggle("active","LW"===t),$("ha").classList.toggle("active","HA"===t),$("lw").classList.toggle("pending",!!pendingMode&&"LW"===pendingMode),$("ha").classList.toggle("pending",!!pendingMode&&"HA"===pendingMode),$("modePending").textContent=pendingMode?"Rebooting to apply…":"",$("lw").disabled=!!pendingMode,$("ha").disabled=!!pendingMode}function paintCalibration(t,e){const a=String(e).startsWith("CALIBRATING")||"HA"===t;$("calibrate").disabled=a,$("calibrate").classList.toggle("busy",a)}async function update(){if(!updating){updating=!0;try{const t=await fetch("/api/status",{cache:"no-store"});if(!t.ok)throw Error("HTTP "+t.status);const e=await t.json();lastData&&lastData.history&&(e.history=lastData.history),lastData=e,$("state").textContent=e.s,$("state").className="MOTION"===e.s?"motion":"IDLE"===e.s?"idle":"",$("last").textContent=e.now>=17e8&&e.last>=17e8&&e.now>=e.last?clockLabel(e.last):"--:--",$("peak").textContent=null===e.peak?"—":String(e.peak).padStart(2,"0")+":00–"+String((e.peak+1)%24).padStart(2,"0")+":00",$("ntfyTest").disabled=!e.ntfy_enabled,$("hits").textContent=e.hits,$("threshold").textContent=Number(e.t).toFixed(2),pendingMode&&(e.mode===pendingMode||Date.now()-pendingModeSince>45e3)&&(pendingMode=""),paintMode(pendingMode||e.mode);const a=String(e.s).startsWith("CALIBRATING");paintCalibration(e.mode,e.s),$("calibrate").textContent=a?e.s:"CALIBRATE",paintViews(!1),paintActionControls(!1),renderGraph(),view>=0&&Date.now()-lastHistoryAt>1e4&&fetchHistory()}catch(t){$("state").textContent="OFFLINE",$("state").className="",pendingMode&&Date.now()-pendingModeSince>45e3&&(pendingMode="",paintMode(lastData?lastData.mode:""))}finally{updating=!1}}}async function control(t){const e=["down","up","hitsDown","hitsUp"];e.forEach((t=>$(t).disabled=!0));try{const e=await fetch("/api/control?cmd="+t,{cache:"no-store"}),a=await e.text();if(!e.ok||a.startsWith("Could not"))throw Error(a);await update()}catch(t){}finally{e.forEach((t=>$(t).disabled=!1))}}async function setMode(t){if(!pendingMode){pendingMode="ha"===t?"HA":"LW",pendingModeSince=Date.now(),paintMode(pendingMode),"HA"===pendingMode&&paintCalibration("HA",lastData?lastData.s:"IDLE");try{const e=await fetch("/api/control?cmd="+t,{cache:"no-store"}),a=await e.text();if(!e.ok||a.startsWith("Could not"))throw Error(a);"Mode already active"===a&&(pendingMode="")}catch(t){pendingMode=""}pendingMode||(paintMode(lastData?lastData.mode:""),lastData&&paintCalibration(lastData.mode,lastData.s))}}selectView(-1),update(),setInterval(update,1e3),window.onresize=renderGraph;
</script></body></html>)HTML";
