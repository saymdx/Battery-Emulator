#include "jk_page.h"
#ifndef SMALL_FLASH_DEVICE

#include <functional>
#include "../../battery/BATTERIES.h"
#include "../../battery/JK-BALANCER-BATTERY.h"
#include "../../communication/nvm/comm_nvm.h"
#include "../../datalayer/datalayer.h"
#include "../../shunt/CAB500.h"
#include "index_html.h"
#include "webserver.h"

static const char PAGE[] PROGMEM = INDEX_HTML_HEADER HELP_SCRIPT INDEX_HTML_SUBPAGE_STYLE
    R"rawliteral(
.r{display:grid;grid-template-columns:minmax(0,1fr) auto;gap:4px 12px;text-align:left;font-size:15px;line-height:21px}
.r b{text-align:right}.why{color:var(--k7);font-size:14px;line-height:19px;text-align:left;margin:8px 0 0}
.bl{border-top:1px solid var(--k6);padding:10px 0;text-align:left;font-size:15px}
.bl .top{display:grid;grid-template-columns:minmax(0,1fr) 84px 44px;gap:8px;align-items:center}
.lk a{display:inline-block;padding:8px 18px 4px 0}.why a,.lk a{color:var(--k11)}.bl small{color:var(--k7);display:block;line-height:18px}.bad{color:var(--k19)!important}
.cs{display:grid;grid-template-columns:repeat(auto-fill,minmax(58px,1fr));gap:4px;margin:8px 0 0}
.cs span{background:var(--k8);border-radius:6px;padding:4px 0;text-align:center;font-size:13px}
.cs .hi{outline:2px solid #259460}.cs .lo{outline:2px solid var(--k19)}
.bt{display:flex;flex-wrap:wrap;gap:8px;margin-top:10px}.bt button{flex:1 1 140px}
.mt td input{width:92px!important}.mt button{padding:8px 10px}.x{padding:8px 0!important}
</style>
)rawliteral" INDEX_HTML_NAV_START
    "<button onclick=\"location.href='/settings?page=general'\">Налаштування</button>" INDEX_HTML_NAV_END R"rawliteral(
