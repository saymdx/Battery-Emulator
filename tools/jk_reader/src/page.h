#pragma once
#include <Arduino.h>

static const char PAGE[] PROGMEM = R"HTML(<!DOCTYPE html>
<html lang="uk"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Балансири JK</title><style>
:root{--bg:#f3f4f6;--card:#fff;--text:#16181d;--soft:#5b6270;--line:#d9dce2;--low:#1d5fc4;--high:#b3480b;--bad:#b3261e;--ok:#1a7a3d;--bar:#c9d3e3}
@media(prefers-color-scheme:dark){:root{--bg:#14161a;--card:#1f2228;--text:#eceef2;--soft:#a3abba;--line:#353a44;--low:#82b1ff;--high:#ffab73;--bad:#ff8a80;--ok:#7bd99a;--bar:#3c4658}}
*{box-sizing:border-box}body{margin:0 auto;padding:14px;max-width:760px;background:var(--bg);color:var(--text);font:16px/1.4 system-ui,sans-serif}
h1{font-size:21px;margin:4px 0 12px}h2{font-size:18px;margin:0;overflow-wrap:anywhere}
.card{background:var(--card);border:1px solid var(--line);border-radius:10px;padding:14px;margin-bottom:12px}
.row{display:flex;justify-content:space-between;align-items:center;gap:10px}.soft{color:var(--soft);font-size:14px}
.big{display:grid;grid-template-columns:repeat(auto-fit,minmax(130px,1fr));gap:10px;margin:12px 0}.big b{display:block;font-size:20px;font-variant-numeric:tabular-nums}
.cells{display:grid;grid-template-columns:repeat(auto-fill,minmax(92px,1fr));gap:6px;margin:10px 0}
.cell{border:1px solid var(--line);border-radius:6px;padding:5px 8px;font-variant-numeric:tabular-nums}.cell span{color:var(--soft);font-size:13px;display:block}
.low{border-color:var(--low)}.low b{color:var(--low)}.high{border-color:var(--high)}.high b{color:var(--high)}
.stale .cells,.stale .big{opacity:.45}.warn{color:var(--bad);margin:8px 0}.ok{color:var(--ok)}
button,.btn{font:inherit;min-height:44px;padding:8px 14px;border:1px solid var(--line);border-radius:8px;background:var(--card);color:var(--text);cursor:pointer;text-decoration:none;display:inline-flex;align-items:center}
button.main{background:#1d5fc4;border-color:#1d5fc4;color:#fff}button:disabled{opacity:.5}
.found{padding:8px 0;border-top:1px solid var(--line)}summary{cursor:pointer;padding:10px 0}
.wide{overflow-x:auto}table{border-collapse:collapse;width:100%;font-size:14px;font-variant-numeric:tabular-nums}th,td{text-align:right;padding:6px 6px;border-top:1px solid var(--line);white-space:nowrap}th{color:var(--soft);font-weight:400}th:first-child,td:first-child{text-align:left}
.chem{margin:10px 0}.chem button{flex:1;justify-content:center}
.check{display:flex;align-items:center;gap:10px;min-height:44px;margin:6px 0}.check input{width:22px;height:22px;flex:none}
.setup{border:1px solid var(--line);border-radius:8px;padding:10px;margin:10px 0}.setup .row+.row{margin-top:8px}.setup button{min-width:44px;justify-content:center}.setup b{min-width:28px;text-align:center}
#sys{text-align:center}</style></head><body><h1>Балансири JK по Bluetooth</h1>
<div id="lost" class="warn" hidden>Немає зв'язку з платою. Перевірте, чи телефон під'єднаний до Wi-Fi «JK-Reader».</div>
<div class="card"><h2>Хімія комірок</h2><div class="row chem"><button data-chem="1">LFP, залізофосфат</button><button data-chem="2">NMC</button></div><div id="chemNote" class="soft"></div></div>
<div id="total"></div><div id="devices"></div>
<div class="card"><div class="row"><h2>Пошук</h2><button class="main" id="scan">Шукати балансири</button></div>
<label class="check"><input type="checkbox" id="names" checked> Давати назви JK-01, JK-02… за порядком під'єднання</label>
<div id="hint" class="soft"></div><div id="found"></div><details id="othersBox"><summary>Інші пристрої Bluetooth поруч</summary><div id="others"></div></details></div>
<div class="card row"><a class="btn" href="/api/raw">Зберегти дані й журнал</a><button id="reset">Обнулити лічильники</button></div><div id="sys" class="soft"></div>
<script>
const $=id=>document.getElementById(id);
function el(tag,cls,text){const e=document.createElement(tag);if(cls)e.className=cls;if(text!==undefined)e.textContent=text;return e}
const num=(v,d)=>v==null?'—':v.toFixed(d).replace('.',',');
const post=url=>fetch(url,{method:'POST'}).then(load).catch(()=>{});
const STALE=5000;
const WHY={noanswer:'Балансир не відповідає, пробую далі. Закрийте застосунок JK на телефоні: балансир тримає лише одне з\'єднання.',silent:'Не чую цього балансира. Живлення на ньому є? Він не під\'єднаний до телефона чи іншої плати?',notjk:'Пристрій відповів, але це не схоже на балансир JK.',subscribe:'Балансир відповів, але не дозволив читати дані. Пробую ще раз.',lost:'Зв\'язок обірвався, під\'єднуюся знову.'};
function big(items){const b=el('div','big');for(const [k,v] of items){const d=el('div');d.append(el('span','soft',k),el('b','',v));b.append(d)}return b}
function edges(v){let lo=-1,hi=-1;v.forEach((x,i)=>{if(x>0){if(lo<0||x<v[lo])lo=i;if(hi<0||x>v[hi])hi=i}});return [lo,hi]}
const fresh=d=>d.connected&&d.v&&d.v.length&&d.age<STALE;
function device(d){
  const c=el('div','card'+(d.v&&!fresh(d)?' stale':''));
  const head=el('div','row'),title=el('div');title.append(el('h2','',(d.i+1)+'. '+d.name));
  title.append(el('div','soft',(d.model?d.model+' · ':'')+d.addr+(d.hw?' · плата '+d.hw+', прошивка '+d.sw:'')));
  const rm=el('button','','Прибрати');rm.onclick=()=>{if(confirm('Прибрати цей балансир зі списку?'))post('/api/remove?i='+d.i)};
  head.append(title,rm);c.append(head);
  if(!d.connected)c.append(el('div','warn',(WHY[d.problem]||'Під\'єднуюся…')+(d.code?' (код '+d.code+')':'')));
  else if(!d.v)c.append(el('div','soft','Під\'єднано, чекаю на дані…'));
  else if(d.age>=STALE)c.append(el('div','warn','Дані застаріли: останні були '+Math.round(d.age/1000)+' с тому.'));
  if(d.v&&!d.sure)c.append(el('div','warn','Формат даних не розпізнано впевнено, напруги можуть бути хибні. Збережіть сирі дані кнопкою внизу.'));
  if(d.v&&d.v.length){
    const [lo,hi]=edges(d.v),sum=d.v.reduce((a,b)=>a+b,0);
    const state=d.balancing?'іде':'не йде';
    const items=[['Напруга групи',num(sum,2)+' В'],['Комірок',d.v.filter(x=>x>0).length],['Розбаланс',lo<0?'—':num((d.v[hi]-d.v[lo])*1000,0)+' мВ'],['Балансування',state+(d.balancing?', '+num(Math.abs(d.balanceA),2)+' А':'')]];
    if(d.t&&d.t[0]!=null)items.push(['Температура плати',num(d.t[0],1)+' °C']);
    if(d.t)[1,2].forEach(i=>{if(d.t[i]!=null)items.push(['Датчик '+i,num(d.t[i],1)+' °C'])});
    c.append(big(items));
    const g=el('div','cells');d.v.forEach((v,i)=>{const e=el('div','cell'+(i===lo&&lo!==hi?' low':i===hi&&lo!==hi?' high':''));
      e.append(el('span','',(i+1)+(i===lo&&lo!==hi?' найнижча':i===hi&&lo!==hi?' найвища':'')),el('b','',num(v,3)));e.title='Опір дроту '+num(d.r[i],3)+' Ом';g.append(e)});c.append(g);
  }else if(d.v)c.append(el('div','warn','Балансир не бачить комірок.'));
  if(d.set&&d.can)c.append(setup(d));
  if(d.set)c.append(el('div','soft','Налаштовано в балансирі: '+d.set.cells+' комірок, старт від '+num(d.set.start,2)+' В і різниці '+num(d.set.trigger*1000,0)+' мВ, до '+num(d.set.max,1)+' А'));
  c.append(el('div','soft','Зв\'язок: '+(d.connected?'сигнал '+d.rssi+' дБм, ':'')+'оновлення '+num(d.interval/1000,1)+' с, найдовша пауза '+num(d.maxInterval/1000,1)+' с, отримано '+d.frames+', пошкоджено '+d.bad+', обривів '+d.drops));
  return c}
const draft={};
function setup(d){
  const b=el('div','setup'),busy=d.write==='busy',seen=d.v?d.v.filter(x=>x>0).length:0,n=draft[d.addr]??d.set.cells;
  const send=(what,v)=>post('/api/set?i='+d.i+'&addr='+encodeURIComponent(d.addr)+'&what='+what+'&value='+v);
  const r1=el('div','row'),r2=el('div','row'),step=el('div','row');
  r1.append(el('span','','Балансування '+(d.set.on?'увімкнено':'вимкнено')));
  const sw=el('button',d.set.on?'main':'',d.set.on?'Вимкнути':'Увімкнути');sw.disabled=busy;
  sw.onclick=()=>{if(d.set.on||confirm('Увімкнути балансування? У балансирі налаштовано '+d.set.cells+' комірок.'))send('balancing',d.set.on?0:1)};r1.append(sw);
  r2.append(el('span','','Комірок'));
  const change=k=>{draft[d.addr]=Math.min(24,Math.max(2,n+k));show(last)};
  const minus=el('button','','−'),plus=el('button','','+'),save=el('button',n!==d.set.cells?'main':'','Записати');
  minus.setAttribute('aria-label','Менше комірок');plus.setAttribute('aria-label','Більше комірок');
  minus.onclick=()=>change(-1);plus.onclick=()=>change(1);save.onclick=()=>{send('cells',n);delete draft[d.addr]};
  minus.disabled=plus.disabled=busy||d.set.on;save.disabled=busy||d.set.on||n===d.set.cells;
  const own='JK-'+String(d.i+1).padStart(2,'0');
  if(d.name!==own){const r=el('div','row'),nm=el('button','','Назвати '+own);nm.disabled=busy;nm.onclick=()=>send('name',1);r.append(el('span','','Назва '+d.name),nm);b.append(r)}
  step.append(minus,el('b','',n),plus,save);r2.append(step);b.append(r1,r2);
  if(d.set.on)b.append(el('div','soft','Щоб змінити кількість комірок, спершу вимкніть балансування.'));
  if(seen&&seen!==d.set.cells)b.append(el('div','warn','Балансир бачить '+seen+' комірок, а налаштовано '+d.set.cells+'.'));
  if(last&&last.wantV&&!busy&&(Math.abs(d.set.start-last.wantV)>.0015||Math.abs(d.set.max-last.wantA)>.0015))b.append(el('div','warn','Балансування ще не налаштоване під вибрану хімію: має бути від '+num(last.wantV,2)+' В, до '+num(last.wantA,1)+' А.'));
  if(d.write)b.append(el('div',d.write==='refused'?'warn':d.write==='ok'?'ok':'soft',{busy:'Записую…',ok:'Балансир підтвердив зміну.',refused:'Балансир не підтвердив зміну. Спробуйте ще раз.'}[d.write]));
  return b}
function total(list){
  if(list.length<2)return[];
  const ok=list.filter(fresh),c=el('div','card');c.append(el('h2','','Усі групи разом'));
  if(ok.length<list.length)c.append(el('div','warn','Свіжі дані є від '+ok.length+' із '+list.length+' груп.'));
  const v=ok.flatMap(d=>d.v).filter(x=>x>0);
  if(v.length){const lo=Math.min(...v),hi=Math.max(...v);c.append(big([['Напруга',num(v.reduce((a,b)=>a+b,0),1)+' В'],['Комірок',v.length],['Найнижча',num(lo,3)+' В'],['Найвища',num(hi,3)+' В'],['Розбаланс',num((hi-lo)*1000,0)+' мВ']]))}
  const w=el('div','wide'),t=el('table'),row=(tag,x)=>{const r=el('tr');x.forEach(y=>r.append(el(tag,'',y)));return r};
  t.append(row('th',['Група','В','мін','макс','мВ','баланс.','обривів','пауза, с','дБм']));
  list.forEach(d=>{const x=d.v?d.v.filter(y=>y>0):[],f=fresh(d)&&x.length,lo=Math.min(...x),hi=Math.max(...x);
    const r=row('td',[(d.i+1)+'. '+d.name,f?num(x.reduce((a,b)=>a+b,0),1):'—',f?num(lo,3):'—',f?num(hi,3):'—',f?num((hi-lo)*1000,0):'—',d.set?(d.set.on?'увімк':'вимк'):'—',d.drops,num(d.maxInterval/1000,1),d.connected?d.rssi:'немає']);if(!f)r.className='warn';t.append(r)});
  w.append(t);c.append(w);return[c]}
function foundRow(f,s){const r=el('div','found row'),t=el('div');t.append(el('div','',f.name||'(без назви)'),el('div','soft',f.addr+' · '+f.rssi+' дБм'));
  const b=el('button','','Під\'єднати');b.disabled=s.devices.length>=s.max;b.onclick=()=>post('/api/add?addr='+encodeURIComponent(f.addr)+'&name='+($('names').checked?1:0));r.append(t,b);return r}
// Redrawing under a finger would lose the tap
let last=null,held=false;
addEventListener('pointerdown',()=>{held=true});
for(const e of['pointerup','pointercancel'])addEventListener(e,()=>setTimeout(()=>{held=false},50));
function show(s){
  last=s;
  document.querySelectorAll('[data-chem]').forEach(b=>{const on=+b.dataset.chem===s.chem;b.className=on?'main':'';b.setAttribute('aria-pressed',on)});
  $('chemNote').textContent=s.chem?'У кожен балансир записується: балансування від '+num(s.wantV,2)+' В, струм до '+num(s.wantA,1)+' А.':'Виберіть хімію: плата запише в кожен балансир, від якої напруги балансувати (LFP 3,45 В, NMC 3,9 В), і струм 0,3 А.';
  $('sys').textContent='Плата працює '+Math.floor(s.uptime/3600)+' год '+Math.floor(s.uptime/60)%60+' хв, найменше вільної пам\'яті '+Math.round(s.heap/1024)+' КБ'+(s.restarts?', Bluetooth зависав, перезапусків: '+s.restarts:'');
  $('total').replaceChildren(...total(s.devices));$('devices').replaceChildren(...s.devices.map(device));
  const have=new Set(s.devices.map(d=>d.addr)),list=s.found.filter(f=>!have.has(f.addr)).sort((a,b)=>b.rssi-a.rssi),jk=list.filter(f=>f.jk),rest=list.filter(f=>!f.jk);
  $('found').replaceChildren(...jk.map(f=>foundRow(f,s)));$('others').replaceChildren(...rest.map(f=>foundRow(f,s)));$('othersBox').hidden=!rest.length;
  $('scan').disabled=s.scanning;$('scan').textContent=s.scanning?'Шукаю…':'Шукати балансири';
  $('hint').textContent=s.devices.length>=s.max?'Під\'єднано найбільшу кількість: '+s.max+'.':jk.length?'':s.scanning?'Це триває 15 секунд.':'Балансирів не видно. Живлення є? Застосунок JK на телефоні закрито?'}
let busy=false;
function load(){if(busy)return;busy=true;return fetch('/api/state',{signal:AbortSignal.timeout(4000)}).then(r=>r.json()).then(s=>{$('lost').hidden=true;if(!held)show(s)}).catch(()=>{$('lost').hidden=false}).finally(()=>{busy=false})}
$('scan').onclick=()=>post('/api/scan');document.querySelectorAll('[data-chem]').forEach(b=>{b.onclick=()=>{if(confirm('Записати налаштування для '+b.textContent+' в усі під\'єднані балансири?'))post('/api/chemistry?value='+b.dataset.chem)}});
$('reset').onclick=()=>post('/api/reset');
load();setInterval(load,1500);
</script></body></html>)HTML";
