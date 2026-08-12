#pragma once
#include <pgmspace.h>

// Stored entirely in flash – zero heap cost at rest.
// Served via server.send_P() which streams directly from flash.
static const char WEBSITE_HTML[] PROGMEM = R"rawliteral(<!DOCTYPE html>
<html lang="de">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>GLB Controller</title>
<style>
*{box-sizing:border-box;margin:0;padding:0}
body{font-family:monospace;background:#111;color:#ddd;font-size:14px}
#hdr{background:#0d1b2a;padding:6px 10px;display:flex;flex-wrap:wrap;gap:5px;align-items:center;border-bottom:1px solid #1e3a5f;position:sticky;top:0;z-index:9}
.st{background:#0d2137;border:1px solid #1e4060;padding:2px 7px;border-radius:10px;font-size:12px;white-space:nowrap}
.st.g{border-color:#1a6b1a;color:#7ddb7d}
.st.b{border-color:#1a4a8a;color:#7aadff}
.st.y{border-color:#8a6a00;color:#ffd070}
.st.r{border-color:#8a1a1a;color:#ff8080}
#rb{margin-left:auto;background:#7a1a1a;border:none;color:#fff;padding:3px 10px;border-radius:4px;cursor:pointer;font-size:12px}
#sn{color:#fff;font-weight:bold;font-size:13px;margin-right:6px;white-space:nowrap}
nav{display:flex;background:#0d1b2a;overflow-x:auto;border-bottom:2px solid #1e3a5f}
.tb{flex-shrink:0;padding:7px 13px;border:none;background:none;color:#888;cursor:pointer;font-size:12px;border-bottom:2px solid transparent;margin-bottom:-2px}
.tb.on{color:#fff;border-bottom-color:#4a9eff}
.pn{display:none;padding:12px;max-width:700px}
.pn.on{display:block}
#pn-bl.on,#pn-el.on,#pn-rl.on{max-width:1300px}
h3{color:#4a9eff;margin:10px 0 5px;font-size:12px;text-transform:uppercase;letter-spacing:.5px}
.rw{margin:6px 0;display:flex;align-items:center;gap:8px;flex-wrap:wrap}
.rw label{min-width:120px;color:#999;font-size:12px}
input[type=text],input[type=number],input[type=password],select{background:#0d1b2a;border:1px solid #2a4a6a;color:#ddd;padding:3px 7px;border-radius:3px;font-size:13px}
.btn{background:#0d4070;border:none;color:#fff;padding:4px 12px;border-radius:3px;cursor:pointer;font-size:12px}
.btn:hover{background:#1458a0}
.red{background:#6a1a1a!important}.red:hover{background:#8a2a2a!important}
.lb{background:#080808;border:1px solid #1a1a1a;padding:7px;font-size:11px;line-height:1.6;white-space:pre;overflow:auto;border-radius:3px;margin-top:6px}
table{width:100%;border-collapse:collapse;font-size:12px}
th{text-align:left;padding:3px 5px;color:#888;border-bottom:1px solid #222}
td{padding:3px 5px;border-bottom:1px solid #111;vertical-align:middle}
td input,td select{width:100%}
td input[type=checkbox]{width:auto}
.m{padding:5px 9px;border-radius:3px;margin:6px 0;font-size:12px;display:none}
.m.ok{background:#0a2a0a;color:#7ddb7d;display:block}
.m.er{background:#2a0a0a;color:#ff9090;display:block}
</style>
</head>
<body>
<div id="hdr">
 <span id="sn">...</span>
 <span class="st" id="su">...</span>
 <span class="st" id="sd">...</span>
 <span class="st" id="sh">...</span>
 <span class="st" id="sc2">...</span>
 <span class="st" id="sm">...</span>
 <span class="st" id="sb">...</span>
 <span class="st" id="sv">...</span>
 <span class="st" id="sc">...</span>
 <button id="rb" onclick="doReboot()">Reboot</button>
</div>
<nav>
 <button class="tb on" onclick="show('dash',this)">Dashboard</button>
 <button class="tb" onclick="show('wlan',this)">WLAN</button>
 <button class="tb" onclick="show('bl',this)">Boot-Log</button>
 <button class="tb" onclick="show('el',this)">Error-Log</button>
 <button class="tb" onclick="show('rl',this)">Running-Log</button>
 <button class="tb" onclick="show('ck',this)">Clock</button>
 <button class="tb" onclick="show('ms',this)">Manual Status</button>
 <button class="tb" onclick="show('te',this)">Timer Events</button>
 <button class="tb" onclick="show('ru',this)">Rule Events</button>
</nav>

<div class="pn on" id="pn-dash">
 <h3>Device Hostname</h3>
 <p style="font-size:11px;color:#666;margin-bottom:6px">Used as the WLAN hostname and as the syslog source identifier. Allowed characters: letters, digits, hyphen. Max 19 characters. A reboot is required for a change to take effect.</p>
 <div class="rw"><label>Hostname</label><input type="text" id="dhn" maxlength="19" style="width:180px"></div>
 <div class="rw"><button class="btn" onclick="saveDash()">Save Hostname</button></div>
 <div class="m" id="dashm"></div>

 <h3>Battery Capacity</h3>
 <p style="font-size:11px;color:#666;margin-bottom:6px">Current capacity is a runtime value (not persisted). Max capacity is the battery's rated capacity and is stored in the config file.</p>
 <div class="rw"><label>Current Capacity (Ah)</label><input type="number" id="bcc" step="0.001" min="0" style="width:100px"><button class="btn" onclick="setBattCap()">Set</button></div>
 <div class="rw"><label>Max Capacity (Ah)</label><input type="number" id="bcm" step="0.1" min="0" style="width:100px"><button class="btn" onclick="saveBattCapMax()">Save</button></div>
 <div class="m" id="battm"></div>

 <h3>Counted SoC</h3>
 <p style="font-size:11px;color:#666;margin-bottom:6px">Coulomb-counted state of charge (runtime value, not persisted).</p>
 <div class="rw"><label>SoC Counted (%)</label><input type="number" id="scc" step="0.1" min="0" max="110" style="width:100px"><button class="btn" onclick="setSocCounted()">Set</button></div>
 <div class="m" id="sccm"></div>

 <h3>Configuration Backup</h3>
 <p style="font-size:11px;color:#666;margin-bottom:6px">Save the complete configuration (clock, hostname, battery max capacity, timer events) to a text file, or restore it from a previously saved file.</p>
 <div class="rw"><a class="btn" href="/api/config/export" download="glb-config.txt">Download Config File</a></div>
 <div class="rw"><label>Restore from file</label><input type="file" id="cfgFile" accept=".txt"><button class="btn" onclick="doImportConfig()">Upload &amp; Apply</button></div>
 <div class="m" id="cfgm"></div>
</div>

<div class="pn" id="pn-wlan">
 <h3>WLAN Status</h3>
 <div class="rw"><label>Status</label><span id="ws">...</span></div>
 <div class="rw"><label>Network (SSID)</label><span id="wn">...</span></div>
 <div class="rw"><label>IP Address</label><span id="wi">...</span></div>
 <div class="rw"><label>Signal (RSSI)</label><span id="wr">...</span></div>
 <h3>Reset Credentials</h3>
 <div class="rw"><button class="btn red" onclick="wReset()">Clear credentials &amp; reboot into portal</button></div>
 <h3>Manual Connect</h3>
 <div class="rw"><label>SSID</label><input type="text" id="ms2" maxlength="32"></div>
 <div class="rw"><label>Password</label><input type="password" id="mp2" maxlength="64"></div>
 <div class="rw"><button class="btn" onclick="wConnect()">Save &amp; Reboot</button></div>
 <div class="m" id="wm"></div>
</div>

<div class="pn" id="pn-bl">
 <h3>Boot / Recent Log <button class="btn" onclick="loadBL()" style="margin-left:8px">Refresh</button></h3>
 <p style="font-size:11px;color:#666;margin-top:4px">Shows the last 16 messages including early boot phase.</p>
 <div class="lb" id="blb">Loading...</div>
</div>

<div class="pn" id="pn-el">
 <h3>Error Log — Initial (Boot) <button class="btn" onclick="loadEL()" style="margin-left:8px">Refresh</button></h3>
 <p style="font-size:11px;color:#666;margin-top:4px">Errors captured during boot / initialisation phase.</p>
 <div class="lb" id="elib">Loading...</div>
 <h3 style="margin-top:14px">Error Log — Rolling (Runtime)</h3>
 <p style="font-size:11px;color:#666;margin-top:4px">Most recent runtime errors (ring buffer, up to 10).</p>
 <div class="lb" id="erlb">Loading...</div>
</div>

<div class="pn" id="pn-rl">
 <h3>Running Log <button class="btn" onclick="loadRL()" style="margin-left:8px">Refresh</button></h3>
 <p style="font-size:11px;color:#666;margin-top:4px">General rolling log — all levels (latest at bottom).</p>
 <div class="lb" id="rlb">Loading...</div>
</div>

<div class="pn" id="pn-ck">
 <h3>NTP Settings</h3>
 <div class="rw"><label>NTP Mode</label>
  <select id="ntm">
   <option value="0">Off (no sync)</option>
   <option value="1">Once (sync on boot)</option>
   <option value="2">Always (periodic sync)</option>
  </select></div>
 <div class="rw"><label>NTP Server</label><input type="text" id="nts" maxlength="63" style="width:200px"></div>
 <div class="rw"><label>Timezone offset (h)</label><input type="number" id="ntz" min="-12" max="14" style="width:60px"></div>
 <h3>Manual Time Override</h3>
 <p style="font-size:11px;color:#666;margin-bottom:6px">Applied only when NTP mode is Off.</p>
 <div class="rw"><label>Date / Time</label><input type="text" id="mnt" placeholder="2026-07-08 14:30:00" style="width:180px"></div>
 <div class="rw"><button class="btn" onclick="saveCk()">Save Clock Settings</button></div>
 <div class="m" id="ckm"></div>
</div>

<div class="pn" id="pn-ms">
 <h3>Manual Status Override</h3>
 <div class="rw"><label>Mode</label>
  <select id="mmd" onchange="mchg()">
   <option value="0">Deactivated (Off)</option>
   <option value="2">Neutral-Standby</option>
   <option value="3">Batt Charging</option>
   <option value="4">Line Feeding</option>
  </select></div>
 <div class="rw" id="rl"><label>Level</label>
  <select id="mlv">
   <option value="1">Level 1 (low)</option>
   <option value="2">Level 2 (medium)</option>
   <option value="3">Level 3 (high)</option>
  </select></div>
 <div class="rw" id="rd"><label>Duration (min)</label><input type="number" id="mdr" value="60" min="1" max="480" style="width:70px"></div>
 <div class="rw"><button class="btn" onclick="applyMd()">Apply Immediately</button></div>
 <div class="m" id="msm"></div>
</div>

<div class="pn" id="pn-te">
 <h3>Timer Events (daily)</h3>
 <p style="font-size:11px;color:#666;margin-bottom:8px">Each enabled event fires once per day at the given time.</p>
 <table><thead><tr><th>#</th><th>Time HH:MM</th><th>Action</th><th>Level</th><th>Duration (min, 0=no limit)</th><th>Enable</th><th></th></tr></thead>
 <tbody id="ttb"></tbody></table>
 <div class="m" id="tem"></div>
</div>

<div class="pn" id="pn-ru">
 <h3>Rules</h3>
 <p style="color:#555;font-size:12px;padding:8px 0">Reserved for future use. No rules defined.</p>
</div>

<script>
var curTab='dash';
function show(t,b){
 curTab=t;
 document.querySelectorAll('.pn').forEach(function(e){e.classList.remove('on');});
 document.querySelectorAll('.tb').forEach(function(e){e.classList.remove('on');});
 document.getElementById('pn-'+t).classList.add('on');
 b.classList.add('on');
 if(t==='bl')loadBL();
 if(t==='el')loadEL();
 if(t==='rl')loadRL();
 if(t==='ck')loadCk();
 if(t==='te')loadTe();
 if(t==='wlan')loadWifi();
 if(t==='dash')loadDash();
}

function setIfNotFocused(id,val){
 var e=document.getElementById(id);
 if(document.activeElement!==e)e.value=val;
}

function fu(s){
 var d=Math.floor(s/86400),h=Math.floor(s%86400/3600),m=Math.floor(s%3600/60),se=s%60;
 if(d>0)return d+'d '+h+'h '+m+'m';
 if(h>0)return h+'h '+m+'m '+se+'s';
 return m+'m '+se+'s';
}

function upd(){
 fetch('/api/status').then(function(r){return r.json();}).then(function(d){
  document.getElementById('sn').textContent=d.hostname;
  document.title='GLB Controller | '+d.hostname;
  document.getElementById('su').textContent='Up: '+fu(d.uptime_s);
  document.getElementById('sd').textContent=d.date+' '+d.time;
  var h=document.getElementById('sh');
  h.textContent='Heap: '+Math.round(d.heap_free/1024)+'kB';
  h.className='st '+(d.heap_free<8000?'r':d.heap_free<16000?'y':'');
  var cc=document.getElementById('sc2');
  cc.textContent='CPU: '+d.cpu_pct.toFixed(1)+'%';
  cc.className='st '+(d.cpu_pct>80?'r':d.cpu_pct>50?'y':'g');
  var mm=document.getElementById('sm');
  var modeTxt=d.mode;
  if(d.mode_id==3&&d.level_charging>0)modeTxt+=' L'+d.level_charging;
  if(d.mode_id==4&&d.level_feeding>0)modeTxt+=' L'+d.level_feeding;
  mm.textContent='Opp-Mode: '+modeTxt+(d.timer_s>0?' ('+fu(d.timer_s)+')':'');
  mm.className='st '+(d.mode_id==3?'b':d.mode_id==4?'g':d.mode_id==0?'r':'');
  var bb=document.getElementById('sb');
  bb.textContent='Battery: '+d.bat_status;
  bb.className='st '+(d.bat_status_id>=4&&d.bat_status_id<=6?'g':d.bat_status_id<=1?'r':'y');
  document.getElementById('sv').textContent=d.voltage_v.toFixed(1)+'V';
  var sc=document.getElementById('sc');
  sc.textContent=Math.round(d.soc_pct)+'% SoC';
  sc.className='st '+(d.soc_pct>50?'g':d.soc_pct>20?'y':'r');
 }).catch(function(){});
 if(curTab==='dash')loadDash();
}

function loadWifi(){
 fetch('/api/wifi').then(function(r){return r.json();}).then(function(d){
  document.getElementById('ws').textContent=d.connected?'Connected':'Not connected (AP mode)';
  document.getElementById('wn').textContent=d.ssid||'(none)';
  document.getElementById('wi').textContent=d.ip;
  document.getElementById('wr').textContent=d.connected?d.rssi+' dBm':'–';
 }).catch(function(){});
}

function wReset(){
 if(!confirm('Clear all WiFi credentials and reboot into setup portal?'))return;
 fetch('/api/wifi/reset',{method:'POST'}).then(function(){showM('wm','Rebooting into portal…',true);});
}

function wConnect(){
 var s=document.getElementById('ms2').value.trim();
 var p=document.getElementById('mp2').value;
 if(!s){showM('wm','SSID cannot be empty.',false);return;}
 var fd=new URLSearchParams();fd.append('ssid',s);fd.append('pass',p);
 fetch('/api/wifi/connect',{method:'POST',body:fd}).then(function(r){return r.json();})
  .then(function(d){showM('wm',d.ok?'Credentials saved – rebooting…':d.err,d.ok);});
}

function loadBL(){
 fetch('/api/logs/boot').then(function(r){return r.json();}).then(function(d){
  document.getElementById('blb').textContent=d.lines.length?d.lines.join('\n'):'(empty)';
 }).catch(function(){document.getElementById('blb').textContent='Error loading log.';});
}

function loadEL(){
 fetch('/api/logs/errors').then(function(r){return r.json();}).then(function(d){
  document.getElementById('elib').textContent=d.initial.length?d.initial.join('\n'):'(no boot errors)';
  document.getElementById('erlb').textContent=d.rolling.length?d.rolling.join('\n'):'(no runtime errors)';
 }).catch(function(){
  document.getElementById('elib').textContent='Error loading log.';
  document.getElementById('erlb').textContent='Error loading log.';
 });
}

function loadRL(){
 fetch('/api/logs/running').then(function(r){return r.json();}).then(function(d){
  document.getElementById('rlb').textContent=d.lines.length?d.lines.join('\n'):'(empty)';
 }).catch(function(){document.getElementById('rlb').textContent='Error loading log.';});
}

function loadCk(){
 fetch('/api/clock').then(function(r){return r.json();}).then(function(d){
  document.getElementById('ntm').value=d.ntp_mode;
  document.getElementById('nts').value=d.ntp_server;
  document.getElementById('ntz').value=d.tz_h;
 }).catch(function(){});
}

function loadDash(){
 fetch('/api/dashboard').then(function(r){return r.json();}).then(function(d){
  setIfNotFocused('dhn',d.hostname);
  setIfNotFocused('bcc',d.batt_cap_ah.toFixed(3));
  setIfNotFocused('bcm',d.batt_cap_max_ah.toFixed(1));
  setIfNotFocused('scc',d.soc_counted_pct.toFixed(1));
 }).catch(function(){});
}

function saveDash(){
 var h=document.getElementById('dhn').value.trim();
 var fd=new URLSearchParams();fd.append('hostname',h);
 fetch('/api/dashboard',{method:'POST',body:fd}).then(function(r){return r.json();})
  .then(function(d){showM('dashm',d.ok?'Saved. Reboot required to apply.':d.err,d.ok);});
}

function setBattCap(){
 var v=document.getElementById('bcc').value;
 var fd=new URLSearchParams();fd.append('value_ah',v);
 fetch('/api/battery/capacity',{method:'POST',body:fd}).then(function(r){return r.json();})
  .then(function(d){showM('battm',d.ok?'Current capacity set.':d.err,d.ok);});
}

function saveBattCapMax(){
 var v=document.getElementById('bcm').value;
 var fd=new URLSearchParams();fd.append('value_ah',v);
 fetch('/api/battery/capacity_max',{method:'POST',body:fd}).then(function(r){return r.json();})
  .then(function(d){showM('battm',d.ok?'Max capacity saved.':d.err,d.ok);});
}

function setSocCounted(){
 var v=document.getElementById('scc').value;
 var fd=new URLSearchParams();fd.append('value_pct',v);
 fetch('/api/battery/soc_counted',{method:'POST',body:fd}).then(function(r){return r.json();})
  .then(function(d){showM('sccm',d.ok?'SoC Counted set.':d.err,d.ok);});
}

function doImportConfig(){
 var f=document.getElementById('cfgFile').files[0];
 if(!f){showM('cfgm','No file selected.',false);return;}
 if(!confirm('This will overwrite the current configuration. Continue?'))return;
 var r=new FileReader();
 r.onload=function(){
  fetch('/api/config/import',{method:'POST',headers:{'Content-Type':'text/plain'},body:r.result})
   .then(function(res){return res.json();})
   .then(function(d){showM('cfgm',d.ok?'Config imported. Reboot recommended to apply.':d.err,d.ok);})
   .catch(function(){showM('cfgm','Import failed.',false);});
 };
 r.onerror=function(){showM('cfgm','Could not read file.',false);};
 r.readAsText(f);
}

function saveCk(){
 var fd=new URLSearchParams();
 fd.append('ntp_mode',document.getElementById('ntm').value);
 fd.append('ntp_server',document.getElementById('nts').value);
 fd.append('tz_h',document.getElementById('ntz').value);
 fd.append('manual_time',document.getElementById('mnt').value);
 fetch('/api/clock',{method:'POST',body:fd}).then(function(r){return r.json();})
  .then(function(d){showM('ckm',d.ok?'Saved.':d.err,d.ok);});
}

function mchg(){
 var v=document.getElementById('mmd').value;
 var sl=v=='3'||v=='4';
 document.getElementById('rl').style.display=sl?'':'none';
 document.getElementById('rd').style.display=sl?'':'none';
}

function applyMd(){
 var fd=new URLSearchParams();
 fd.append('mode',document.getElementById('mmd').value);
 fd.append('level',document.getElementById('mlv').value);
 fd.append('duration',document.getElementById('mdr').value);
 fetch('/api/mode',{method:'POST',body:fd}).then(function(r){return r.json();})
  .then(function(d){showM('msm',d.ok?'Applied.':d.err,d.ok);});
}

function sel2(a,b){return a==b?' selected':'';}
function pad2(n){return(n<10?'0':'')+n;}

function loadTe(){
 fetch('/api/timers').then(function(r){return r.json();}).then(function(d){
  var tb=document.getElementById('ttb');
  tb.innerHTML='';
  d.timers.forEach(function(t,i){
   var tr=document.createElement('tr');
   tr.innerHTML='<td>'+(i+1)+'</td>'+
    '<td><input type="text" id="th'+i+'" value="'+pad2(t.hour)+'" style="width:34px" maxlength="2">'+
    ':<input type="text" id="tm'+i+'" value="'+pad2(t.min)+'" style="width:34px" maxlength="2"></td>'+
    '<td><select id="ta'+i+'">'+
     '<option value="2"'+sel2(t.mode,2)+'>Neutral-Standby</option>'+
     '<option value="3"'+sel2(t.mode,3)+'>Batt Charging</option>'+
     '<option value="4"'+sel2(t.mode,4)+'>Line Feeding</option>'+
    '</select></td>'+
    '<td><select id="tl'+i+'">'+
     '<option value="1"'+sel2(t.level,1)+'>1</option>'+
     '<option value="2"'+sel2(t.level,2)+'>2</option>'+
     '<option value="3"'+sel2(t.level,3)+'>3</option>'+
    '</select></td>'+
    '<td><input type="number" id="td'+i+'" value="'+t.duration_min+'" min="0" max="480" style="width:52px"></td>'+
    '<td style="text-align:center"><input type="checkbox" id="te'+i+'"'+(t.enabled?' checked':'')+' style="width:auto"></td>'+
    '<td><button class="btn" onclick="saveTe('+i+')">Save</button></td>';
   tb.appendChild(tr);
  });
 }).catch(function(){});
}

function saveTe(i){
 var fd=new URLSearchParams();
 fd.append('idx',i);
 fd.append('hour',document.getElementById('th'+i).value);
 fd.append('min',document.getElementById('tm'+i).value);
 fd.append('mode',document.getElementById('ta'+i).value);
 fd.append('level',document.getElementById('tl'+i).value);
 fd.append('duration',document.getElementById('td'+i).value);
 fd.append('enabled',document.getElementById('te'+i).checked?'1':'0');
 fetch('/api/timer',{method:'POST',body:fd}).then(function(r){return r.json();})
  .then(function(d){showM('tem',d.ok?'Timer '+(i+1)+' saved.':d.err,d.ok);});
}

function doReboot(){
 if(!confirm('Reboot the controller?'))return;
 fetch('/api/reboot',{method:'POST'}).then(function(){showM('wm','Rebooting…',true);});
}

function showM(id,txt,ok){
 var e=document.getElementById(id);
 if(!e)return;
 e.textContent=txt;e.className='m '+(ok?'ok':'er');
 setTimeout(function(){e.textContent='';e.className='m';},5000);
}

mchg();
loadWifi();
loadDash();
upd();
setInterval(upd,1000);
</script>
</body>
</html>
)rawliteral";
