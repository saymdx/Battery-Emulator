# Battery Emulator UI Lite mod 🇺🇦

Полегшена версія Battery Emulator з українським інтерфейсом для плат LilyGo T-CAN485 і T-2CAN.

> [!NOTE]
> **Це змінена версія, не офіційна.**
> Основа: [dalathegreat/Battery-Emulator](https://github.com/dalathegreat/Battery-Emulator), випуск [v13.8.0](https://github.com/dalathegreat/Battery-Emulator/releases/tag/v13.8.0) і подальші зміни до 22.12.2026.
> З питаннями про цю версію, будь ласка, не звертайтеся до авторів основного проєкту.

> [!CAUTION]
> **Висока напруга небезпечна для життя.** Монтаж і підключення має виконувати кваліфікований електрик за місцевими правилами.

## Встановлення

### [⚡ Відкрити вебінсталятор](https://saymdx.github.io/Battery-Emulator-UA-UI-lite-mod/)

Відкрийте його на комп'ютері в Chrome або Edge й під'єднайте плату USB-кабелем. Перед цим від'єднайте її від батареї, інвертора та високої напруги. З телефона не працює.

Файли прошивки для встановлення вручну є в [релізах](https://github.com/saymdx/Battery-Emulator-UA-UI-lite-mod/releases).

## Що це таке

Battery Emulator дає змогу використовувати батарею електромобіля для домашнього накопичення енергії. Плата «перекладає» дані між батареєю та інвертором, і інвертор бачить її як звичайну домашню батарею.

## Чим відрізняється від основи

**🖌 Інтерфейс**
- Сторінки українською
- Нова головна сторінка: заряд, потужність, напруга й струм, стан контакторів
- Прогноз, на скільки вистачить батареї, за вашим звичним споживанням
- Три кольорові теми
- Зручний вигляд на телефоні, вертикально й горизонтально

**🪶 Полегшена збірка**
- Лише дві плати й вибрані батареї та інвертори, без зайвого в списках

Потрібна інша батарея, інвертор чи плата? Дивіться [основний проєкт](https://github.com/dalathegreat/Battery-Emulator): там їх значно більше.

## Документація

Підключення батарей та інверторів описано у [вікі основного проєкту](https://dalathegreat.github.io/Battery-Emulator-Wiki/) (англійською).

## Подяки та ліцензія

Дякуємо [dalathegreat](https://github.com/dalathegreat) і всім авторам Battery Emulator. Підтримати основний проєкт можна на [Patreon](https://www.patreon.com/dala).

Ліцензія: [GPL-3.0](LICENSE), як і в основного проєкту. Вихідний код цієї версії є в цьому репозиторії.

<details>
<summary>Бібліотеки та джерела</summary>

Бібліотеки:
- [adafruit/Adafruit_NeoPixel](https://github.com/adafruit/Adafruit_NeoPixel) LGPL-3.0 license
- [ayushsharma82/ElegantOTA](https://github.com/ayushsharma82/ElegantOTA) AGPL-3.0 license 
- [bblanchon/ArduinoJson](https://github.com/bblanchon/ArduinoJson) MIT-License
- [eModbus/eModbus](https://github.com/eModbus/eModbus) MIT-License
- [ESP32Async/AsyncTCP](https://github.com/ESP32Async/AsyncTCP) LGPL-3.0 license
- [ESP32Async/ESPAsyncWebServer](https://github.com/ESP32Async/ESPAsyncWebServer) LGPL-3.0 license
- [pierremolinaro/acan-esp32](https://github.com/pierremolinaro/acan-esp32) MIT-License

Джерела інформації:
- https://gitlab.com/pelle8/inverter_resources //new url
- https://github.com/burra/byd_battery
- https://github.com/flodorn/TeslaBMSV2
- https://github.com/SunshadeCorp/can-service
- https://github.com/openvehicles/Open-Vehicle-Monitoring-System-3
- https://github.com/dalathegreat/leaf_can_bus_messages
- https://github.com/rand12345/solax_can_bus
- https://github.com/Tom-evnut/BMWI3BMS/ SMA-CAN
- https://github.com/FozzieUK/FoxESS-Canbus-Protocol FoxESS-CAN
- https://github.com/maciek16c/hyundai-santa-fe-phev-battery
- https://github.com/ljames28/Renault-Zoe-PH2-ZE50-Canbus-LBC-Information
- Renault Zoe CAN Matrix https://docs.google.com/spreadsheets/u/0/d/1Qnk-yzzcPiMArO-QDzO4a8ptAS2Sa4HhVu441zBzlpM/edit?pli=1#gid=0
- Pylon hacking https://www.eevblog.com/forum/programming/pylontech-sc0500-protocol-hacking/

</details>