<h1>Балансири JK</h1>
<div class=settings-card id=sum></div>
<div class=settings-card><h3>Балансири</h3><div id=list></div>
<button class='wide go' id=find onclick="act('search')">Знайти балансири</button><div id=found></div>
<p class=why id=res></p></div>
<div class=settings-card><h3>Комірки</h3><div id=cells></div></div>
<div class=settings-card><h3>Вирівнювання груп</h3><div id=lev></div></div>
<div class=settings-card><h3>Калібрування мультиметром</h3>
<p class=why>Виміряйте мультиметром напругу кожної групи на крайніх комірках і впишіть її. Струму через батарею бути не повинно, балансування на цей час вимикається саме. Поправка діє на платі, у балансир нічого не записується.</p>
<div id=cal></div></div>
<script>
var W=['','чекаємо всі балансири й комірки','балансир мовчить','датчик струму мовчить','плавне зменшення за SOC','комірка близька до максимуму','батарея повна','батарея порожня','завелика різниця комірок','різна температура груп','плавний перехід','контактори розімкнено захистом','комірки розійшлися понад 50 мВ, балансири вирівнюють'];
var O=['дозволено замкнути','чекаємо всі балансири й комірки','комірка вище дозволеного','комірка нижче дозволеного','інвертор не послухав 0 А','балансир мовчить понад хвилину','датчик струму мовчить понад хвилину','немає ні сигналу інвертора, ні струму 15 хвилин','батарея порожня, чекаємо на заряд'];
var P={noanswer:'не відповідає',notjk:'це не JK',lost:'зв’язок втрачено',silent:'не чути'};
var R={name:'назву',cells:'кількість комірок',start:'напругу початку',current:'струм',switch:'вмикання балансування'};
var last='',rep=0;
function $(i){return document.getElementById(i)}
function esc(s){return String(s).replace(/[&<>"']/g,function(c){return '&#'+c.charCodeAt(0)+';'})}
function act(d,q,ask){if(ask&&!confirm(ask))return;fetch('/jkDo?do='+d+(q||''),{method:'POST'}).then(function(r){return r.text().then(function(t){if(!r.ok)alert(t);last='';load()})}).catch(function(){alert('Плата не відповідає')})}
function repl(n){rep=n;act('search')}
function move(n){var v=prompt('Новий номер для '+pad(n)+', від 1 до 8. Якщо він зайнятий, балансири поміняються номерами.');if(v)act('move','&n='+n+'&v='+encodeURIComponent(v))}
function put(id,h){var e=$(id);if(e.dataset.h!==h&&!e.contains(document.activeElement&&document.activeElement.tagName=='INPUT'?document.activeElement:null)){e.dataset.h=h;e.innerHTML=h}}
function row(a,b,c){return '<span>'+a+'</span><b'+(c?' class=bad':'')+'>'+b+'</b>'}
function pad(n){return 'JK-0'+n}
function why(j,k,t){var w=W[j[k]];if(t<100)w=(w?w+'; ':'')+'температура: до '+(k=='chWhy'&&t&&j.tA?j.tA+' А':t+' %');return w}
function tm(h){var m=Math.max(5,Math.round(h*12)*5);return (m>=60?Math.floor(m/60)+' год ':'')+(m%60?m%60+' хв':'')}
function dev(){$('lev').dataset.h='';var a=parseFloat($('lvA').value.replace(',','.'));if(a)act('discharger','&v='+a)}
function level(j){
var L=j.lev,h='',todo=[],W=0,cap=0;
j.list.forEach(function(b){var V=0;b.v.forEach(function(x){V+=x/1000});W=Math.max(W,V);if(b.lvAh>0)todo.push(b)});
if(!L.known)h='<p class=why>'+(j.list.length<2?'Потрібно хоча б дві групи.':'Ще збираю дані. Групи порівнюються, коли батарея зарядиться майже повністю.')+'</p>';
else if(!todo.length)h='<p class=why>Групи заряджені однаково, робити нічого не треба.</p>';
todo.forEach(function(b){var t=b.lvAh/L.A,on=b.lvS!=null,s;
if(!on)s='розрядіть на <b>'+b.lvAh.toFixed(1)+' А·год</b>, це '+tm(t);
else if(b.lvOff)s='<span class=bad><b>Вимкніть розрядник</b>: '+(b.lvOff==1?'час вийшов':'напруга комірки замала')+'</span>';
else s='розрядник працює, лишилося '+tm(t-b.lvS/3600);
h+='<div class=bl><div style="display:flex;justify-content:space-between;align-items:center;gap:10px"><span><b>'+pad(b.n)+'</b> '+s+'</span><button class="'+(on?'red':'go')+'" onclick="act(\'level\',\'&n='+b.n+'&v='+(on?0:1)+'\')">'+(on?'Завершити':'Почати')+'</button></div>'+(on||!b.want?'':'<small>Напруга зупинки на розряднику '+(b.want*(j.lfp?3:3.5)).toFixed(0)+' В</small>')+'</div>'});
if(todo.length)h+='<p class=why>Під’єднуйте розрядник до силових клем групи через запобіжник, коли контактори розімкнені. Увімкнули його – натисніть «Почати», вимкнули – «Завершити». Чи вистачило, покаже наступний повний заряд.</p>';
if(L.known)h+='<p class=why>Групи порівнюються лише майже повними. Різниця напруг на розрядженій батареї не враховується.</p>';
h+='<div class=bl><div class=r style="align-items:center"><span>Струм розрядника, А</span><input id=lvA type=text inputmode=decimal style="width:92px" value="'+L.A+'" onchange="dev()"></div>';
if(W){cap=Math.floor(1000/W)/10;h+='<small'+(L.A*W>120?' class=bad':'')+'>Це до '+Math.round(L.A*W)+' Вт.'+(L.A*W>120?' Для приладу на 150 Вт забагато, поставте до '+cap+' А.':'')+'</small>'}
put('lev',h+'</div>')}
function wires(b){var r=b.mOhm.filter(function(x){return x}),bad=[];if(!r.length&&!b.badW)return '';
b.v.forEach(function(x,i){if(b.badW>>>i&1)bad.push((i+1)+(b.mOhm[i]?' ('+b.mOhm[i]+' мОм)':''))});
return (r.length?'<small>Опір дротів '+Math.min.apply(0,r)+' – '+Math.max.apply(0,r)+' мОм</small>':'')+(bad.length?'<small class=bad>Перевірте контакт дроту комірки '+bad.join(', ')+'</small>':'')}
function serv(j){var s=j.srv,h='<div class=bl><h3>Обслуговування</h3>',no='<button onclick="act(\'service\',\'&v=0\')">Скасувати</button>';
if(s.on==1){h+='<p class=why>Заряд і розряд 0 А. '+(s.known?'Чекаємо, поки струм упаде нижче 1 А. Зараз '+j.A.toFixed(1)+' А.':'Плата не бачить струму. Вимкніть інвертор і підтвердьте це.')+'</p>';
if(s.known&&s.s>60)h+='<p class="why bad">Інвертор не зупиняється. Вимкніть його вручну, контактори розімкнуться після цього самі.</p>';
return h+'<div class=bt>'+(s.known?'':'<button class=go onclick="act(\'service\',\'&v=2\',\'Інвертор вимкнено, струму немає?\')">Інвертор вимкнено</button>')+no+'</div></div>'}
if(j.gpio&&!s.off)return h+'<p class=why>Розмикаємо контактори…</p></div>';
h+='<p class=why><b>'+(j.gpio?'Контактори розімкнено, можна працювати.':'Струму немає. Плата не керує контакторами, розімкніть їх самі.')+'</b> Щоб замінити балансир, натисніть біля нього «Замінити на новий». Перезапуск плати режим не вимикає.</p>';
h+=s.bad?'<p class="why bad">Ще не гаразд: '+esc(s.bad)+'.</p>':'<p class=why>Усі балансири на зв’язку, комірки в нормі.</p>';
if(s.notes)h+='<p class="why bad">Зверніть увагу: '+esc(s.notes)+'.</p>';
if(j.estop)h+='<p class=why>Контактори розімкнено ще й кнопкою на головній. Після завершення натисніть там «Замкнути контактори».</p>';
return h+'<div class=bt><button class=go'+(s.bad?' disabled':'')+' onclick="act(\'service\',\'&v=0\',\'Роботу закінчено, усе під’єднано? '+(j.gpio?'Контактори замкнуться, щойно інвертор їх попросить.':'')+'\')">'+(j.gpio?'Завершити й замкнути':'Завершити')+'</button></div></div>'}
function show(j){level(j);
var dt=j.max-j.min,h='<div class=r>';
if(j.ready)h+=row('SOC',j.soc.toFixed(1)+' %')+row('Напруга',j.V.toFixed(1)+' В')+row('Струм',j.sensor?(j.sensorOk?j.A.toFixed(1)+' А':'датчик мовчить'):'немає датчика',j.sensor&&!j.sensorOk)+row('Комірки',j.min.toFixed(3)+' – '+j.max.toFixed(3)+' В')+row('Різниця',Math.round(dt*1000)+' мВ')+row('Циклів',j.cycles.toFixed(1));
if(j.sensor)h+=row('Справжня ємність',j.cap.real?j.cap.real.toFixed(1)+' з '+j.cap.nom+' А·год':'ще не виміряна');
h+=row('Дозволений заряд',(j.srv?0:j.chA).toFixed(1)+' А')+row('Дозволений розряд',(j.srv?0:j.dsA).toFixed(1)+' А');
h+=row('Контактори',j.gpio?(j.closed?'замкнені':'розімкнені'):'плата ними не керує',j.gpio&&!j.closed)+'</div>';
var a=why(j,'chWhy',j.tCh),b=why(j,'dsWhy',j.tDs);
if(a)h+='<p class=why>Заряд: '+a+'.</p>';if(b)h+='<p class=why>Розряд: '+b+'.</p>';
if(j.sensor)h+='<p class=why>'+(j.cap.real?'Останній цикл показав '+j.cap.last.toFixed(1)+' А·год. <a href="#" onclick="act(\'capacity\',\'\',\'Забути виміряну ємність і рахувати за заданою?\');return false">Скинути</a>':'Ємність виміряється сама, коли батарея пройде від повної майже до порожньої або навпаки не довше ніж за 3 доби.')+'</p>';
if(j.srv){put('sum',h+serv(j))}else{
if(j.open)h+='<p class="why bad">Контактори: '+O[j.open]+'.</p>';
if(j.startNo)h+='<p class="why bad">Інвертор не запущено: SOC замалий або спрацював захист.</p>';
h+='<div class=bt>';
if(j.open==7||j.open==8)h+='<button class=go onclick="act(\'start\',\'\',\'Замкнути контактори на 2 хвилини, щоб інвертор запустився?\')">Запустити інвертор</button>';
if(j.open>=2&&j.open<=4)h+='<button class=red onclick="act(\'clear\',\'\',\'Причину усунено й батарею перевірено?\')">Дозволити контактори знову</button>';
h+='<button onclick="act(\'service\',\'&v=1\',\'Плата зупинить заряд і розряд, дочекається нульового струму й розімкне контактори. Почати?\')">Обслуговування</button>';
put('sum',h+'</div>')}
var ad={},nx=1;j.list.forEach(function(b){if(b.addr)ad[b.addr]=(ad[b.addr]||0)+1});h='';
j.list.forEach(function(b){var s,bad=true;for(;nx<b.n;nx++)h+='<div class=bl><div style="display:flex;justify-content:space-between;align-items:center"><span><b>'+pad(nx)+'</b> вільний номер</span>'+(j.can?'':'<button onclick="repl('+nx+')">Поставити новий</button>')+'</div></div>';nx=b.n+1;
if(!b.on)s=b.problem?P[b.problem]||b.problem:'підключаємо…';else if(!b.age&&!b.seen)s='чекаємо комірки…';else if(!b.want)s='бачить '+b.seen+', впишіть кількість комірок';else if(!b.fits)s='бачить '+b.seen+', а задано '+b.want;else{s='на зв’язку';bad=false}
h+='<div class=bl><div class=top><div><b>'+pad(b.n)+'</b> <span'+(bad?' class=bad':'')+'>'+s+'</span></div><input type=number min=1 max=24 value="'+(b.want||'')+'" placeholder="шт." aria-label="Кількість комірок" onchange="act(\'cells\',\'&n='+b.n+'&v=\'+this.value)"><button class="red x" aria-label="Прибрати" onclick="act(\'remove\',\'&n='+b.n+'\',\'Прибрати '+pad(b.n)+'?\')">✕</button></div><small>'+[esc(b.name),esc(b.model),b.t!=null?b.t+' °C':b.age||b.seen?'<span class=bad>без датчика температури</span>':'',b.bal===false?'балансування вимкнено':b.balA?'балансує '+b.balA+' А':'',b.maxA?'до '+b.maxA+' А':'',b.on&&b.rssi?b.rssi+' dBm':'',b.drops?'обривів: '+b.drops:''].filter(Boolean).join(' · ')+'</small>';
if(b.addr!=null&&!j.can){h+='<small>Номер на шині: '+b.addr+(ad[b.addr]>1?' <span class=bad>– однаковий у кількох</span>':'')+(b.addr!=b.n&&b.on?' <a href="#" onclick="act(\'address\',\'&n='+b.n+'\',\'Ця команда ще не перевірена. Плата порівняє налаштування балансира до й після, а зайву зміну поверне. Спробувати?\');return false">змінити на '+b.n+'</a>':'')+'</small>'}
if(!j.can)h+='<small class=lk><a href="#" onclick="repl('+b.n+');return false">Замінити на новий</a><a href="#" onclick="move('+b.n+');return false">Змінити номер</a></small>';
if(b.refused)h+='<small class=bad>Не прийняв '+(R[b.refused]||b.refused)+'</small>';h+='</div>'});
put('list',h||'<p class=why>Ще жодного. Увімкніть балансири й натисніть «Знайти балансири».</p>');
$('find').disabled=j.searching;$('find').textContent=j.searching?'Шукаю…':'Знайти балансири';
h=rep?'<p class=why>Новий балансир стане <b>'+pad(rep)+'</b>, кількість комірок залишиться. <a href="#" onclick="rep=0;last=\'\';load();return false">Скасувати</a></p>'+(j.searching||j.found.some(function(f){return !f.added})?'':'<p class="why bad">Нових балансирів не видно. Чи він увімкнений і не з’єднаний із телефоном?</p>'):'';j.found.forEach(function(f){h+='<div class="bl top" style="display:flex;justify-content:space-between;align-items:center"><span>'+esc(f.name||'без назви')+(f.rssi?' <small style="display:inline">'+f.rssi+' dBm</small>':'')+'</span>'+(f.added?'<span>додано</span>':(rep?'<button class=go onclick="act(\'replace\',\'&n='+rep+'&i='+f.i+'\');rep=0">Поставити '+pad(rep)+'</button>':'<button onclick="act(\'add\',\'&i='+f.i+'\')">Додати</button>'))+'</div>'});put('found',h);
$('res').textContent=j.result;
h='';j.list.forEach(function(b){if(!b.v.length)return;var v=b.v.map(function(x){return x*b.corr}),lo=Math.min.apply(0,v),hi=Math.max.apply(0,v),t=v.reduce(function(a,c){return a+c},0);
h+='<div class=bl><b>'+pad(b.n)+'</b> '+(t/1000).toFixed(2)+' В, різниця '+Math.round(hi-lo)+' мВ'+(b.age>5?' <span class=bad>'+b.age+' с тому</span>':'')+'<div class=cs>'+v.map(function(x){return '<span'+(hi-lo>2&&x==hi?' class=hi':hi-lo>2&&x==lo?' class=lo':'')+'>'+(x/1000).toFixed(3)+'</span>'}).join('')+'</div>'+wires(b)+'</div>'});
put('cells',h||'<p class=why>Ще немає даних.</p>');
h='';
if(j.cal){h+='<p class=why>Балансування вимкнене, лишилося '+Math.ceil(j.cal/60)+' хв.</p>'}
h+='<table class="tt mt"><tr><th>Група<th>Балансир<th>Мультиметр<th></tr>';
j.list.forEach(function(b){if(!b.v.length)return;var t=b.v.reduce(function(a,c){return a+c},0)/1000,n=b.v.length,mv=t*1000/n*(b.corr-1);h+='<tr><td>'+pad(b.n)+'<br><small>'+n+' ком.</small><td>'+t.toFixed(2)+' В'+(b.ratio?'<br><small>поправка '+(mv>0?'+':'')+mv.toFixed(1)+' мВ/ком.</small>':'')+'<td><input id=m'+b.n+' type=text inputmode=decimal'+(j.cal?'':' disabled')+' placeholder="В"><td><button'+(j.cal?'':' disabled')+' onclick="act(\'measured\',\'&n='+b.n+'&v=\'+encodeURIComponent($(\'m'+b.n+'\').value.replace(\',\',\'.\')))">OK</button></tr>'});
h+='</table><label style="display:flex;gap:10px;align-items:center;margin-top:12px;text-align:left"><input type=checkbox'+(j.trust?' checked':'')+' onchange="act(\'trust\',\'&v=\'+(this.checked?1:0))">Вірити мультиметру</label><p class=why>Вимкнено: усі балансири підганяються під перший, похибка мультиметра не заважає. Увімкнено: точною вважається напруга з мультиметра.</p><div class=bt>'+(j.cal?'<button class=go onclick="act(\'cal\',\'&v=0\')">Завершити</button>':'<button class=go onclick="act(\'cal\',\'&v=1\')">Почати</button>')+'<button class=dk onclick="act(\'forget\',\'\',\'Прибрати всі поправки?\')">Повернути як було</button></div>';
put('cal',h)}
function load(){fetch('/jk.json').then(function(r){if(!r.ok)return r.text().then(function(t){throw t});return r.json()}).then(show).catch(function(e){put('sum','<p class="why bad">'+(typeof e=='string'?esc(e):'Плата не відповідає')+'</p>')})}
load();setInterval(load,2000);
</script></body></html>)rawliteral";

// In webserver.cpp
void def_route_with_auth(const char* uri, AsyncWebServer& serv, WebRequestMethodComposite method,
                         std::function<void(AsyncWebServerRequest*)> handler);

static JkBalancerBattery* jk_battery() {
  return battery && user_selected_battery_type == BatteryType::JkBalancers ? static_cast<JkBalancerBattery*>(battery)
                                                                           : nullptr;
}

static const char* const TEXT = "text/plain; charset=utf-8";

// Returns what went wrong, or nullptr
static const char* run_action(JkBalancerBattery& jk, const String& action, int index, const String& value) {
  const uint8_t engaged = datalayer.system.status.contactors_engaged;
  const bool changes_battery = action == "add" || action == "remove" || action == "replace" || action == "move" ||
                               action == "cells" || action == "address";
  if (changes_battery && (engaged == 1 || engaged == 3)) {
    return "Спершу натисніть «Обслуговування» і дочекайтеся, поки контактори розімкнуться";
  }
  const bool exists = index >= 0 && index < JK_BALANCERS;
  if ((action == "remove" || action == "replace" || action == "move" || action == "cells" || action == "address" ||
       action == "measured" || action == "level") &&
      !exists) {
    return "Немає такого балансира";
  }
  if (action == "move" && jk.leveling()) {
    return "Спершу натисніть «Завершити» біля групи, що вирівнюється";
  }
  if (action == "search") {
    JkLock lock(jk_balancers.mutex);
    jk_balancers.search_wanted = true;
  } else if (action == "add") {
    return jk_add_balancer(value.toInt()) ? nullptr : "Не вдалося додати: вже 8 балансирів або його більше не видно";
  } else if (action == "replace") {
    if (user_selected_jk_can) {
      return "По CAN новому балансиру задайте в застосунку JK той самий номер на шині";
    }
    return jk_replace_balancer(index, value.toInt())
               ? nullptr
               : "Не вдалося: цей балансир уже має номер або його більше не видно";
  } else if (action == "move") {
    if (user_selected_jk_can) {
      return "По CAN номер задається в застосунку JK";
    }
    return jk_move_balancer(index, value.toInt() - 1) ? nullptr : "Номер має бути від 1 до 8";
  } else if (action == "remove") {
    jk_remove_balancer(index);
  } else if (action == "cells") {
    const int cells = value.toInt();
    if (cells < 1 || cells > JK_CELLS) {
      return "Від 1 до 24 комірок";
    }
    {
      JkLock lock(jk_balancers.mutex);
      jk_balancers.places[index].cells = (uint8_t)cells;
    }
    jk_save_places();
  } else if (action == "address") {
    JkLock lock(jk_balancers.mutex);
    if (user_selected_jk_can || !jk_balancers.readings[index].connected) {
      return "Балансир зараз не на зв’язку по Bluetooth";
    }
    jk_balancers.wanted.write_address |= 1 << index;
    strlcpy(jk_balancers.address_result, "Записую номер…", sizeof(jk_balancers.address_result));
  } else if (action == "service") {
    if (value == "1") {
      jk.user_starts_service();
    } else {
      return value == "2" ? jk.user_says_no_current() : jk.user_ends_service();
    }
  } else if (action == "start") {
    jk.user_starts_inverter();
  } else if (action == "clear") {
    jk.user_clears_trip();
  } else if (action == "cal") {
    jk.user_calibrates(value == "1");
  } else if (action == "measured") {
    return jk.user_measured(index, value.toFloat());
  } else if (action == "level") {
    return jk.user_levels(index, value == "1");
  } else if (action == "discharger") {
    if (jk.leveling()) {
      return "Спершу натисніть «Завершити» біля групи, що вирівнюється";
    }
    return JkBalancerBattery::user_sets_discharger(value.toFloat());
  } else if (action == "capacity") {
    jk.user_forgets_capacity();
  } else if (action == "forget") {
    jk.user_forgets_measurements();
  } else if (action == "trust") {
    user_selected_jk_trust_meter = value == "1";
    BatteryEmulatorSettingsStore settings;
    settings.saveBool("JKTRUST", user_selected_jk_trust_meter);
  } else {
    return "Невідома дія";
  }
  return nullptr;
}

void register_jk_routes(AsyncWebServer& server) {
  def_route_with_auth("/jk.json", server, HTTP_GET, [](AsyncWebServerRequest* request) {
    JkBalancerBattery* jk = jk_battery();
    if (!jk) {
      request->send(409, TEXT, "Виберіть у налаштуваннях батарею «JK балансири», збережіть і перезавантажте плату");
      return;
    }
    AsyncWebServerResponse* response = request->beginResponse(200, "application/json", jk->status_json());
    response->addHeader("Cache-Control", "no-store");
    request->send(response);
  });
  def_route_with_auth("/jkDo", server, HTTP_POST, [](AsyncWebServerRequest* request) {
    JkBalancerBattery* jk = jk_battery();
    auto get = [request](const char* name) {
      return request->hasParam(name) ? request->getParam(name)->value() : String();
    };
    const String action = get("do");
    const char* wrong =
        jk ? run_action(*jk, action, get("n").toInt() - 1, action == "add" || action == "replace" ? get("i") : get("v"))
           : "Не та батарея";
    request->send(wrong ? 409 : 200, TEXT, wrong ? wrong : "OK");
  });
  // After /jk.json and /jkDo: a route also answers for what is below it
  def_route_with_auth("/jk", server, HTTP_GET, [](AsyncWebServerRequest* request) {
    request->send(200, "text/html", reinterpret_cast<const uint8_t*>(PAGE), sizeof(PAGE) - 1);
  });

  def_route_with_auth("/cab500Speed", server, HTTP_POST, [](AsyncWebServerRequest* request) {
    const int kbps = request->hasParam("kbps") ? request->getParam("kbps")->value().toInt() : 0;
    if (!shunt || user_selected_shunt_type != ShuntType::Cab500) {
      request->send(409, TEXT, "Спершу збережіть CAB500 як датчик і перезавантажте плату");
    } else if (!static_cast<Cab500Shunt*>(shunt)->change_speed((uint16_t)kbps)) {
      request->send(409, TEXT, "Зараз не можна: контактори замкнені або зміна вже триває");
    } else {
      request->send(202, TEXT, "OK");
    }
  });
  def_route_with_auth("/cab500Speed", server, HTTP_GET, [](AsyncWebServerRequest* request) {
    const bool ours = shunt && user_selected_shunt_type == ShuntType::Cab500;
    request->send(200, TEXT, ours ? static_cast<Cab500Shunt*>(shunt)->speed_state() : "");
  });
}

#endif  // SMALL_FLASH_DEVICE
