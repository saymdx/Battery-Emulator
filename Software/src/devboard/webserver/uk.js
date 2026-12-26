// Ukrainian wording for the web interface.
//
// Embedded gzipped by tools/embed_uk_js.py at build time and served as /uk.js; every page loads it
// ahead of its content (INDEX_HTML_HEADER). The pages themselves stay in the English of the upstream
// project, so its changes keep merging and a text missing here simply shows in English. What the
// script replaces: text as it arrives on the page (also what a poll swaps in later), placeholders,
// and the words of alert(), confirm() and prompt(). Script, style, preformatted text and DTC
// descriptions are left alone, and so are the values of form fields.
//
// One entry per line, English|Ukrainian, without the colon a label ends with. "\n" is a line break.
(function () {
  var D = {};
  `
Back to main page|На головну
Reboot|Перезавантажити
Edit|Змінити
Save|Зберегти
Start|Старт
Stop|Стоп
Enable|Увімкнути
Disable|Вимкнути
Yes|Так
No|Ні
None|Немає
Unknown|Невідомо
unknown|невідомо
True|Так
False|Ні
Open|Розімкнено
Closed|Замкнено
Fault|Помилка
Not valid|Недійсно
Not valid 1|Недійсно 1
Not valid 2|Недійсно 2
UNKNOWN|НЕВІДОМО
UNKNOWN or CONTACTORS OPEN|невідомо або контактори розімкнені
SNA|немає даних
NOT_ACTIVE|не активний
OPEN|розімкнено
CLOSED|замкнено
DISCONNECTED|від’єднано
STANDBY|очікування
CHARGING|заряджання
FAULT|помилка
N/A|немає даних
not available|немає даних
Interface|Інтерфейс
Username|Логін
Password|Пароль
Leave blank to keep unchanged|Порожньо = без змін
Hardware configuration|Обладнання плати

Hostname:|Ім’я плати в мережі
(also Access Point SSID, MQTT topics)|(також назва точки доступу й тем MQTT)
Use static IP address|Постійна IP-адреса
Local IP|IP-адреса плати
Gateway|Шлюз
Subnet mask|Маска підмережі
DNS server|Сервер DNS
NTP server|Сервер часу (NTP)
Broadcast Wi-Fi Access Point|Власна точка доступу Wi-Fi
Access Point password|Пароль точки доступу
Wifi channel 0-14|Канал Wi-Fi 0-14

Battery config|Параметри батареї
Battery|Батарея
Inspection mode (never close contactors, keep DTCs)|Режим перевірки (не замикати контактори, зберігати DTC)
Digital HVIL (2024+)|Цифровий HVIL (2024+)
Right hand drive|Праве кермо
Country code|Код країни
Map region|Регіон карт
Chassis type|Тип кузова
Pack type|Тип батарейного блока
Manual charging power, watt|Потужність заряду вручну, Вт
Manual discharge power, watt|Потужність розряду вручну, Вт
Use estimated SOC|Розрахунковий SOC
Use estimated charge limits|Розрахункові ліміти заряду
Battery interface|Інтерфейс батареї
Battery chemistry|Хімія батареї
Autodetect|Автовизначення
Double battery|Подвійна батарея
Triple battery|Потрійна батарея
2ⁿᵈ interface|Інтерфейс 2-ї батареї
3ʳᵈ interface|Інтерфейс 3-ї батареї
Parallel headroom tracking|Точний розподіл заряду між батареями

Inverter config|Інвертор
Inverter protocol|Протокол інвертора
Inverter interface|Інтерфейс інвертора
Pylon, send group (0-1)|Pylon, група надсилання (0-1)
Pylon, 30k offset|Pylon, зсув 30k
Pylon, invert byteorder|Pylon, інший порядок байтів
Pylon, manufacturer name|Pylon, назва виробника
Stop discharging by voltage|Зупиняти розряд напругою
Radio link of two boards|Радіозв’язок двох плат
The same code on both boards|Однаковий код на обох платах
Battery board over radio|Плата біля батареї (радіо)
Inverter board over radio|Плата біля інвертора (радіо)
Only one of the two can be the other board: the battery on the board at the inverter, the inverter on the board at the battery.|Радіо вибирають лише в одному місці: на платі біля інвертора це батарея, на платі біля батареї це інвертор.
This battery cannot share the CAN bus with an inverter. On this board it works only with the radio link: choose the inverter board over radio as the inverter.|Ця батарея не може ділити шину CAN з інвертором. На цій платі вона працює лише з радіозв’язком: інвертором виберіть «Плата біля інвертора (радіо)».
This battery cannot share a CAN port with the inverter. Choose different ports for them.|Ця батарея не може ділити порт CAN з інвертором. Виберіть для них різні порти.
The radio link needs a code of 8 to 32 letters or digits, the same on both boards.|Для радіозв’язку потрібен код із 8–32 латинських літер або цифр, однаковий на обох платах.
Empty battery and restart|Розряджена батарея й автоповтор
Wait for a charge with 0 A|Чекати зарядки з розрядом 0 А
From this real SOC, %|Від реального SOC, %
Close the contactors again automatically|Автоповтор: замикати контактори знову
Cut the BMS supply while waiting|Вимикати живлення BMS на час очікування
Balance the battery when full|Балансувати повну батарею
Deye avoid over/undercharge fix|Deye: захист від пере- й недозаряду
Reported cell count (0 for default)|Кількість елементів для інвертора (0 = типово)
Reported module count (0 for default)|Кількість модулів для інвертора (0 = типово)
Reported cells per module (0 for default)|Елементів у модулі для інвертора (0 = типово)
Reported voltage level (0 for default)|Рівень напруги для інвертора (0 = типово)
Reported Ah capacity (better fill it in)|Ємність А·год для інвертора (бажано вписати)
Ramp up charge limits gradually|Плавно піднімати ліміт заряду
Charge power tapering based on SOC|Зменшувати потужність заряду за SOC
Start tapering at SOC, percent|Зменшувати від SOC, відсотків
Float charge power, W|Потужність підтримки заряду, Вт
Allow longer CAN timeout|Довше очікування CAN
Inverter run entirely offgrid|Інвертор працює лише автономно

Optional components config|Додаткові компоненти
Measurement|Вимірювання
Charger|Зарядний пристрій
Charger interface|Інтерфейс зарядного
Charger HVDC Enabled|Висока напруга зарядного
Charger Aux12VDC Enabled|Допоміжні 12 В зарядного
Charger Voltage Setpoint|Задана напруга зарядного
Charger Current Setpoint|Заданий струм зарядного
Using inverter values|За даними інвертора
CT Clamp|Струмові кліщі CT
CT Clamp offset (mV)|Зсув кліщів CT (мВ)
CT Clamp nominal voltage (V * 10)|Номінальна напруга кліщів CT (В × 10)
CT Clamp nominal current (A)|Номінальний струм кліщів CT (А)
CT Clamp attenuation|Послаблення кліщів CT
CT Clamp invert current|Змінити знак струму кліщів CT

Hardware settings|Обладнання
Equipment stop button|Кнопка аварійної зупинки
Not connected|Не підключено
Latching|З фіксацією
Momentary|Без фіксації
Contactor control via GPIO|Керування контакторами через GPIO
2ⁿᵈ battery contactor control via GPIO|Контактори 2-ї батареї через GPIO
3ʳᵈ battery contactor control via GPIO|Контактори 3-ї батареї через GPIO
Precharge time ms|Час передзаряду, мс
Use Normally Closed logic|Логіка для нормально замкнених контакторів
PWM contactor control|ШІМ-керування контакторами
PWM Frequency Hz|Частота ШІМ, Гц
PWM Hold 1-1023|Утримання ШІМ 1-1023
Periodic BMS Power reset|Періодичний перезапуск BMS
Every|Кожні
Defer reset if SOC less than 15%|Відкласти, якщо SOC нижчий за 15%
Skip reset for one period if balancing|Пропустити раз під час балансування
External precharge via HIA4V1|Зовнішній передзаряд через HIA4V1
Precharge, maximum ms before fault|Передзаряд, найдовше мс до помилки
Precharge, maximum PWM frequency|Передзаряд, найвища частота ШІМ
Normally Open (NO) inverter disconnect contactor|Нормально розімкнений (NO) контактор інвертора
Measure CPU temperature|Вимірювати температуру процесора
CPU temperature calibration offset (°C)|Поправка температури процесора (°C)
Status LED pattern|Режим світлодіода стану
Classic|Класичний
Energy Flow|Потік енергії
Heartbeat|Пульс
Disabled|Вимкнено
Configurable port|Функція додаткового роз’єму
BMS Power pin|Контакт живлення BMS
SMA enable pin|Контакт дозволу SMA
µSD Slot|Роз’єм µSD
µSD Card|Картка µSD
Pins 32 and 33|Контакти 32 і 33
I2C Display (SSD1306)|Екран I2C (SSD1306)
Off|Вимкнено
No Workaround|Без змін

Integration settings|Інтеграції
Start ESPNow at boot|Запускати ESP-NOW при ввімкненні
ESPNow receiver MACs|MAC-адреси приймачів ESP-NOW
Enable MQTT|Увімкнути MQTT
Server|Сервер
Port|Порт
Timeout (ms)|Очікування (мс)
Publish interval (s)|Надсилати кожні (с)
Publish cellvoltages|Надсилати напругу елементів
Publish heap metric diagnostics|Надсилати стан пам’яті плати
Allow remote BMS Power reset|Дозволити віддалений перезапуск BMS
Home Assistant autodiscovery|Автовиявлення Home Assistant
Autodiscovery topic|Тема автовиявлення
Publish at firmware updates|Надсилати після оновлення прошивки
Publish at next boot|Надіслати після перезавантаження

Debug options|Налагодження
Performance profiling on main page|Швидкодія на головній сторінці
General logging via Webserver|Журнал через веб
General logging via USB serial|Журнал через USB
CAN message logging via USB serial|Запис CAN через USB
CAN message logging via SD card|Запис CAN на SD-карту
General logging via SD card|Журнал на SD-карту
General logging to syslog server|Журнал на сервер syslog
Syslog server|Сервер syslog
Syslog UDP port|UDP-порт syslog
Syslog facility|Категорія syslog

Are you sure you want to reset the device to factory settings? This will erase all settings and data.|Точно повернути заводські налаштування? Усі налаштування й дані буде стерто.
Factory reset successful. The device will now restart.|Заводські налаштування відновлено. Плата перезавантажується.
Factory reset failed. Please try again.|Не вдалося відновити заводські налаштування. Спробуйте ще раз.
An error occurred while trying to reset the device.|Під час скидання сталася помилка.
Invalid input|Неправильне значення
Invalid value|Неправильне значення
Are you sure you want to reboot the emulator? NOTE: If emulator is handling contactors, they will open during reboot!|Точно перезавантажити плату?\nЯкщо плата керує контакторами, під час перезавантаження вони розімкнуться!
Extremely dangerous option. Emergency charge allows recovery for a severely undercharged battery. Limit charge power to avoid cell rupture and possible fire. Start 30min recovery process? (0 = No, 1 = Yes):|ДУЖЕ НЕБЕЗПЕЧНО! Аварійний заряд відновлює глибоко розряджену батарею. Обмежте потужність заряду, щоб елементи не пошкодились і не загорілись. Почати відновлення на 30 хвилин? (0 = ні, 1 = так)
How much energy the battery can store. Enter new Wh value (1-400000):|Скільки енергії вміщує батарея, у Вт·год (1-400000):
Inverter will see fully charged (100pct)SOC when this value is reached. Enter new maximum SOC value that battery will charge to (50.0-100.0):|На цьому SOC інвертор побачить повну батарею (100%). Введіть верхню межу SOC (50.0-100.0):
Inverter will see completely discharged (0pct)SOC when this value is reached. Advanced users can set to negative values. Enter new minimum SOC value that battery will discharge to (-10.0to50.0):|На цьому SOC інвертор побачить порожню батарею (0%). Введіть нижню межу SOC (від -10.0 до 50.0):
Some inverters needs to be artificially limited. Enter new maximum charge current in A (0-1000.0):|Найбільший струм заряду, в амперах (0-1000.0):
Some inverters needs to be artificially limited. Enter new maximum discharge current in A (0-1000.0):|Найбільший струм розряду, в амперах (0-1000.0):
Some inverters needs to be artificially limited. Enter new voltage setpoint batttery should charge to (0-1000.0):|До якої напруги заряджати батарею, у вольтах (0-1000.0):
Some inverters needs to be artificially limited. Enter new voltage setpoint batttery should discharge to (0-1000.0):|До якої напруги розряджати батарею, у вольтах (0-1000.0):
Amount of seconds BMS power pin should be low during periodic resets. Requires "Periodic BMS Power reset" to be enabled. Enter value in seconds (1-600):|Скільки секунд BMS лишається без живлення під час перезапуску (1-600). Працює, коли ввімкнено «Періодичний перезапуск BMS».
Cut BMS power now? Charging and discharging are paused until it is back up.|Вимкнути живлення BMS зараз? Заряд і розряд стануть на паузу, доки вона не запуститься знову.
BMS Power reset started.|Перезапуск BMS почався.
Enable or disable forced LFP balancing. Makes the battery charge to 101percent. This should be performed once every month, to keep LFP batteries balanced. Ensure battery is fully charged before enabling, and also that you have enough sun or grid power to feed power into the battery while balancing is active. Enter 1 for enabled, 0 for disabled|Примусове балансування LFP: батарея заряджається до 101%. Варто робити раз на місяць. Перед увімкненням повністю зарядіть батарею й переконайтеся, що вистачить сонця або мережі. 1 = увімкнути, 0 = вимкнути
Invalid value. Please enter 1 or 0|Неправильне значення. Введіть 1 або 0
Enter new max balancing time in minutes|Найдовший час балансування, у хвилинах (1-300)
Power level in Watt to float charge during forced balancing|Потужність підтримки під час балансування, у ватах (100-2000)
Battery pack max voltage temporarily raised to this value during forced balancing. Value in V|Найбільша напруга батареї під час балансування, у вольтах (380-410)
Cellvoltage max temporarily raised to this value during forced balancing. Value in mV|Найбільша напруга елемента під час балансування, у мВ (3400-3750)
Cellvoltage max deviation temporarily raised to this value during forced balancing. Value in mV|Найбільша різниця елементів під час балансування, у мВ (300-600)

More Battery Info|Дані батареї
Cellmonitor|Напруга елементів
Battery information could not be loaded. Please reload this page.|Не вдалося завантажити дані батареї. Оновіть сторінку.
Advanced detailed information is currently available only for Battery 1.|Докладні дані є лише для батареї 1.
Calculated values|Розраховані значення
Raw values|Сирі дані
Calculated SOH|Розрахований SOH
Current total capacity|Поточна повна ємність
Total capacity when new|Ємність нової батареї
Temperature min/max|Температура мін/макс
Battery Serial Number|Серійний номер батареї
Battery Part Number|Номер деталі батареї
Battery Manufacture Date|Дата виготовлення
Battery Pack Mass|Маса батареї
Battery Total Charge|Усього заряджено
Battery Total Discharge|Усього віддано
Battery Temp Percent|Температура батареї, відсотків
BMS 0x352 w/o mux|BMS 0x352 без mux
BMS 0x352 w/ mux|BMS 0x352 з mux
Battery SOC UI|SOC на екрані авто
Active Faults|Активні помилки
HVIL Status|Стан HVIL
HVIL Fault|Помилка HVIL
HVP Contactor State|Стан контакторів HVP
BMS Contactor State|Стан контакторів BMS
Negative Contactor|Мінусовий контактор
Positive Contactor|Плюсовий контактор
Closing blocked|Замикання заблоковано
Contactors Open Now Requested|Запит розімкнути негайно
Contactors Open Requested|Запит розімкнути контактори
Contactors Request Status|Стан запиту контакторів
Contactors Reset Request Required|Потрібне скидання контакторів
DC Link Allowed to Energize|Дозвіл подати напругу на DC-шину
Pyrotest in progress|Триває піротест
HV Bus Discharge Status|Розряд високовольтної шини
Nominal Full Pack Energy|Номінальна повна енергія
Ideal Energy Remaining|Ідеальний залишок енергії
Expected Energy Remaining|Очікуваний залишок енергії
Energy to Charge Complete|Енергії до повного заряду
Energy Buffer|Резерв енергії
Full Charge Complete|Повний заряд завершено
Fully Charged|Повністю заряджено
Isolation Resistance|Опір ізоляції
BMS State|Стан BMS
BMS HV State|Стан високої напруги BMS
BMS UI Charge Status|Стан заряду BMS
BMS Max Voltage|Макс. напруга BMS
BMS Min Voltage|Мін. напруга BMS
Max Charge Current|Макс. струм заряду
Max Discharge Current|Макс. струм розряду
Max Discharge Power|Макс. потужність розряду
Max Regen Power|Макс. потужність рекуперації
Max Stationary Heat Power|Макс. потужність нагріву на місці
HVAC Power Budget|Потужність для клімату
Not Enough Power For Heat Pump|Замало потужності для теплового насоса
Power Dissipation|Розсіювана потужність
Power Limit State|Стан обмеження потужності
Flow Request|Запит протоку рідини
Inlet Active Cool Target Temp|Ціль активного охолодження
Inlet Active Heat Target Temp|Ціль активного нагріву
Inlet Passive Target Temp|Ціль пасивної температури
Pack Temp Max|Макс. температура батареї
Pack Temp Min|Мін. температура батареї
Brick Voltage Max|Макс. напруга елемента
Brick Voltage Min|Мін. напруга елемента
Brick Model Temp Max|Макс. розрахункова температура
Brick Model Temp Min|Мін. розрахункова температура
Brick Temp Max Num|Найтепліший елемент №
Brick Temp Min Num|Найхолодніший елемент №
Brick SOC|SOC елементів
Brick SOC Imbalance|Різниця SOC елементів
CAC|Ємність CAC
CAC Imbalance|Різниця CAC
Precharge Status|Стан передзаряду
Precharge Restart Cnt|Перезапусків передзаряду
Precharge Rty Cnt|Спроб передзаряду
Initial Precharge Substate|Етап передзаряду
Discharge Rty Cnt|Спроб розряду шини
12V Support Status|Стан живлення 12 В
12V Support Rty Cnt|Спроб живлення 12 В
Main State|Основний стан
Sub State|Підстан
Platform Max Bus Voltage|Макс. напруга шини
Max Output Current Allowed|Дозволений вихідний струм
PCS Part Number|Номер деталі PCS
PCS Ambient Temp|Температура біля PCS
PCS Hv Bus|Високовольтна шина PCS
PCS Lv Bus|Низьковольтна шина PCS
PCS Lv Output|Низьковольтний вихід PCS
PCS dcdc Temp|Температура DC-DC
PCS Chg PhA Temp|Температура фази A
PCS Chg PhB Temp|Температура фази B
PCS Chg PhC Temp|Температура фази C
Ford Mach-E Extra Information|Додаткові дані Ford
Polled allowed charge power|Дозволений струм заряду
Average temperature|Середня температура
High precision voltage|Точна напруга
State of health|Стан здоров’я (SOH)
State of charge|Рівень заряду (SOC)
Contactor status|Стан контакторів
Interlock Seated OK|Роз’єми на місці
Interlock Not evaluated yet|Роз’єми ще не перевірено
Interlock OPEN!|РОЗ’ЄМ ВІДКРИТО!
Pos contactor leak voltage|Витік на плюсовому контакторі
Neg contactor leak voltage|Витік на мінусовому контакторі
Pos contactor voltage|Напруга плюсового контактора
Neg contactor voltage|Напруга мінусового контактора
Pos contactor bus leak resistance|Опір витоку шини, плюс
Neg contactor bus leak resistance|Опір витоку шини, мінус
Overall contactor leak resistance|Загальний опір витоку
Open contactor leak resistance|Опір витоку, контактори розімкнені
Capacity|Ємність
Maintenance rebalance status|Сервісне балансування
Initializing|Запускається
In progress|Триває
Successfully|Успішно
Aborted pack fault|Перервано: помилка батареї
Calendar age|Вік батареї
Inspection mode: contactors kept open, DTCs not erased|Режим перевірки: контактори розімкнені, DTC не стираються
BECM supply voltage|Живлення BECM
Dynamic max voltage|Динамічна макс. напруга
Dynamic min voltage|Динамічна мін. напруга
Discharge power limit 1|Ліміт потужності розряду 1
Discharge soft power limit|М’який ліміт розряду
Discharge power limit slow aging|Ліміт розряду для меншого зносу
Charge power limit slow aging|Ліміт заряду для меншого зносу
HVIL Circuit A status|Контур HVIL A
HVIL Circuit B status|Контур HVIL B
HVIL Circuit C status|Контур HVIL C
Precharge contactor status|Контактор передзаряду
Positive Contactor status|Плюсовий контактор
Negative Contactor status|Мінусовий контактор
HV system relay status|Стан високовольтних реле
HV system relay status 1|Стан високовольтних реле 1
HV system relay status 2|Стан високовольтних реле 2
HV system isolation resistance monitoring status|Контроль опору ізоляції

Clear isolation fault|Скинути помилку ізоляції
Calibrate SOC|Калібрувати SOC
BMS Reset|Перезапустити BMS
SOC Reset|Скинути SOC
Unlock crashed BMS|Розблокувати BMS після аварії
Perform NVROL reset|Скинути NVROL
Perform contactor reset|Скинути контактори
Erase DTC|Стерти помилки (DTC)
Read DTC|Прочитати помилки (DTC)
Balancing|Балансування
Stop Balancing Mode|Зупинити балансування
Start Balancing|Почати балансування
Stop Balancing|Зупинити балансування
Isolation Test|Перевірка ізоляції
Restart BECM module|Перезапустити модуль BECM
Close Contactors|Замкнути контактори
Open Contactors|Розімкнути контактори
Perform degradation reset|Скинути дані зносу
Set Factory Mode|Заводський режим
Toggle SOC method|Змінити спосіб SOC
Reset Energy Saving Mode|Скинути режим енергозбереження
clear any active isolation fault?|скинути помилку ізоляції?
calibrate SOC? Note this will calibrate BMS according to set targets|калібрувати SOC? BMS буде налаштовано за заданими значеннями
Reset the BMS?|перезапустити BMS?
Reset SOC?|скинути SOC?
reset crash data? Note this will unlock your BMS and enable contactor closing and SOC calculation.|скинути дані аварії? BMS розблокується й дозволить замикати контактори та рахувати SOC.
reset contactors?|скинути контактори?
erase DTCs?|стерти помилки (DTC)?
start an isolation test?|почати перевірку ізоляції?
restart BECM??|перезапустити BECM?
a contactor close request?|замкнути контактори?
a contactor open request?|розімкнути контактори?
request the BMS to start cell balancing?|почати балансування елементів?
request the BMS to stop cell balancing?|зупинити балансування елементів?
end offline balancing?|завершити балансування?
toggle SOC method? This will toggle between ESTIMATED and MEASURED SOC methods.|змінити спосіб визначення SOC: розрахований або виміряний?

Diagnostic Trouble Codes|Коди помилок (DTC)
🔧 Diagnostic Trouble Codes|🔧 Коди помилок (DTC)
Not read yet — use the Read DTC button below to scan.|Ще не прочитано. Натисніть «Прочитати помилки (DTC)» нижче.
⚠ Last DTC read failed or timed out.|⚠ Останнє читання DTC не вдалося.
✓ No DTCs present.|✓ Помилок немає.
Status|Стан
Description|Опис
Stored|Збережена
Confirmed|Підтверджена
Active|Активна
Refresh|Оновити
Loading...|Завантаження...
Load DTC descriptions from a local JSON file|Завантажити описи DTC з файлу JSON
Fetching DTC descriptions from GitHub...|Завантажую описи DTC...

Value: ...|Торкніться елемента
Idle|Спокій
Min/Max|Мін/макс
Pending|Очікує
Balancing is active now!|Іде балансування!
Amount of cells unknown. Cellvoltages not yet read|Кількість елементів невідома. Напругу ще не прочитано

CAN dump|Запис CAN
Start dump|Почати запис
Export SD card CAN log|Зберегти запис CAN з SD-карти
Delete SD card CAN log|Видалити запис CAN з SD-карти
CAN replay|Відтворення CAN
Step 1: Select CAN Interface for Playback|Крок 1: виберіть інтерфейс CAN
CAN Interface|Інтерфейс CAN
Apply|Застосувати
Step 2: Upload CAN Log File|Крок 2: завантажте файл запису CAN
Click Browse to select a .txt CANdump log file to upload|Виберіть файл CANdump .txt
Upload|Завантажити
Step 3: Playback control|Крок 3: керування відтворенням
Loop|Повторювати
Stopped|Зупинено
Running...|Працює...
Completed|Завершено
Uploaded Log Preview|Вміст файлу
Please select a file first!|Спочатку виберіть файл!
File uploaded successfully!|Файл завантажено!
Upload failed! Server error.|Не вдалося завантажити файл.

Refresh data|Оновити дані
Export to .txt|Зберегти в .txt
Delete log file|Видалити журнал
Out of memory.|Замало пам’яті.

Clear all events|Очистити всі події
Are you sure you want to clear all events?|Точно очистити всі події?
INFO|ІНФО
WARNING|УВАГА
ERROR|ПОМИЛКА
DEBUG|НАЛАГОДЖЕННЯ
CAN-FD initialization failed. Check hardware or bitrate settings|CAN-FD не запустився. Перевірте плату або швидкість шини
CAN-MCP addon initialization failed. Check hardware|Додатковий модуль CAN-MCP не запустився. Перевірте плату
CAN failed to send. Buffer full or no one on the bus to ACK the message!|CAN не надсилає дані: на шині ніхто не відповідає!
Task took too long to complete. CPU load might be too high. Info message, no action required.|Завдання тривало задовго, процесор завантажений. Лише для відома, робити нічого не треба.
THERMAL RUNAWAY! POTENTIAL FIRE OR EXPLOSION IMMINENT!|НЕКОНТРОЛЬОВАНИЙ НАГРІВ! ЗАГРОЗА ПОЖЕЖІ АБО ВИБУХУ!
High amount of corrupted CAN messages detected. Check CAN wire shielding!|Багато пошкоджених повідомлень CAN. Перевірте екранування дротів CAN!
Multiple CAN TX/RX errors. Check wiring!|Багато помилок CAN. Перевірте дроти!
Successfully communicating with battery. Battery detected!|Зв’язок з батареєю є. Батарею виявлено!
Battery not sending messages for the last 60 seconds. Check wiring!|Батарея 60 секунд не надсилає даних. Перевірте дроти!
Successfully communicating with charger. Charger detected!|Зв’язок із зарядним є. Зарядний виявлено!
Charger not sending messages via CAN for the last 60 seconds. Check wiring!|Зарядний 60 секунд не надсилає даних по CAN. Перевірте дроти!
Successfully communicating with inverter. Inverter detected!|Зв’язок з інвертором є. Інвертор виявлено!
Inverter kept charging for a minute although 0 A was requested. Contactors opened.|Інвертор понад хвилину заряджав, хоча дозволено 0 А. Контактори розімкнено.
Battery nearly empty, too cold, too hot or with cells far apart, and still being discharged although 0 A was requested. Contactors opened.|Батарея майже порожня, надто холодна, надто гаряча або має великий розбіг комірок, а розряд триває, хоча дозволено 0 А. Контактори розімкнено.
Battery nearly empty: 0 A discharge until it is charged. The inverter may take 1 A for itself.|Батарея майже порожня: розряд 0 А, доки не зарядиться. Інвертор може брати 1 А для себе.
Battery empty. Contactors opened to save it, until it can be charged.|Батарея порожня. Контактори розімкнено, щоб її вберегти, доки не з’явиться зарядка.
No radio link to the other board. The inverter is told 0 A until it is back.|Немає радіозв’язку з іншою платою. Доки він не повернеться, інвертору дозволено 0 А.
The board at the battery reports a fault. The reason is on the Events page of that board.|Плата біля батареї повідомляє про аварію. Причина на сторінці «Події» тієї плати.
Cell voltage difference stayed too high. Contactors opened until restart. Inspect battery!|Завеликий розбаланс комірок. Контактори розімкнено до перезапуску. Перевірте батарею!
LFP battery: less current allowed. Data: 1 = highest cell nearly full, 2 = cells uneven when nearly full, 3 = cells far apart, 4 = temperatures far apart, 5 = nearly empty.|Батарея LFP: дозволено менший струм. Дані: 1 = найвища комірка майже повна, 2 = комірки розходяться під кінець заряду, 3 = великий розбіг комірок, 4 = велика різниця температур, 5 = майже порожня.
Battery too cold or too warm for full current. It is allowed less until that changes.|Батарея надто холодна або надто тепла для повного струму. Поки це так, дозволено менше.
JK balancers: the contactors stay open. The reason is on the Balancers page.|JK балансири: контактори розімкнені. Причина на сторінці «Балансири».
A JK balancer is silent or sees another number of cells than set. Its number is in the data column.|Балансир JK мовчить або бачить не стільки комірок, скільки задано. Його номер у стовпці даних.
The groups of cells are not equally full. The Balancers page tells what to do.|Групи комірок заряджені неоднаково. Що зробити, написано на сторінці «Балансири».
Switch off the discharger on a group of cells. Its number is in the data column.|Вимкніть розрядник на групі комірок. Її номер у стовпці даних.
Bad contact of a balancing wire. The number of the JK balancer is in the data column.|Поганий контакт балансувального дроту. Номер балансира JK у стовпці даних.
Discharging is not allowed. The pack voltage in the data column went to the inverter as the cut-off voltage.|Розряд зараз заборонено. Напругу зі стовпця даних передано інвертору як напругу зупинки розряду.
The battery is being worked on. The contactors stay open until that is ended on the Balancers page.|Триває обслуговування батареї. Контактори будуть розімкнені, доки його не завершать на сторінці «Балансири».
A JK balancer has no temperature sensor.|Балансир JK не має датчика температури.
The current sensor is silent or reports a fault. Check its power and CAN wiring!|Датчик струму мовчить або повідомляє про несправність. Перевірте його живлення й CAN!
Inverter not sending messages via CAN. Check wiring!|Інвертор не надсилає даних по CAN. Перевірте дроти!
Contactors sticking/welded. Inspect battery with caution!|Контактори залипли або приварилися. Обережно перевірте батарею!
Battery decided to open contactors. Inspect battery!|Батарея сама розімкнула контактори. Перевірте батарею!
Inverter is charging faster than battery is allowing.|Інвертор заряджає швидше, ніж дозволяє батарея.
Inverter is discharging faster than battery is allowing.|Інвертор розряджає швидше, ніж дозволяє батарея.
Water leakage inside battery detected. Operation halted. Inspect battery!|У батареї виявлено воду. Роботу зупинено. Перевірте батарею!
12V battery source below required voltage to safely close contactors. Inspect the supply/battery!|Живлення 12 В замале, щоб безпечно замкнути контактори. Перевірте живлення!
SOC reported by battery not plausible. Reset BMS!|Батарея показує неправдоподібний SOC. Перезапустіть BMS!
SOC not sent by BMS. Check the BMS, some like RJXZS need the SOC calibrated via their app.|BMS не надсилає SOC. Перевірте BMS: деякі, як-от RJXZS, треба калібрувати в їхньому застосунку.
Important values detected as stale. System might have locked up!|Важливі дані не оновлюються. Можливо, система зависла!
kWh remaining reported by battery not plausible. Battery needs cycling.|Неправдоподібний залишок кВт·год. Батареї потрібен повний цикл заряду й розряду.
Balancing has started|Балансування почалося
Balancing has ended|Балансування завершилося
Battery is completely discharged|Батарея повністю розряджена
Battery is fully charged|Батарея повністю заряджена
Battery internal fuse blown. Inspect battery|Згорів внутрішній запобіжник батареї. Перевірте батарею
Battery is too cold to operate optimally. Consider warming it up!|Батарея надто холодна. Варто її підігріти!
Battery has raised a general caution flag. Might want to inspect it closely.|Батарея подала загальне попередження. Варто її перевірити.
Battery raised caution indicator AND requested charge stop. Inspect battery status!|Батарея подала попередження й просить зупинити заряд. Перевірте її стан!
Battery raised caution indicator AND requested discharge stop. Inspect battery status!|Батарея подала попередження й просить зупинити розряд. Перевірте її стан!
Battery raised caution indicator AND requested charge/discharge stop. Inspect battery status!|Батарея подала попередження й просить зупинити заряд і розряд. Перевірте її стан!
COLD BATTERY! Battery requesting heating pads to activate!|ХОЛОДНА БАТАРЕЯ! Батарея просить увімкнути підігрів!
Battery is cold, but its charge is too low to power the heating pads. Charge the battery to allow heating!|Батарея холодна, але заряду замало для підігріву. Зарядіть батарею!
Battery is cold. Power limits may be reduced until it warms up.|Батарея холодна. Доки не нагріється, потужність може бути меншою.
Battery overheated. Shutting down to prevent thermal runaway!|Батарея перегрілася. Вимкнення, щоб не допустити займання!
Battery exceeding maximum design voltage. Discharge battery to prevent damage!|Напруга батареї вища за допустиму. Розрядіть батарею, щоб її не пошкодити!
Battery under minimum design voltage. Charge battery to prevent damage!|Напруга батареї нижча за допустиму. Зарядіть батарею, щоб її не пошкодити!
Battery measurement unavailable. Check 12V power supply and battery wiring!|Немає вимірювань від батареї. Перевірте живлення 12 В і дроти батареї!
Battery temperature sensors reporting large difference between hottest and coldest cell!|Велика різниця температур між найтеплішим і найхолоднішим елементом!
Battery reports isolation error. High voltage might be leaking to ground. Check battery!|Помилка ізоляції. Висока напруга може витікати на землю. Перевірте батарею!
The BMS updated the HV battery State of Charge (SOC) by more than 3% based on SocByOcv.|BMS уточнила SOC батареї більш ніж на 3%.
SOC reset routine was successful.|SOC скинуто успішно.
SOC reset routine failed - check SOC is < 15 or > 90, and contactors are open.|Не вдалося скинути SOC: він має бути нижче 15 або вище 90, а контактори розімкнені.
Too large voltage diff between battery packs. Battery 2 join to DC bus deferred.|Завелика різниця напруг між батареями. Батарея 2 поки не приєднується.
Too large voltage diff between battery packs. Battery 3 join to DC bus deferred.|Завелика різниця напруг між батареями. Батарея 3 поки не приєднується.
Large deviation in State of health between packs. Inspect battery.|Велика різниця SOH між батареями. Перевірте батарею.
State of health critically low. Battery internal resistance too high to continue. Recycle battery.|SOH критично низький, внутрішній опір завеликий. Батарею треба утилізувати.
Battery interlock loop broken. Check that high voltage / low voltage connectors are seated. Battery will be disabled!|Розірвано коло HVIL. Перевірте, чи щільно сидять роз’єми високої та низької напруги. Батарею буде вимкнено!
Memory almost full. Inform developers.|Пам’ять плати майже заповнена. Повідомте розробника.
Contactor watchdog: battery did not report engaged in time, running a recovery pulse (wakeup low/high) to clear the precharge error latch. Data: recovery attempt number.|Батарея вчасно не підтвердила замикання контакторів, плата пробує ще раз. Дані: номер спроби.
Contactor watchdog gave up: battery still failed to engage after all recovery attempts. Inspect battery/contactors!|Контактори не замкнулися після всіх спроб. Перевірте батарею й контактори!
Automatic precharge FAILURE. Data: 0 = not completed in time, 1 = BMS reported a fault. Reboot emulator to retry!|ПОМИЛКА автоматичного передзаряду. Дані: 0 = не завершився вчасно, 1 = BMS повідомила про помилку. Перезавантажте плату, щоб спробувати ще раз!
High voltage cable removed while battery running. Opening contactors!|Під час роботи від’єднано високовольтний кабель. Контактори розмикаються!
Inverter side opened contactors. Normal operation.|Інвертор розімкнув контактори. Це нормально.
Equipment stop: current did not stop within 7 seconds, contactors opened under load. Check that the inverter follows a pause!|Аварійна зупинка: струм не зник за 7 секунд, контактори розімкнулися під навантаженням. Перевірте, чи інвертор виконує паузу!
Too much time spent in error state. Opening contactors, not safe to continue. Check other active ERROR code for reason. Reboot emulator after problem is solved!|Помилка тривала задовго, контактори розмикаються. Причина в іншій події з позначкою ПОМИЛКА. Усуньте її й перезавантажте плату!
Inverter not communicating over Modbus/RS485. Inspect communication wiring!|Немає зв’язку з інвертором по Modbus/RS485. Перевірте дроти зв’язку!
Successfully communicating with inverter over Modbus/RS485. Inverter detected!|Зв’язок з інвертором по Modbus/RS485 є. Інвертор виявлено!
Inverter Enable line has not been active for a long time. Check Wiring!|Лінія дозволу від інвертора довго не активна. Перевірте дроти!
CELL VOLTAGE CRITICALLY LOW! Not possible to continue. Inspect battery!|КРИТИЧНО НИЗЬКА НАПРУГА ЕЛЕМЕНТА! Продовжувати не можна. Перевірте батарею!
Cell undervoltage. Further discharge not possible. Check balancing of cells|Низька напруга елемента. Далі розряджати не можна. Перевірте баланс елементів
Cell overvoltage. Further charging not possible. Check balancing of cells|Висока напруга елемента. Далі заряджати не можна. Перевірте баланс елементів
CELL VOLTAGE CRITICALLY HIGH! Not possible to continue. Inspect battery!|КРИТИЧНО ВИСОКА НАПРУГА ЕЛЕМЕНТА! Продовжувати не можна. Перевірте батарею!
Large cell voltage deviation! Check balancing of cells|Велика різниця напруг елементів! Перевірте баланс
Failed to open the stored user settings. Settings may not be read or saved!|Не вдалося відкрити збережені налаштування. Вони можуть не читатися або не зберігатися!
OTA update started!|Почалося оновлення прошивки!
OTA update timed out!|Оновлення прошивки не завершилося вчасно!
A firmware update did not start up and was rolled back. This board is running the previous firmware; the log line names which version failed.|Нова прошивка не запустилася, плата повернулася до попередньої.
CAUTION! Emergency low charge recovery started! Make sure battery cells do not overheat!|УВАГА! Почалося аварійне відновлення батареї! Стежте, щоб елементи не перегрівалися!
Emergency charge recovery aborted, a cell is too low to charge safely. Inspect battery!|Аварійне відновлення перервано: напруга елемента занизька, щоб безпечно заряджати. Перевірте батарею!
Emergency charge recovery max time reached. Reboot and inspect if battery is able to continue normally|Час аварійного відновлення вийшов. Перезавантажте плату й перевірте, чи батарея працює нормально
The board was reset unexpectedly, and reason can't be determined|Плата несподівано перезавантажилася, причина невідома
The board was reset from a power-on event. Normal operation|Плату ввімкнено. Це нормально
The board was reset from an external pin|Плату перезавантажено зовнішнім сигналом
The board was reset via software, webserver or OTA. Normal operation|Плату перезавантажено програмно. Це нормально
The board was reset due to an exception or panic. Inform developers!|Плата перезавантажилася через збій програми. Повідомте розробника!
The board was reset due to an interrupt watchdog timeout. Inform developers!|Плата перезавантажилася: програма зависла (переривання). Повідомте розробника!
The board was reset due to a task watchdog timeout. Inform developers!|Плата перезавантажилася: програма зависла (завдання). Повідомте розробника!
The board was reset due to other watchdog timeout. Inform developers!|Плата перезавантажилася: програма зависла. Повідомте розробника!
The board was reset due to a momentary low voltage condition. This is expected during certain operations like flashing via USB|Плата перезавантажилася через короткий провал живлення. Під час прошивання через USB це нормально
The board was reset by the USB peripheral|Плату перезавантажено через USB
The board was reset due to a detected power glitch|Плата перезавантажилася через стрибок живлення
The board was reset due to CPU lockup. Inform developers!|Плата перезавантажилася: завис процесор. Повідомте розробника!
The emulator is restarting.|Плата перезавантажується.
The emulator is trying to pause the battery.|Плата ставить батарею на паузу.
The emulator is attempting to resume battery operation from pause.|Плата відновлює роботу батареї після паузи.
Wi-Fi connected.|Wi-Fi підключено.
Wi-Fi disconnected.|Wi-Fi від’єднано.
The AP will be disabled 5 minutes after it started, once no device is connected to it. Change default password to keep AP constantly on!|Точка доступу вимкнеться через 5 хвилин після запуску, коли до неї ніхто не підключений. Щоб вона працювала постійно, змініть її пароль!
Wi-Fi AP disabled due to cybersecurity concern. Change default password to keep AP constantly on! Reboot/Hold BOOT button 5-15 seconds to re-enable AP temporarily.|Точку доступу вимкнено для безпеки. Щоб вона працювала постійно, змініть її пароль! Щоб увімкнути тимчасово, перезавантажте плату або тримайте кнопку BOOT 5-15 секунд.
MQTT connected.|MQTT підключено.
MQTT disconnected.|MQTT від’єднано.
User requested stop, via equipment stop circuit, webserver Open Contactor button or MQTT|Зупинку ввімкнено кнопкою аварійної зупинки, кнопкою «Розімкнути контактори» або через MQTT
BMS reset event completed.|BMS перезапущено.
BMS reset aborted - contactors were still under load.|Перезапуск BMS скасовано: контактори були під навантаженням.
BMS reset request completed successfully.|Запит на перезапуск BMS виконано.
BMS reset request failed - check contactors are open.|Перезапуск BMS не вдався. Перевірте, чи контактори розімкнені.

BE contactor state|Стан контакторів (плата)
Closing|Замикаються
Closed (live)|Замкнено, під напругою
Preparing to open|Готуються розімкнутися
Opening|Розмикаються
Standby / idle|Очікування
Open requested|Подано команду розімкнути
Open (settling)|Розімкнено, стабілізація
Held open (fault / e-stop / startup)|Утримуються розімкненими (помилка, аварійна зупинка або запуск)
Main contactors|Головні контактори
Closed — battery connected|Замкнено, батарею підключено
Open — battery disconnected|Розімкнено, батарею від’єднано
BMS pack mode|Режим батареї (BMS)
Disconnected|Від’єднано
Open standby|Розімкнено, очікування
Precharging|Передзаряд
Closed, HV inactive|Замкнено, високої напруги немає
Closed idle, HV active|Замкнено, без навантаження
Closed idle|Замкнено, без навантаження
Charging, car off|Заряджання, авто вимкнено
Charging, HV active|Заряджання
Charging|Заряджання
Drive-ready pending|Готується до руху
Drive ready|Готова до руху
Drive|Рух
BMS charge state|Стан заряджання (BMS)
Ready|Готово
Finished|Завершено
Aborted|Перервано
Paused|Пауза
Charge gun (BMS)|Зарядний пістолет (BMS)
Charge time remaining|Залишилось заряджати
Not available|Немає даних
Not received|Не отримано
Detected cells|Знайдено елементів
Pack voltage|Напруга батареї
HV bus voltage|Напруга на шині
Capacity original|Ємність початкова
Capacity current|Ємність поточна
SOC original|SOC початковий
SOC current|SOC поточний
Max discharge power|Макс. потужність розряду
Max charge (regen) power|Макс. потужність заряду
Min / max temp module number|Номер датчика мін / макс температури
Min / max cell voltage number|Номер елемента з мін / макс напругою
Total charged|Усього заряджено
Total discharged|Усього розряджено
Charge sessions|Заряджань
ServiceMode: APPROVED!|Сервісний режим: дозволено
ServiceMode: REJECTED|Сервісний режим: відмовлено
Native SOC calibration, charge termination & balancing|Калібрування SOC, завершення заряду й балансування самою батареєю
Not available on the second battery.|Для другої батареї недоступно.
Enabled|Увімкнено
Balancing enabled|Балансування
Hold for|Тримати розімкненою
Full charge every|Повний заряд кожні
Full charge|Повний заряд
min|хв
days|днів
Needs SOC scaling and native termination|Потрібні обмеження SOC і завершення заряду батареєю
Window lifted to 100%, waiting for termination|Ліміт піднято до 100%, чекаємо завершення заряду
Hold state|Стан утримання
Armed|Готове
Holding open|Утримується розімкненою
Close failed - pack left open|Не замкнулося, батарея лишилась розімкненою
Charge session|Сеанс заряду
Requesting charge|Запит на заряд
Ready, waiting for battery|Готово, чекаємо батарею
Finishing|Завершується
Resting|Відпочинок
Grant from battery|Дозвіл батареї
Granted|Є
Not granted|Немає
Last termination|Останнє завершення
None yet|Ще не було
Artificial SOC auto-calibration|Автокалібрування SOC платою
Trigger drift|Спрацьовує при розбіжності
Contactors|Контактори
Full / In taper?|Повна / спад струму?
Battery current|Струм батареї
Current in range|Струм у межах
Waiting for taper|Чекаємо спаду струму
(chg ≤3A, disch ≤0.5A)|(заряд ≤3 А, розряд ≤0,5 А)
Dwell time|Час витримки
SOC drift|Розбіжність SOC
Cooldown|Пауза між калібруваннями
Waiting|Очікування
Overridden while native SOC calibration is enabled — the battery does it itself.|Не працює, поки SOC калібрує сама батарея.
Manual SOC & capacity calibration|Ручне калібрування SOC і ємності
Target SOC|Потрібний SOC
Target capacity|Потрібна ємність
Isolation resistance monitor|Контроль опору ізоляції
Monitoring|Контроль
Inactive (pack open)|Не працює (батарея розімкнена)
On|Увімкнено
Insulation resistance|Опір ізоляції
Last command|Остання команда
Sending…|Надсилається…
Rejected|Відхилено
No response|Немає відповіді
Keep disabled at boot|Вимикати під час запуску
Enable monitoring|Увімкнути контроль
Disable monitoring|Вимкнути контроль
⚡ Cell Balance Timers|⚡ Таймери балансування
Update successful!|Збережено!
Update failed. Please try again.|Не вдалося зберегти. Спробуйте ще раз.
Enter calibration target SOC (0 to 100):|Введіть потрібний SOC (0-100):
Enter calibration target AH:|Введіть потрібну ємність, А·год:
Invalid value. Please enter a positive number.|Неправильне значення. Введіть число більше 0.
Auto SOC recalibration to 100% triggered. Data column shows drift% below 100%.|SOC автоматично відкалібровано до 100%. Дані: на скільки % SOC був нижчим за 100%.
Battery ended the charge itself and recalibrated SOC. Data column shows cell spread in tens of mV.|Батарея сама завершила заряд і відкалібрувала SOC. Дані: різниця елементів у десятках мВ.
Battery did not confirm the contactor command in time. Data: 2 = open not confirmed, 3 = close not confirmed, 4 = close retries exhausted, pack left open.|Батарея вчасно не підтвердила команду контакторам. Дані: 2 = не підтвердила розмикання, 3 = не підтвердила замикання, 4 = спроби замкнути вичерпано, батарея лишилась розімкненою.
Contactors force-opened: pack current was not confirmed safe before the timeout. Data: 0 = current stayed high, 1 = no fresh current reading. Check the inverter ramped down.|Контактори розімкнено примусово: струм вчасно не впав до безпечного. Дані: 0 = струм лишався великим, 1 = немає свіжих даних про струм. Перевірте, чи інвертор зменшив потужність.
Contactor open commanded. Power is set to zero and the contactors open once current stops. Data: 1 = from an emergency stop saved across reboot.|Подано команду розімкнути контактори. Потужність знижено до нуля, контактори розімкнуться, коли зникне струм. Дані: 1 = аварійна зупинка, збережена після перезавантаження.
Contactor close commanded. The battery precharges and closes its contactors. Data: 1 = cancelled a pending open.|Подано команду замкнути контактори. Батарея робить передзаряд і замикає їх. Дані: 1 = скасовано попереднє розмикання.
Contactor close blocked. Data bits: 1 = equipment stop, 2 = inverter denied, 4 = system fault.|Замикання контакторів заблоковано. Дані: 1 = аварійна зупинка, 2 = не дозволив інвертор, 4 = помилка системи.
  `.split('\n').forEach(function (line) {
    var i = line.indexOf('|');
    if (i > 0) D[line.slice(0, i).trim()] = line.slice(i + 1).trim().replace(/\\n/g, '\n');
  });

  var UNIT = { mV: 'мВ', V: 'В', A: 'А', W: 'Вт', kW: 'кВт', Wh: 'Вт·год', kWh: 'кВт·год', Ah: 'А·год', kOhm: 'кОм', kOhms: 'кОм', s: 'с', min: 'хв', h: 'год', kg: 'кг', KG: 'кг', Months: 'міс.', Hours: 'год', hours: 'год' };
  function units(s) {
    return s.replace(/(\d ?)(mV|V|A|kWh|Wh|kW|W|Ah|kOhms?|s|min|h|kg|KG|Months|[Hh]ours)(?![A-Za-z0-9])/g, function (m, n, u) { return n + UNIT[u]; });
  }

  // Wording for a text already trimmed, or undefined when there is none
  function find(s) {
    var m;
    if (Object.prototype.hasOwnProperty.call(D, s)) return D[s];
    if ((m = /^(.+?) ?:$/.exec(s)) && D[m[1]]) return D[m[1]] + ':';
    if ((m = /^([^:]+?): *([^]+)$/.exec(s)) && D[m[1]]) return D[m[1]] + ': ' + (find(m[2]) || units(m[2]));
    if ((m = /^Cell (\d+)(?:: (\d+) mV)?( \(balancing\))?$/.exec(s))) return '№ ' + m[1] + (m[2] ? ': ' + m[2] + ' мВ' : '') + (m[3] ? ' (балансується)' : '');
    if ((m = /^Min\/Max: (.+) mV$/.exec(s))) return 'Мін/макс: ' + m[1] + ' мВ';
    if ((m = /^Delta: (\d+) mV( \(.+)?$/.exec(s))) return 'Різниця: ' + m[1] + ' мВ' + (m[2] ? ' (іде балансування!)' : '');
    if ((m = /^(\d+) cells configured, but/.exec(s))) return 'Елементів: ' + m[1] + '. Напругу ще не прочитано';
    if ((m = /^unknown \((\S+) passed to inverter\)$/.exec(s))) return 'невідомо (інвертору передається ' + m[1] + ')';
    if ((m = /^Battery (\d)$/.exec(s))) return 'Батарея ' + m[1];
    if ((m = /^([^]+) \(Battery (\d)\)$/.exec(s)) && D[m[1]]) return D[m[1]] + ' (батарея ' + m[2] + ')';
    if ((m = /^Are you sure you want to ([^]+)$/.exec(s)) && D[m[1]]) return 'Точно ' + D[m[1]];
    if ((m = /^Invalid value\. Please enter a value between (\S+) and (\S+?)\.?$/.exec(s))) return 'Неправильне значення. Введіть число від ' + m[1] + ' до ' + m[2];
    if ((m = /^(\d+) codes — read (\d+)s ago$/.exec(s))) return 'Кодів: ' + m[1] + ', прочитано ' + m[2] + ' с тому';
    if ((m = /^Loaded (\d+) entries, (\S+) DTCs matched( \(.+\))?\.$/.exec(s))) return 'Описів: ' + m[1] + ', знайдено: ' + m[2] + '.';
    if ((m = /^Multiple batteries are assigned to the same CAN interface(: (.+?)\.)?/.exec(s))) return 'Кілька батарей на одному інтерфейсі CAN' + (m[2] ? ': ' + m[2] : '') + '. Кожній потрібен свій.';
    if ((m = /^Missing GPIO Assignment: The component '(.*?)' requires a GPIO pin/.exec(s))) return 'Немає контакту GPIO: на цій платі його не призначено для «' + m[1] + '». Перевірте контакти плати в налаштуваннях.';
    // BYD, More Battery Info
    if ((m = /^(.+) \((?:(0x\w+)|state (\w+))\)$/.exec(s)) && D[m[1]]) return D[m[1]] + ' (' + (m[2] || 'стан ' + m[3]) + ')';
    if ((m = /^(SOC: \S+%) \(car dashboard (\S+)\)$/.exec(s))) return m[1] + ' (на панелі авто ' + m[2] + ')';
    if ((m = /^Temperatures (\S+): (.+)$/.exec(s))) return 'Температури ' + m[1] + ': ' + m[2];
    if ((m = /^(\d+) started \/ (\d+) to full$/.exec(s))) return m[1] + ', з них повних ' + m[2];
    if ((m = /^(\S+) A \((idle|charge|discharge)\)$/.exec(s))) return m[1] + ' А (' + { idle: 'спокій', charge: 'заряд', discharge: 'розряд' }[m[2]] + ')';
    if ((m = /^(\S+) \/ threshold (\S+)$/.exec(s))) return m[1] + ' / поріг ' + m[2];
    if ((m = /^(\d+) mV top cell, (\d+) mV spread$/.exec(s))) return 'найвищий ' + m[1] + ' мВ, різниця ' + m[2] + ' мВ';
    if ((m = /^Due in (\d+)d (\d+)h$/.exec(s))) return 'Через ' + m[1] + ' д ' + m[2] + ' год';
    if ((m = /^Holding open \((\d+) min left\)$/.exec(s))) return D['Holding open'] + ' (ще ' + m[1] + ' хв)';
    if ((m = /^No — (\d+)s \/ 60s$/.exec(s))) return 'Ні, ' + m[1] + ' с / 60 с';
    if ((m = /^(\d+)m (\d+)s \/ 10m$/.exec(s))) return m[1] + ' хв ' + m[2] + ' с / 10 хв';
    if ((m = /^\((\d+)h (\d+)m\)$/.exec(s))) return '(' + m[1] + ' год ' + m[2] + ' хв)';
    if ((m = /^\((\d+)m\)$/.exec(s))) return '(' + m[1] + ' хв)';
    if ((m = /^(\d+) AH$/.exec(s))) return m[1] + ' А·год';
    if ((m = /^(\S+) kΩ \((\d+) Ω\/V\)$/.exec(s))) return m[1] + ' кОм (' + m[2] + ' Ом/В)';
    if (/^[-\d]/.test(s) && (m = units(s)) != s) return m;
  }
  function say(s) {
    return find(String(s).replace(/\s+/g, ' ').trim()) || s;
  }

  ['alert', 'confirm', 'prompt'].forEach(function (name) {
    var native = window[name];
    window[name] = function (text, value) {
      return native.call(window, say(text), value === undefined ? '' : value);
    };
  });

  var SKIP = /^(SCRIPT|STYLE|PRE|TEXTAREA|CODE)$/, waiting = [];

  // While the page streams in, its very last text may still be growing
  function growing(node) {
    if (document.readyState != 'loading') return false;
    while (node && !node.nextSibling) node = node.parentNode;
    return !node;
  }
  function text(node) {
    var old = node.nodeValue, key, now;
    if (!/[A-Za-z]/.test(old)) return;
    if (!node.parentNode || SKIP.test(node.parentNode.nodeName) || node.parentNode.hasAttribute('data-dtc-code')) return;
    if (growing(node)) return waiting.push(node);
    key = old.replace(/\s+/g, ' ').trim();
    now = find(key);
    if (now) node.nodeValue = /^\s*/.exec(old)[0] + now + /\s*$/.exec(old)[0];
  }
  function walk(node) {
    if (node.nodeType == 3) return text(node);
    if (node.nodeType != 1 || SKIP.test(node.nodeName)) return;
    if (node.placeholder) node.placeholder = say(node.placeholder);
    for (var child = node.firstChild; child; child = child.nextSibling) walk(child);
  }
  function rest() {
    waiting.splice(0).forEach(text);
  }
  new MutationObserver(function (list) {
    rest();
    list.forEach(function (m) {
      if (m.type == 'characterData') text(m.target);
      else m.addedNodes.forEach(walk);
    });
  }).observe(document.documentElement, { childList: true, subtree: true, characterData: true });
  document.addEventListener('DOMContentLoaded', rest);
})();
