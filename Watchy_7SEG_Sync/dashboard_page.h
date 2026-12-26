// The dashboard, served by portal.cpp. One self-contained page: the computer
// showing it is on the watch's own Wi-Fi and has no internet.
//
// To add a tool: put a <section> in here that calls api('name', {...}), and a
// matching on("/api/name", ...) in portal.cpp.
#pragma once
static const char DASHBOARD_HTML[] PROGMEM = R"HTML(<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Watchy dashboard</title>
<style>
:root{--bg:#f4f4f1;--card:#fff;--ink:#141414;--dim:#63635e;--line:#d6d6d0;--hot:#b3400e}
@media(prefers-color-scheme:dark){:root{--bg:#121212;--card:#1c1c1b;--ink:#ededea;--dim:#a3a39c;--line:#383836;--hot:#ff9a66}}
:root{color-scheme:light dark}
*{box-sizing:border-box}
body{margin:0;background:var(--bg);color:var(--ink);font:16px/1.45 system-ui,sans-serif}
header,main{max-width:760px;margin:auto;padding:16px}
header{display:flex;align-items:baseline;gap:16px;flex-wrap:wrap}
#clock{font:700 44px/1 ui-monospace,Menlo,Consolas,monospace;font-variant-numeric:tabular-nums}
#sub{color:var(--dim)}
nav{display:flex;gap:4px;flex-wrap:wrap;border-bottom:2px solid var(--ink);max-width:728px;margin:0 auto}
nav button{border:0;border-radius:6px 6px 0 0;background:none;padding:10px 14px}
nav button[aria-selected=true]{background:var(--ink);color:var(--bg)}
section{background:var(--card);border:1px solid var(--line);border-radius:8px;padding:16px;margin:0 0 16px}
h2{font-size:17px;margin:0 0 10px}
p{margin:0 0 10px;color:var(--dim)}
button,input,select,textarea{font:inherit;color:inherit;background:var(--bg);border:1px solid var(--line);border-radius:6px;padding:8px 12px;min-height:42px}
button{cursor:pointer}button.go{background:var(--ink);color:var(--bg);border-color:var(--ink)}
:focus-visible{outline:3px solid var(--hot);outline-offset:1px}
input[type=text],input[type=password],input[type=file],textarea{width:100%}
input[type=checkbox]{min-height:0;width:20px;height:20px;vertical-align:middle;accent-color:var(--ink)}
label{display:block;margin:0 0 10px}label>span{display:block;color:var(--dim);font-size:14px}
label.inline{display:flex;gap:10px;align-items:center}
.row{display:flex;gap:8px;align-items:center;flex-wrap:wrap;padding:8px 0;border-top:1px solid var(--line)}
.row>b{flex:1 1 160px;overflow-wrap:anywhere;font-weight:600}.row small{color:var(--dim)}
.bars{display:flex;gap:6px;align-items:flex-end;height:120px}.bars div{flex:1;text-align:center;font-size:12px;color:var(--dim)}
.bars i{display:block;background:var(--ink);min-height:1px;border-radius:2px 2px 0 0}
.days label{display:inline-flex;gap:4px;margin:0 8px 0 0;align-items:center}
#toast{position:fixed;left:50%;bottom:20px;transform:translateX(-50%);background:var(--ink);color:var(--bg);padding:10px 16px;border-radius:8px;max-width:90vw}
#toast:empty{display:none}
[hidden]{display:none!important}
</style></head><body>
<header><div id="clock">--:--</div><div id="sub">Connecting to the watch...</div></header>
<nav role="tablist"></nav>
<main>
<div data-tab="Watch">
 <section><h2>Clock</h2><p id="sync"></p><button class="go" id="settime">Set the watch from this device</button></section>
 <section><h2>Settings</h2>
  <label><span>Watch face</span><select data-set="face"><option value="0">7-segment</option><option value="1">Big digits</option><option value="2">Analog</option><option value="3">Words</option></select></label>
  <label><span>Vibrate on the clock</span><select data-set="chime"><option value="2">Long on the hour, short every 15 min</option><option value="1">Long on the hour</option><option value="0">Off</option></select></label>
  <label class="inline"><input type="checkbox" data-set="quiet"> No clock vibration from 23:00 to 7:00</label>
  <label class="inline"><input type="checkbox" data-set="light"> Light display</label>
  <label class="inline"><input type="checkbox" data-set="h12"> 12-hour clock</label>
  <label class="inline"><input type="checkbox" data-set="small"> Small text in books</label>
 </section>
 <section><h2>Steps</h2><div class="bars" id="steps"></div></section>
</div>
<div data-tab="Alarms"><section><h2>Alarms</h2><p>With no days ticked, an alarm rings once and turns itself off.</p><div id="alarms"></div></section></div>
<div data-tab="Codes">
 <section><h2>Login codes</h2><p>Codes appear on the watch only. Keys can be added and removed here, never read back.</p><div id="codes"></div></section>
 <section><h2>Add a code</h2><form id="addcode" autocomplete="off">
  <label><span>Name</span><input type="text" name="name" maxlength="24"></label>
  <label><span>Setup key, or the otpauth:// link from the QR code</span><input type="password" name="text" required></label>
  <label class="inline"><input type="checkbox" id="showkey"> Show the key</label>
  <button class="go">Add</button></form>
  <p style="margin-top:12px">Sites show the key behind a link like "can't scan the code?". Keep another copy: keys on the watch are not encrypted and are lost if it breaks.</p></section>
</div>
<div data-tab="Books">
 <section><h2>Books and notes</h2><p id="space"></p><div id="books"></div></section>
 <section><h2>Add text files</h2><form id="addbook">
  <label><span>.txt files</span><input type="file" accept=".txt,.md,.log,.csv,text/plain" multiple required></label>
  <label class="inline"><input type="checkbox" id="unwrap" checked> Join lines that were cut to a fixed width</label>
  <button class="go">Upload</button> <span id="up"></span></form></section>
 <section><h2>Write a note</h2><form id="note"><label><span>Title</span><input type="text" name="t" maxlength="40" required></label>
  <label><span>Text</span><textarea name="b" rows="8" required></textarea></label><button class="go">Save to the watch</button></form></section>
</div>
<div data-tab="Tools">
 <section><h2>Show a message on the watch</h2><form id="msg"><label><span>Message</span><input type="text" name="m" maxlength="110" required></label><button class="go">Show and buzz</button></form></section>
 <section><h2>Nearby Wi-Fi</h2><p>What the watch can hear right now.</p><button id="scan">Scan</button><div id="nets"></div></section>
 <section><h2>Location</h2><p id="place"></p><button id="forget">Forget my location and remembered places</button></section>
</div>
</main><div id="toast" role="status"></div>
<script>
const $=s=>document.querySelector(s),$$=s=>[...document.querySelectorAll(s)];let S=null,tt,skew=0;
function el(t,p,...c){const e=Object.assign(document.createElement(t),p||{});e.append(...c);return e}
function say(m){$('#toast').textContent=m;clearTimeout(tt);tt=setTimeout(()=>$('#toast').textContent='',4000)}
async function api(n,d){const r=await fetch('/api/'+n,d?{method:'POST',body:d instanceof FormData?d:new URLSearchParams(d)}:{});const x=await r.text();if(!r.ok)throw Error(x||'The watch refused that');return x}
async function act(n,d,ok){try{await api(n,d);if(ok)say(ok);await load();return true}catch(e){say(e.message=='Failed to fetch'?'Lost contact with the watch. Is this device still on its Wi-Fi?':e.message);return false}}
function tab(n){$$('[data-tab]').forEach(d=>d.hidden=d.dataset.tab!=n);$$('nav button').forEach(b=>b.setAttribute('aria-selected',b.textContent==n))}
$$('[data-tab]').forEach(d=>{const n=d.dataset.tab;$('nav').append(el('button',{textContent:n,type:'button',onclick:()=>tab(n)}));$('nav').lastChild.setAttribute('role','tab')});tab('Watch');
const kb=n=>n<1024?n+' B':n<1048576?(n/1024).toFixed(0)+' KB':(n/1048576).toFixed(1)+' MB';
function alarmRow(a,i){const on=el('input',{type:'checkbox',checked:a.on,ariaLabel:'Alarm '+(i+1)+' on'}),t=el('input',{type:'time',value:a.t,ariaLabel:'Time'});
 const ds='Sun Mon Tue Wed Thu Fri Sat'.split(' ').map((d,k)=>[d,el('input',{type:'checkbox',checked:!!(a.d>>k&1)})]);
 const save=()=>{const[h,m]=t.value.split(':');if(m!==undefined)act('alarm',{i,on:+on.checked,h:+h,m:+m,d:ds.reduce((x,[,c],k)=>x|c.checked<<k,0)},'Alarm saved')};
 [on,t,...ds.map(x=>x[1])].forEach(e=>e.onchange=save);
 return el('div',{className:'row'},on,t,el('div',{className:'days'},...ds.map(([d,c])=>el('label',{},c,d))))}
function draw(){
 skew=S.now*1000-Date.now();$('#sub').textContent='Battery '+S.volts.toFixed(2)+' V';
 $('#sync').textContent=S.synced?'Last exact sync: '+new Date(S.synced*1000).toLocaleString():'Not synced yet. Login codes need the exact time.';
 $$('[data-set]').forEach(e=>{const v=S.set[e.dataset.set];e.type=='checkbox'?e.checked=!!v:e.value=v});
 const top=Math.max(1,...S.steps),day=new Date(S.now*1000+S.offset*1000).getUTCDay();
 $('#steps').replaceChildren(...S.steps.map((n,i)=>{const b=el('i');b.style.height=80*n/top+'px';return el('div',{},''+n,b,'SMTWTFS'[(day-i+14)%7])}).reverse());
 $('#alarms').replaceChildren(...S.alarms.map(alarmRow));
 $('#codes').replaceChildren(...S.codes.map((n,i)=>el('div',{className:'row'},el('b',{textContent:n}),el('button',{textContent:'Remove',onclick:()=>confirm('Remove "'+n+'"? If this is your only copy, you could be locked out of that account.')&&act('codedel',{i,n},'Removed')}))));
 if(!S.codes.length)$('#codes').textContent='None yet.';
 $('#space').textContent=kb(S.free)+' free of '+kb(S.total);
 $('#books').replaceChildren(...S.books.map(b=>el('div',{className:'row'},el('b',{textContent:b.n}),el('small',{textContent:kb(b.s)}),el('button',{textContent:'Edit',hidden:b.s>60000,onclick:()=>editNote(b.n)}),el('button',{textContent:'Delete',onclick:()=>confirm('Delete "'+b.n+'"?')&&act('del',{f:b.n},'Deleted')}))));
 $('#place').textContent=S.fix?'Last known: '+S.lat.toFixed(3)+', '+S.lon.toFixed(3)+' '+S.city:'No location yet.'}
async function load(){S=JSON.parse(await api('state'));draw()}
setInterval(()=>{if(S)$('#clock').textContent=new Date(Date.now()+skew+S.offset*1000).toISOString().slice(11,19)},250);
$$('[data-set]').forEach(e=>e.onchange=()=>act('set',{k:e.dataset.set,v:e.type=='checkbox'?+e.checked:e.value},'Saved'));
$('#settime').onclick=()=>act('time',{ms:Date.now(),tz:-new Date().getTimezoneOffset()},'Watch set to this device\'s time');
$('#showkey').onchange=e=>$('#addcode').text.type=e.target.checked?'text':'password';
$('#addcode').onsubmit=async e=>{e.preventDefault();const f=e.target;if(await act('code',{name:f.elements.name.value,text:f.elements.text.value.trim()},'Added. Check it against your other copy.'))f.reset(),f.elements.text.type='password'};
function decode(buf){let t;try{t=new TextDecoder('utf-8',{fatal:true}).decode(buf)}catch(e){t=new TextDecoder('windows-1252').decode(buf)}return t.replace(/\r\n?/g,'\n')}
function unwrap(t){const l=t.split('\n').map(x=>x.trimEnd()),w=l.filter(x=>x.length>40).map(x=>x.length).sort((a,b)=>a-b),p=w[Math.floor(w.length*.9)]||0;
 if(p<45||p>90||w[w.length-1]>140)return t;let o='';l.forEach((x,i)=>{const n=l[i+1];o+=x;if(n===undefined)return;o+=x.length>p*.6&&n&&!/^\s/.test(n)?' ':'\n'});return o}
const clean=n=>(n.normalize('NFKD').replace(/[^\w .()-]/g,'').trim().replace(/^\.+/,'')||'untitled');
async function put(name,text){name=clean(name).slice(0,43);if(!/\.\w{2,4}$/.test(name))name=name.slice(0,39)+'.txt';const f=new FormData();f.append('f',new Blob([text]),name);await api('upload',f)}
$('#addbook').onsubmit=async e=>{e.preventDefault();const f=e.target.querySelector('input[type=file]');try{for(const x of f.files){$('#up').textContent='Sending '+x.name+'...';let t=decode(await x.arrayBuffer());if($('#unwrap').checked)t=unwrap(t);await put(x.name,t)}say('Uploaded');f.value=''}catch(r){say(r.message)}$('#up').textContent='';load()};
$('#note').onsubmit=async e=>{e.preventDefault();const f=e.target.elements;try{await put(f.t.value,f.b.value);say('Saved');e.target.reset()}catch(r){say(r.message)}load()};
async function editNote(n){try{const r=await fetch('/api/book?f='+encodeURIComponent(n));if(!r.ok)throw Error('Could not open it');$('#note').elements.t.value=n;$('#note').elements.b.value=await r.text();$('#note').scrollIntoView()}catch(e){say(e.message)}}
$('#msg').onsubmit=e=>{e.preventDefault();act('message',{m:e.target.elements.m.value},'Shown on the watch')};
$('#scan').onclick=async()=>{$('#nets').textContent='Listening...';try{const n=JSON.parse(await api('scan'));$('#nets').replaceChildren(...n.map(x=>el('div',{className:'row'},el('b',{textContent:x.n||'(hidden)'}),el('small',{textContent:'channel '+x.c+', '+x.r+' dBm'+(x.o?', open':'')}))))}catch(e){$('#nets').textContent=e.message}};
$('#forget').onclick=()=>confirm('Forget your location and all remembered places?')&&act('forget',{},'Forgotten');
load().catch(()=>$('#sub').textContent='Could not reach the watch. Reload to try again.');
</script></body></html>)HTML";
