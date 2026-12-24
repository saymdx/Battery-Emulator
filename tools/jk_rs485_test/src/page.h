#pragma once
#include <Arduino.h>

static const char PAGE[] PROGMEM = R"HTML(<!DOCTYPE html>
<html lang="uk"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Перевірка RS485</title><style>
:root{--bg:#f3f4f6;--card:#fff;--text:#16181d;--soft:#5b6270;--line:#d9dce2;--bad:#b3261e;--ok:#1a7a3d}
@media(prefers-color-scheme:dark){:root{--bg:#14161a;--card:#1f2228;--text:#eceef2;--soft:#a3abba;--line:#353a44;--bad:#ff8a80;--ok:#7bd99a}}
*{box-sizing:border-box}body{margin:0 auto;padding:14px;max-width:760px;background:var(--bg);color:var(--text);font:16px/1.4 system-ui,sans-serif}
h1{font-size:21px;margin:4px 0 12px}h2{font-size:18px;margin:0 0 6px}
.card{background:var(--card);border:1px solid var(--line);border-radius:10px;padding:14px;margin-bottom:12px}
.soft{color:var(--soft);font-size:14px}.warn{color:var(--bad)}.ok{color:var(--ok)}
.big{display:grid;grid-template-columns:repeat(auto-fit,minmax(130px,1fr));gap:10px;margin:12px 0}.big b{display:block;font-size:20px}
.cells{display:grid;grid-template-columns:repeat(auto-fill,minmax(92px,1fr));gap:6px;margin:10px 0}
.cell{border:1px solid var(--line);border-radius:6px;padding:5px 8px}.cell span{color:var(--soft);font-size:13px;display:block}
table{border-collapse:collapse;width:100%;font-size:14px}th,td{text-align:right;padding:6px;border-top:1px solid var(--line)}th{color:var(--soft);font-weight:400}th:first-child,td:first-child{text-align:left}
a{color:inherit;display:inline-flex;align-items:center;min-height:44px;padding:8px 14px;border:1px solid var(--line);border-radius:8px;text-decoration:none}
</style></head><body><h1>Перевірка балансира JK по RS485</h1>
<div id="lost" class="card warn" hidden>Немає зв'язку з платою. Перевірте, чи телефон під'єднаний до Wi-Fi «JK-RS485-Test».</div>
<div class="card"><h2 id="verdict">Чекаю на дані…</h2><div id="hint" class="soft"></div></div>
<div id="found"></div>
<div class="card"><h2>Що видно на лінії</h2><table><thead><tr><th>Швидкість</th><th>запитів</th><th>байтів</th><th>відповідей</th></tr></thead><tbody id="speeds"></tbody></table>
<div class="soft">«Байтів»: скільки прийшло у відповідь, навіть якщо це не дані балансира.</div></div>
<div class="card"><a href="/api/log">Зберегти журнал</a></div>
<script>
const $=id=>document.getElementById(id);
function el(tag,cls,text){const e=document.createElement(tag);if(cls)e.className=cls;if(text!==undefined)e.textContent=text;return e}
const num=(v,d)=>v.toFixed(d).replace('.',',');
function verdict(s){
  if(s.found.length){
    if(s.found.every(b=>b.age>12000))return['warn','Балансир відповідав, але замовк','Перевірте дроти й живлення балансира.'];
    return['ok','RS485 працює, балансир відповідає','Збережіть журнал кнопкою внизу і надішліть його.'];
  }
  if(s.swapped)return['warn','Поміняйте місцями дроти A і B','Балансир чує плату, але дроти, схоже, переплутані.'];
  const heard=s.speeds.filter(x=>x.bytes);
  if(heard.length)return['warn','На лінії щось чути, але це не дані балансира','Швидкість '+heard.map(x=>x.baud).join(', ')+'. Спершу поміняйте місцями дроти A і B. Якщо не допоможе, збережіть журнал кнопкою внизу і надішліть його.'];
  if(s.rounds<3)return['','Шукаю…','Перевірка всіх швидкостей триває близько 10 секунд.'];
  return['warn','На лінії нікого не чути','Поміняйте місцями дроти A і B, перевірте живлення балансира і чи вибрано RS485 у застосунку JK.'];
}
function balancer(b){
  const c=el('div','card');c.append(el('h2','','Балансир з адресою '+b.address));
  const g=el('div','big'),add=(k,v)=>{const d=el('div');d.append(el('span','soft',k),el('b','',v));g.append(d)};
  add('Швидкість',b.baud+' бод');
  if(b.volts!=null){add('Напруга',num(b.volts,2)+' В');add('Бачить комірок',b.seen);add('Температура',num(b.temperature,1)+' °C')}
  if(b.set!=null){add('Налаштовано комірок',b.set);add('Балансування',b.on?'увімкнено':'вимкнено');add('Струм до',num(b.max/1000,1)+' А')}
  if(b.delta!=null)add('Розбаланс',b.delta+' мВ');
  c.append(g);
  const w=el('div','cells');b.cells.forEach((v,i)=>{if(!v)return;const e=el('div','cell');e.append(el('span','',i+1),el('b','',num(v/1000,3)));w.append(e)});c.append(w);
  c.append(el('div','soft','Відповідей '+b.answers+', пропущено '+b.missed+', остання '+num(b.age/1000,1)+' с тому'));
  return c}
function show(s){
  const [cls,title,hint]=verdict(s);$('verdict').className=cls;$('verdict').textContent=title;$('hint').textContent=hint;
  $('found').replaceChildren(...s.found.map(balancer));
  $('speeds').replaceChildren(...s.speeds.map(x=>{const r=el('tr');[x.baud+' бод'+(x.baud===s.baud?' (зараз)':''),x.sent,x.bytes,x.answers].forEach(v=>r.append(el('td','',v)));return r}))}
let busy=false;
function load(){if(busy)return;busy=true;fetch('/api/state',{signal:AbortSignal.timeout(4000)}).then(r=>r.json()).then(s=>{$('lost').hidden=true;show(s)}).catch(()=>{$('lost').hidden=false}).finally(()=>{busy=false})}
load();setInterval(load,1500);
</script></body></html>)HTML";
