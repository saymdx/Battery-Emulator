#ifndef SETTINGS_PAGE_HTML_H
#define SETTINGS_PAGE_HTML_H

/* Markup, styles and scripts of the two settings pages, put together in settings_html.cpp, which
   also fills in the %PLACEHOLDERS%. Included there only, after the parts some builds leave out.
   The first page (/settings) is for everyone: current limits and the home Wi-Fi. All the rest is on
   the service page (/settings?page=general). The English left in here is shown in Ukrainian by
   uk.js. */

#define SETTINGS_HTML_SCRIPTS \
  R"rawliteral(
    <script>

    function askFactoryReset() {
      if (confirm('Are you sure you want to reset the device to factory settings? This will erase all settings and data.')) {
        var xhr = new XMLHttpRequest();
        xhr.onload = function() {
          if (this.status == 200) {
            alert('Factory reset successful. The device will now restart.');
            reboot();
          } else {
            alert('Factory reset failed. Please try again.');
          }
        };
        xhr.onerror = function() {
          alert('An error occurred while trying to reset the device.');
        };
        xhr.open('POST', '/factoryReset', true);
        xhr.send();
      }
    }

    function editComplete(){if(this.status==200){window.location.reload();}else{alert(this.responseText||'Invalid input');}}

    function editError(){alert('Invalid input');}
        function editRecoveryMode(){var value=prompt('Extremely dangerous option. Emergency charge allows recovery for a severely undercharged battery. Limit charge power to avoid cell rupture and possible fire. Start 30min recovery process? (0 = No, 1 = Yes):');
          if(value!==null){if(value==0||value==1){var xhr=new 
        XMLHttpRequest();xhr.onload=editComplete;xhr.onerror=editError;xhr.open('GET','/enableRecoveryMode?value='+value,true);xhr.send();}else{alert('Invalid value. Please enter a value between 0 and 1.');}}}

        function editWh(){var value=prompt('How much energy the battery can store. Enter new Wh value (1-400000):');
          if(value!==null){if(value>=1&&value<=400000){var xhr=new 
        XMLHttpRequest();xhr.onload=editComplete;xhr.onerror=editError;xhr.open('GET','/updateBatterySize?value='+value,true);xhr.send();}else{
          alert('Invalid value. Please enter a value between 1 and 400000.');}}}

        function editToggle(b,r,n){if(confirm((b.dataset.v=='Enable'?'Увімкнути ':'Вимкнути ')+n+'?')){var xhr=new
        XMLHttpRequest();xhr.onload=editComplete;xhr.onerror=editError;xhr.open('GET',r+'?value='+(b.dataset.v=='Enable'?1:0),true);xhr.send();}}
    
        function editSocMax(){var value=prompt('Inverter will see fully charged (100pct)SOC when this value is reached. Enter new maximum SOC value that battery will charge to (50.0-100.0):');if(value!==null){if(value.trim()!==''&&value>=50&&value<=100){var xhr=new
        XMLHttpRequest();xhr.onload=editComplete;xhr.onerror=editError;xhr.open('GET','/updateSocMax?value='+value,true);xhr.send();}else{alert('Invalid value. Please enter a value between 50.0 and 100.0');}}}
    


        function editSocMin(){
          var value=prompt('Inverter will see completely discharged (0pct)SOC when this value is reached. Advanced users can set to negative values. Enter new minimum SOC value that battery will discharge to (-10.0to50.0):');
          if(value!==null){if(value.trim()!==''&&value>=-10&&value<=50){var xhr=new
        XMLHttpRequest();xhr.onload=editComplete;xhr.onerror=editError;xhr.open('GET','/updateSocMin?value='+value,true);xhr.send();}else{alert('Invalid value. Please enter a value between -10 and 50.0');}}}
    
        function editMaxChargeA(){var value=prompt('Some inverters needs to be artificially limited. Enter new maximum charge current in A (0-1000.0):');if(value!==null){if(value>=0&&value<=1000){var xhr=new 
        XMLHttpRequest();xhr.onload=editComplete;xhr.onerror=editError;xhr.open('GET','/updateMaxChargeA?value='+value,true);xhr.send();}else{alert('Invalid value. Please enter a value between 0 and 1000.0');}}}
    
        function editMaxDischargeA(){var value=prompt('Some inverters needs to be artificially limited. Enter new maximum discharge current in A (0-1000.0):');if(value!==null){if(value>=0&&value<=1000){var xhr=new 
        XMLHttpRequest();xhr.onload=editComplete;xhr.onerror=editError;xhr.open('GET','/updateMaxDischargeA?value='+value,true);xhr.send();}else{alert('Invalid value. Please enter a value between 0 and 1000.0');}}}
    
        function editMaxChargeVoltage(){var value=prompt('Some inverters needs to be artificially limited. Enter new voltage setpoint batttery should charge to (0-1000.0):');if(value!==null){if(value>=0&&value<=1000){var 
        xhr=new XMLHttpRequest();xhr.onload=editComplete;xhr.onerror=editError;xhr.open('GET','/updateMaxChargeVoltage?value='+value,true);xhr.send();}else{alert('Invalid value. Please enter a value between 0 and 1000.0');}}}
    
        function editMaxDischargeVoltage(){var value=prompt('Some inverters needs to be artificially limited. Enter new voltage setpoint batttery should discharge to (0-1000.0):');if(value!==null){if(value>=0&&value<=1000){var 
        xhr=new 
        XMLHttpRequest();xhr.onload=editComplete;xhr.onerror=editError;xhr.open('GET','/updateMaxDischargeVoltage?value='+value,true);xhr.send();}else{alert('Invalid value. Please enter a value between 0 and 1000.0');}}}

        function editBMSresetDuration(){var value=prompt('Amount of seconds BMS power pin should be low during periodic resets. Requires "Periodic BMS Power reset" to be enabled. Enter value in seconds (1-600):');if(value!==null){if(value>=1&&value<=600){var 
        xhr=new XMLHttpRequest();xhr.onload=editComplete;xhr.onerror=editError;xhr.open('GET','/updateBMSresetDuration?value='+value,true);xhr.send();}else{alert('Invalid value. Please enter a value between 1 and 600.');}}}

        function startBMSReset(){if(confirm('Cut BMS power now? Charging and discharging are paused until it is back up.')){var xhr=new XMLHttpRequest();
        xhr.onload=function(){alert(this.status==200?'BMS Power reset started.':this.responseText);};xhr.onerror=editError;xhr.open('POST','/startBMSReset',true);xhr.send();}}
)rawliteral" QNHCK_SETTINGS_SCRIPT JK_SETTINGS_SCRIPT R"rawliteral(
        function editTeslaBalAct(){var value=prompt('Enable or disable forced LFP balancing. Makes the battery charge to 101percent. This should be performed once every month, to keep LFP batteries balanced. Ensure battery is fully charged before enabling, and also that you have enough sun or grid power to feed power into the battery while balancing is active. Enter 1 for enabled, 0 for disabled');if(value!==null){if(value==0||value==1){var xhr=new 
        XMLHttpRequest();xhr.onload=editComplete;xhr.onerror=editError;xhr.open('GET','/TeslaBalAct?value='+value,true);xhr.send();}}else{alert('Invalid value. Please enter 1 or 0');}}
    
        function editBalTime(){var value=prompt('Enter new max balancing time in minutes');if(value!==null){if(value>=1&&value<=300){var xhr=new 
        XMLHttpRequest();xhr.onload=editComplete;xhr.onerror=editError;xhr.open('GET','/BalTime?value='+value,true);xhr.send();}else{alert('Invalid value. Please enter a value between 1 and 300');}}}
    
        function editBalFloatPower(){var value=prompt('Power level in Watt to float charge during forced balancing');if(value!==null){if(value>=100&&value<=2000){var xhr=new 
        XMLHttpRequest();xhr.onload=editComplete;xhr.onerror=editError;xhr.open('GET','/BalFloatPower?value='+value,true);xhr.send();}else{alert('Invalid value. Please enter a value between 100 and 2000');}}}
    
        function editBalMaxPackV(){var value=prompt('Battery pack max voltage temporarily raised to this value during forced balancing. Value in V');if(value!==null){if(value>=380&&value<=410){var xhr=new 
        XMLHttpRequest();xhr.onload=editComplete;xhr.onerror=editError;xhr.open('GET','/BalMaxPackV?value='+value,true);xhr.send();}else{alert('Invalid value. Please enter a value between 380 and 410');}}}

        function editBalMaxCellV(){var value=prompt('Cellvoltage max temporarily raised to this value during forced balancing. Value in mV');if(value!==null){if(value>=3400&&value<=3750){var xhr=new 
        XMLHttpRequest();xhr.onload=editComplete;xhr.onerror=editError;xhr.open('GET','/BalMaxCellV?value='+value,true);xhr.send();}else{alert('Invalid value. Please enter a value between 3400 and 3750');}}}
    
        function editBalMaxDevCellV(){var value=prompt('Cellvoltage max deviation temporarily raised to this value during forced balancing. Value in mV');if(value!==null){if(value>=300&&value<=600){var xhr=new 
        XMLHttpRequest();xhr.onload=editComplete;xhr.onerror=editError;xhr.open('GET','/BalMaxDevCellV?value='+value,true);xhr.send();}else{alert('Invalid value. Please enter a value between 300 and 600');}}}
)rawliteral" CHARGER_SETTINGS_SCRIPT R"rawliteral(


          function haDisc(c) {
            var f = document.querySelector("[name=HADISCFWU]"), n = document.querySelector("[name=HADISC]");
            if (!c.checked) { f.checked = n.checked = false; } else if (!f.checked && !n.checked) { f.checked = true; }
          }

          document.querySelectorAll('select,input').forEach(function(sel) {
            function ch() {
              sel.closest('form').setAttribute('data-' + sel.name?.toLowerCase(), sel.type=='checkbox'?sel.checked:sel.value);
            }
            sel.addEventListener('change', ch);
            ch();
          });

          // A shunt type hidden for the selected battery/inverter must not stay selected
          function syncShunt() {
            var s = document.querySelector('select[name=shunttype]'), o = s && s.options[s.selectedIndex];
            if (o && getComputedStyle(o).display == 'none') { s.value = '0'; s.dispatchEvent(new Event('change')); }
          }
          document.querySelectorAll('select[name=battery],select[name=inverter]').forEach(function(sel) {
            sel.addEventListener('change', syncShunt);
          });
          syncShunt();
          %IFACEFILTER%)rawliteral" PORT_NOTE_SCRIPT R"rawliteral(
    </script>
)rawliteral"

#define SETTINGS_STYLE \
  INDEX_HTML_NAV_LINK R"rawliteral(
    <style>
    body { padding: 0 12px 16px; }
    h4 { display: flex; align-items: center; gap: 12px; margin: 10px 0 0; font-size: 15px; font-weight: 400; line-height: 19px; text-align: left; flex-wrap: wrap; }
    h4 > span { flex: 1; }
    h4 b { white-space: nowrap; }
    h4 > button:not(.hi) { min-width: 96px; order: 1; }
    h4 .hi { order: 0; }
    .settings-card p { color: var(--k7); font-size: 14px; line-height: 19px; margin: 12px 0 0; text-align: left; }
    /* One settings row: the label and its control. minmax(0) keeps long lists inside a phone screen */
    .sg { display: grid; grid-template-columns: minmax(0, 1fr) minmax(0, 1.2fr); gap: 10px 12px; align-items: center; text-align: left; font-size: 15px; line-height: 19px; }
    .sg > .hidden { display: none; }
    .sep { margin-top: 14px; padding-top: 14px; border-top: 1px solid var(--k6); }
    .pair { display: grid; grid-template-columns: repeat(2, minmax(0, 1fr)); gap: 8px; margin-top: 10px; }
    .hidden {
      display: none;
    }
    %HWCFGCSS%
    .active {
      color: white;
    }
    .inactive {
      color: var(--k12);
    }

    /* Values shown in the settings grid that are not editable. Boxed like a form control so the
       value column lines up with the dropdowns above and the checkboxes below it. */
    .settings-value { 
      display: flex; 
      align-items: center; 
      min-height: 1.5em; 
      padding-left: 5px; 
    }

    .inactiveSoc {
      color: var(--k19);
    }

    .mqtt-settings, .mqtt-topics {
      display: none;
      grid-column: span 2;
    }

    form .if-battery, form .if-inverter, form .if-shunt, form .no-jk, form .no-jkbt { display: contents; }
    form[data-battery="0"] .if-battery, form[data-battery="65"] .if-battery { display: none; }
    form .if-wired { display: contents; }
    form .if-radio { display: none; }
    form[data-battery="65"] .if-radio, form[data-inverter="29"] .if-radio { display: block; }
    form[data-battery="65"] .no-radio, form[data-inverter="29"] .if-wired { display: none; }
    form[data-inverter="0"] .if-inverter { display: none; }    
    form[data-shunttype="0"] .if-shunt { display: none; }

    /* Shunt types the selected battery/inverter can't use.
       Rules are generated at runtime from the shunt capability predicates. */
    %SHUNTCAPCSS%
    )rawliteral" CHARGER_SETTINGS_STYLE CTCLAMP_SETTINGS_STYLE QNHCK_SETTINGS_STYLE JK_SETTINGS_STYLE R"rawliteral(

    form .if-cbms { display: none; }
    form[data-battery="6"] .if-cbms,
    form[data-battery="11"] .if-cbms,
    form[data-battery="22"] .if-cbms,
    form[data-battery="23"] .if-cbms,
    form[data-battery="24"] .if-cbms,
    form[data-battery="31"] .if-cbms,
    form[data-battery="41"] .if-cbms,
    form[data-battery="48"] .if-cbms,
    form[data-battery="49"] .if-cbms,
    form[data-battery="41"] .if-cbms,
    form[data-battery="52"] .if-cbms {
      display: contents;
    }

    form .if-nissan { display: none; }
    form[data-battery="21"] .if-nissan {
      display: contents;
    }

    form .if-daly { display: none; }
    form[data-battery="23"] .if-daly {
      display: contents;
    }

    form .if-tesla3y { display: none; }
    form[data-battery="32"] .if-tesla3y {
      display: contents;
    }

    form .if-tesla { display: none; }
    form[data-battery="32"] .if-tesla, form[data-battery="33"] .if-tesla {
      display: contents;
    }

    form .if-bmw-i3 { display: none; }
    form[data-battery="2"] .if-bmw-i3 {
      display: contents;
    }

    form .if-volvo-spa { display: none; }
    form[data-battery="35"] .if-volvo-spa, form[data-battery="36"] .if-volvo-spa {
      display: contents;
    }

    form .if-estimated { display: none; } /* Integrations with manually set charge/discharge power */
    form[data-battery="3"] .if-estimated, 
    form[data-battery="4"] .if-estimated, 
    form[data-battery="6"] .if-estimated, 
    form[data-battery="8"] .if-estimated, 
    form[data-battery="14"] .if-estimated, 
    form[data-battery="16"] .if-estimated, 
    form[data-battery="24"] .if-estimated,
    form[data-battery="26"] .if-estimated,
    form[data-battery="32"] .if-estimated, 
    form[data-battery="33"] .if-estimated,
    form[data-battery="40"] .if-estimated,
    form[data-battery="41"] .if-estimated,
    form[data-battery="44"] .if-estimated,
    form[data-battery="50"] .if-estimated,
    form[data-battery="51"] .if-estimated,
    form[data-battery="52"] .if-estimated {
      display: contents;
    }

    form .if-chgestimated { display: none; } /* Integrations where you sometimes want to fallback to user set charge/discharge power options, since they are for unknown reason not available on some packs */
    form[data-battery="8"] .if-chgestimated,
    form[data-battery="26"] .if-chgestimated,
    form[data-battery="44"] .if-chgestimated {
      display: contents;
    }

    form .if-socestimated { display: none; } /* Integrations where you can turn on SOC estimation */
    form[data-battery="16"] .if-socestimated,
    form[data-battery="26"] .if-socestimated,
    form[data-battery="40"] .if-socestimated,
    form[data-battery="41"] .if-socestimated,
    form[data-battery="42"] .if-socestimated {
      display: contents;
    }

    /* Integrations that support double/triple batteries or use the chemistry setting.
       Rules are generated at runtime from the battery capability predicates. */
    %BTRCAPCSS%

    form .if-dblbtr { display: none; }
    form[data-dblbtr="true"] .if-dblbtr {
      display: contents;
    }

    form .if-tribtr { display: none; }
    form[data-tribtr="true"] .if-tribtr {
      display: contents;
    }

    form .if-pwmcntctrl { display: none; }
    form[data-pwmcntctrl="true"] .if-pwmcntctrl {
      display: contents;
    }

    /* Economizing applies to every contactor the emulator drives, not just the main
       pair, so the PWM settings stay available whenever any of the three is enabled. */
    form .if-anycntctrl { display: none; }
    form[data-cntctrl="true"] .if-anycntctrl,
    form[data-cntctrldbl="true"] .if-anycntctrl,
    form[data-cntctrltri="true"] .if-anycntctrl {
      display: contents;
    }

    form .if-cntctrl { display: none; }
    form[data-cntctrl="true"] .if-cntctrl {
      display: contents;
    }

    form .if-waitcharge { display: none; }
    form[data-waitcharge="true"] .if-waitcharge {
      display: contents;
    }

    form .if-autorestart { display: none; }
    form[data-autorestart="true"] .if-autorestart {
      display: contents;
    }

    form .if-perbmsreset { display: none; }
    form[data-perbmsreset="true"] .if-perbmsreset {
      display: contents;
    }

    form .if-measurecputemp { display: none; }
    form[data-measurecputemp="true"] .if-measurecputemp {
      display: contents;
    }

    form .if-extprecharge { display: none; }
    form[data-extprecharge="true"] .if-extprecharge {
      display: contents;
    }

    form .if-sofar { display: none; }
    form[data-inverter="17"] .if-sofar {
      display: contents;
    }

    form .if-byd { display: none; }
    form[data-inverter="2"] .if-byd {
      display: contents;
    }

    form .if-bydmodbus { display: none; }
    form[data-inverter="3"] .if-bydmodbus {
      display: contents;
    }

    form .if-invreboot { display: none; }
    form[data-inverter="3"] .if-invreboot,
    form[data-inverter="27"] .if-invreboot {
      display: contents;
    }

    form .if-givenergy { display: none; }
    form[data-inverter="27"] .if-givenergy {
      display: contents;
    }

    /* The inverter protocols that DISCHARGE-STOP is built into */
    form .if-dischstop { display: none; }
    form[data-inverter="2"] .if-dischstop, form[data-inverter="10"] .if-dischstop,
    form[data-inverter="26"] .if-dischstop, form[data-inverter="28"] .if-dischstop {
      display: contents;
    }

    form .if-pylon { display: none; }
    form[data-battery="22"] .if-pylon,
    form[data-inverter="10"] .if-pylon {
      display: contents;
    }

    form .if-pylon-inverter { display: none; }
    form[data-inverter="10"] .if-pylon-inverter {
      display: contents;
    }

    form .if-pylon-battery { display: none; }
    form[data-battery="22"] .if-pylon-battery {
      display: contents;
    }

    form .if-pylonish { display: none; }
    form[data-inverter="4"] .if-pylonish, 
    form[data-inverter="10"] .if-pylonish, 
    form[data-inverter="19"] .if-pylonish {
      display: contents;
    }

    form .if-invcapacity { display: none; }
    form[data-inverter="4"] .if-invcapacity, form[data-inverter="10"] .if-invcapacity,
    form[data-inverter="19"] .if-invcapacity, form[data-inverter="26"] .if-invcapacity,
    form[data-inverter="28"] .if-invcapacity {
      display: contents;
    }

    form .if-solax { display: none; }
    form[data-inverter="18"] .if-solax {
      display: contents;
    }

    form .if-foxess { display: none; }
    form[data-inverter="5"] .if-foxess {
      display: contents;
    }
      
    form .if-sungrow { display: none; }
    form[data-inverter="21"] .if-sungrow {
      display: contents;
    }
      
    form .if-kostal { display: none; }
    form[data-inverter="9"] .if-kostal {
      display: contents;
    }

    form .if-staticip { display: none; }
    form[data-staticip="true"] .if-staticip {
      display: contents;
    }

    form .if-chgtapersoc { display: none; }
    form[data-chgtapersoc="true"] .if-chgtapersoc {
      display: contents;
    }

    form .if-mqtt { display: none; }
    form[data-mqttenabled="true"] .if-mqtt {
      display: contents;
    }

    form .if-hadiscen { display: none; }
    form[data-hadiscen="true"] .if-hadiscen {
      display: contents;
    }

    form .if-syslogen { display: none; }
    form[data-syslogen="true"] .if-syslogen {
      display: contents;
    }

    form .if-espnowenabled { display: none; }
    form[data-espnowenabled="true"] .if-espnowenabled {
      display: contents;
    }

    </style>
)rawliteral"

#define SETTINGS_HTML_BODY \
  R"rawliteral(
  )rawliteral" INDEX_HTML_NAV_START R"rawliteral(%HWCFGBTN%)rawliteral" INDEX_HTML_NAV_END R"rawliteral(
  %HWCFGNOTICE%

  <div class="settings-card %SAVEDCLASS%">
    <p>Збережено. Щоб нові налаштування запрацювали, перезавантажте плату.</p>
    <button type='button' class='wide' onclick='askReboot()'>Перезавантажити</button>
  </div>

  <script>
  //Each battery needs a CAN interface of its own. Inverters, shunts and chargers may share a
  //bus with a battery, so only the battery interface selects are compared. The fake battery
  //sends nothing on the bus, so it is free to share any interface.
  function validateBatteryInterfaces() {
    const shown = (el, cls) => {
      const wrap = el && el.closest(cls);
      return !!wrap && getComputedStyle(wrap).display !== 'none';
    };
    const isCan = (v) => v >= 3 && v <= 7; //comm_interface::CanNative .. CanFdAddonMcp2518_2
    const batt = document.querySelector('select[name="BATTCOMM"]');
    const dbl = document.querySelector('input[name="DBLBTR"]');
    const tri = document.querySelector('input[name="TRIBTR"]');
    const selects = [];
    const battType = document.querySelector('select[name="battery"]'); //34 = BatteryType::TestFake
    if (!shown(batt, '.if-battery') || (battType && battType.value === '34')) {
      return true;
    }
    selects.push(batt);
    if (dbl && dbl.checked && shown(dbl, '.if-dblcapable')) {
      selects.push(document.querySelector('select[name="BATT2COMM"]'));
    }
    if (tri && tri.checked && shown(tri, '.if-tricapable')) {
      selects.push(document.querySelector('select[name="BATT3COMM"]'));
    }
    for (let a = 0; a < selects.length; a++) {
      for (let b = a + 1; b < selects.length; b++) {
        if (selects[a] && selects[b] && isCan(+selects[a].value) && selects[a].value === selects[b].value) {
          const name = selects[a].options[selects[a].selectedIndex].text;
          alert('Multiple batteries are assigned to the same CAN interface: ' + name + '.\nEach battery needs its own.');
          selects[b].focus();
          return false;
        }
      }
    }
    //BATTERIES.h: battery_fits_inverter(). 5 = BydAtto3, 35 = VolvoSpa, 0 = no inverter, 29 = over radio
    const inv = document.querySelector('select[name="inverter"]');
    const invComm = document.querySelector('select[name="INVCOMM"]');
    if (battType && (battType.value === '5' || battType.value === '35') && inv && inv.value !== '0' &&
        inv.value !== '29' && isCan(+invComm.value) &&
        ()rawliteral" OWN_CAN_ONE_BUS R"rawliteral( || selects.some((sel) => sel.value === invComm.value))) {
      alert(')rawliteral" OWN_CAN_MESSAGE R"rawliteral(');
      inv.focus();
      return false;
    }
    return true;
  }

  //An LBC latches its balancing strategy as it powers up, so a change to one is inert until the
  //BMS is reset. Offer to do that right away rather than leaving the setting saved but not in
  //effect. The reset restarts every pack, so one question covers the strategies of all three.
  //A strategy counts as changed when its shown select no longer holds the option the page was
  //served with, which is the one marked selected.
  function confirmBmsRestart() {
    const flag = document.getElementById('CHGSTARQRESET');
    const changed = [...document.querySelectorAll('select[name^="CHGSTARQ"]')].some(
      (sel) => sel.offsetParent !== null && !sel.options[sel.selectedIndex].defaultSelected);
    if (!flag || !changed) {
      return true;
    }
    if (flag.dataset.canreset !== '1') {
      alert('The BMS only reads the balancing strategy while it powers up, so this setting takes effect at the next BMS power cycle.\n\nTurn on "Periodic BMS Power reset" or "Allow remote BMS Power reset" if you want the emulator to be able to reset the BMS itself.');
      return true;
    }
    flag.value = window.confirm('The BMS only reads the balancing strategy while it powers up, so it has to be reset for this setting to take effect.\n\nYes (OK): save and reset the BMS now.\nNo (Cancel): save now, apply at the next BMS reset.') ? '1' : '0';
    return true;
  }
  </script>

<div id='generalPage' style='display:none'>
  <button type='button' class='wide' onclick="location.href='/settings'">&larr; Струм і Wi-Fi</button>
  <h1>Сервісні налаштування</h1>

  <div class='settings-card needs-hw'>
    <h3 data-h=vlimits>Напруга заряду й розряду</h3>
    <h4><span>Ручні ліміти напруги</span><button data-v='%VOLTAGE_LIMITS%' onclick='editToggle(this,"/updateUseVoltageLimit","ручні ліміти напруги")'>%VOLTAGE_LIMITS%</button></h4>
    <h4 class='%VOLTAGE_LIMITS_ACTIVE_CLASS%'><span>Макс. напруга заряду: <b>%CHARGE_VOLTAGE% В</b></span><button onclick='editMaxChargeVoltage()'>Змінити</button></h4>
    <h4 class='%VOLTAGE_LIMITS_ACTIVE_CLASS%'><span>Мін. напруга розряду: <b>%DISCHARGE_VOLTAGE% В</b></span><button onclick='editMaxDischargeVoltage()'>Змінити</button></h4>
    <p>Ці напруги діють, лише коли ліміти ввімкнено.</p>
  </div>

  <div class='settings-card needs-hw'>
    <h3>Батарея</h3>
    <h4 class='%BATTERY_WH_CLASS%' data-h=battwh><span>Ємність батареї: <b id='BATTERY_WH_MAX'>%BATTERY_WH_MAX% Вт&middot;год</b></span><button onclick='editWh()'>Змінити</button></h4>
    <h4 data-h=socscale><span>Масштабування SOC</span><button data-v='%SOC_SCALING%' onclick='editToggle(this,"/updateUseScaledSOC","масштабування SOC")'>%SOC_SCALING%</button></h4>
    <h4 class='%SOC_SCALING_ACTIVE_CLASS%'><span>Верхня межа SOC: <b>%SOC_MAX_PERCENTAGE% &#37;</b></span><button onclick='editSocMax()'>Змінити</button></h4>
    <h4 class='%SOC_SCALING_ACTIVE_CLASS%'><span>Нижня межа SOC: <b>%SOC_MIN_PERCENTAGE% &#37;</b></span><button onclick='editSocMin()'>Змінити</button></h4>
    <h4 class='%BMS_RESET_CLASS%' data-h=bmsoff><span>Перезапуск BMS, час без живлення: <b>%BMS_RESET_DURATION% с</b></span><button onclick='editBMSresetDuration()'>Змінити</button></h4>
    <h4 class='%BMS_RESET_CLASS%'><span>Перезапустити BMS зараз</span><button onclick='startBMSReset()'>Старт</button></h4>
    <h4 data-h=recovery><span>Аварійне відновлення глибоко розрядженої батареї</span><button class='red' onclick='editRecoveryMode()'>Старт</button></h4>
  </div>

  <div class='settings-card needs-hw %MANUAL_BAL_CLASS%'>
    <h3>Ручне балансування LFP</h3>
    <h4><span>Стан: <b id='TSL_BAL_ACT' class='%MANUAL_BALANCING_CLASS%'>%MANUAL_BALANCING%</b></span><button onclick='editTeslaBalAct()'>Змінити</button></h4>
    <h4 class="%BALANCING_CLASS%"><span>Найдовший час: %BAL_MAX_TIME% хв</span><button onclick='editBalTime()'>Змінити</button></h4>
    <h4 class="%BALANCING_CLASS%"><span>Потужність підтримки: %BAL_POWER% Вт</span><button onclick='editBalFloatPower()'>Змінити</button></h4>
    <h4 class="%BALANCING_CLASS%"><span>Макс. напруга батареї: %BAL_MAX_PACK_VOLTAGE% В</span><button onclick='editBalMaxPackV()'>Змінити</button></h4>
    <h4 class="%BALANCING_CLASS%"><span>Макс. напруга елемента: %BAL_MAX_CELL_VOLTAGE% мВ</span><button onclick='editBalMaxCellV()'>Змінити</button></h4>
    <h4 class="%BALANCING_CLASS%"><span>Макс. різниця елементів: %BAL_MAX_DEV_CELL_VOLTAGE% мВ</span><button onclick='editBalMaxDevCellV()'>Змінити</button></h4>
  </div>
)rawliteral" CHARGER_CARD_HTML R"rawliteral(
  <form class='settings-card' action='saveSupport' method='post'>
    <h3>Техпідтримка</h3>
    <div class='sg'>
      <label>Показувати номер на головній</label>
      <input type='checkbox' name='SUPSHOW' value='on' %SUPSHOW% />
      <label>Номер телефону</label>
      <input type='tel' name='SUPPHONE' value="%SUPPHONE%" maxlength='24' pattern="[+]?[0-9 \(\)\-]*" />
    </div>
    <button type='submit' class='wide'>Зберегти</button>
  </form>

  <form action='saveSettings' method='post' onsubmit='return validateBatteryInterfaces() && confirmBmsRestart()'>
        <div class="settings-card">
        <h3>Додаткові налаштування мережі</h3>
        <div class='sg'>

        <label>Hostname:<br>(also Access Point SSID, MQTT topics)</label>
        <input type='text' name='HOSTNAME' value="%HOSTNAME%" 
        pattern="[A-Za-z0-9_\-]+"
        placeholder="%DEFAULTHOSTNAME%" />

        <label>NTP server: </label>
        <input type='text' name='NTPSERVER' value="%NTPSERVER%" pattern="[A-Za-z0-9.\-]+"
        placeholder="%NTPSERVERPH%" />

        <label>Broadcast Wi-Fi Access Point: </label>
        <input type='checkbox' name='WIFIAPENABLED' value='on' %WIFIAPENABLED% />

        <label>Access Point password: </label>
        <input type='password' name='APPASSWORD' value="%APPASSWORD%" autocomplete="new-password"
        pattern="([ -~]{8,63})?"
        placeholder='Leave blank to keep unchanged' />

        <label>Wifi channel 0-14: </label>
        <input type='number' name='WIFICHANNEL' value="%WIFICHANNEL%" 
        min="0" max="14" step="1" required />

        </div>
        </div>

        <div class="settings-card needs-hw">
        <h3>Battery config</h3>
        <div class='sg'>

        <label for='battery'>Battery: </label>
        <select name='battery' id='battery'>
            %BATTTYPE%
        </select>

        <div class="if-nissan">
            <label for='LEAFAUTOOFS'>Automatic current offset correction: </label>
            <input type='checkbox' name='LEAFAUTOOFS' id='LEAFAUTOOFS' value='on' %LEAFAUTOOFS% />

            <label for='interlock'>Interlock required: </label>
            <input type='checkbox' name='INTERLOCKREQ' id='interlock' value='on' %INTERLOCKREQ% />
        </div>

        <div class="if-volvo-spa">
            <label for='VOLVOINSPECT'>Inspection mode (never close contactors, keep DTCs): </label>
            <input type='checkbox' name='VOLVOINSPECT' id='VOLVOINSPECT' value='on' %VOLVOINSPECT% />
        </div>

        <div class="if-daly">
          <label>Power limit per percent SOC above 80 / below 20 (W/pct): </label>
          <input type='number' name='DALYPWRPCT' value="%DALYPWRPCT%"
          min="1" max="10000" step="1" />

          <label>Voltage difference for start of voltage based discharge limit (dV): </label>
          <input type='number' name='DALYDVSTART' value="%DALYDVSTART%"
          min="1" max="200" step="1" />

          <label>Max power per dV distance from minimum voltage (W/dV): </label>
          <input type='number' name='DALYPWRDV' value="%DALYPWRDV%"
          min="1" max="10000" step="1" />

          <label>Power change per °C above/below 0°C (W/°C): </label>
          <input type='number' name='DALYPWRDEG' value="%DALYPWRDEG%"
          min="1" max="10000" step="1" />

          <label>Power at 0°C (W): </label>
          <input type='number' name='DALYPWR0C' value="%DALYPWR0C%"
          min="0" max="100000" step="1" />
        </div>

        <div class="if-tesla">
          <label for='digitalhvil'>Digital HVIL (2024+): </label>
          <input type='checkbox' name='DIGITALHVIL' id='digitalhvil' value='on' %DIGITALHVIL% />
          <label>Right hand drive: </label>
          <input type='checkbox' name='GTWRHD' value='on' %GTWRHD% />
          <label for='GTWCOUNTRY'>Country code: </label><select name='GTWCOUNTRY' id='GTWCOUNTRY'>
          %GTWCOUNTRY%
          </select>
          <label for='GTWMAPREG'>Map region: </label><select name='GTWMAPREG' id='GTWMAPREG'>
          %GTWMAPREG%
          </select>
          <label for='GTWCHASSIS'>Chassis type: </label><select name='GTWCHASSIS' id='GTWCHASSIS'>
          %GTWCHASSIS%
          </select>
          <label for='GTWPACK'>Pack type: </label><select name='GTWPACK' id='GTWPACK'>
          %GTWPACK%
          </select>
        </div>

        <div class="if-tesla3y">
          <label>Balance the battery when full: </label>
          <input type='checkbox' name='TESLABALFULL' value='on' %TESLABALFULL% />
        </div>

)rawliteral" BMWI3_SOCHAVR_SETTING_HTML R"rawliteral(
        <div class="if-estimated">
        <label>Manual charging power, watt: </label>
        <input type='number' name='CHGPOWER' value="%CHGPOWER%" 
        min="0" max="65000" step="1" />

        <label>Manual discharge power, watt: </label>
        <input type='number' name='DCHGPOWER' value="%DCHGPOWER%" 
        min="0" max="65000" step="1" />
        </div>

        <div class="if-socestimated">
        <label>Use estimated SOC: </label>
        <input type='checkbox' name='SOCESTIMATED' value='on' %SOCESTIMATED% />
        </div>

        <div class="if-chgestimated">
        <label>Use estimated charge limits: </label>
        <input type='checkbox' name='CHGESTIMATED' value='on' %CHGESTIMATED% />
        </div>

        <div class="if-battery">
        <div class="no-jkbt">
        <label for='BATTCOMM'>Battery interface: </label><select name='BATTCOMM' id='BATTCOMM'>
        %BATTCOMM%
        </select>
        </div>

        <div class="if-nissan">
            <label for='CHGSTARQ'>Balancing strategy: </label>
            <select name='CHGSTARQ' id='CHGSTARQ'>
            %CHGSTARQ%
            </select>
            <input type='hidden' name='CHGSTARQRESET' id='CHGSTARQRESET' value='0'
            data-canreset='%CHGSTARQCANRESET%' />
        </div>

        <div class="if-chemcapable">
        <label>Battery chemistry: </label><select name='BATTCHEM'>
        %BATTCHEM%
        </select>
        </div>
        </div>)rawliteral" JK_BATTERY_HTML R"rawliteral(

        <div class="if-pylon-battery">
        <label>Pylon CAN baudrate (kbps): </label>
        <input name='PYLONBAUD' type='text' value="%PYLONBAUD%" pattern="[0-9]+"/>
        </div>

        <div class="if-cbms">
        <label>Battery max design voltage (V): </label>
        <input name='BATTPVMAX' pattern="[0-9]+(\.[0-9]+)?" type='text' value='%BATTPVMAX%' />

        <label>Battery min design voltage (V): </label>
        <input name='BATTPVMIN' pattern="[0-9]+(\.[0-9]+)?" type='text' value='%BATTPVMIN%' />

        <label>Cell max design voltage (mV): </label>
        <input name='BATTCVMAX' pattern="[0-9]+" type='text' value='%BATTCVMAX%' />

        <label>Cell min design voltage (mV): </label>
        <input name='BATTCVMIN' pattern="[0-9]+$" type='text' value='%BATTCVMIN%' />
        </div>

        <div class="if-dblcapable">
        <label>Double battery: </label>
        <input type='checkbox' name='DBLBTR' value='on' %DBLBTR% />

        <div class="if-dblbtr">
            <label>2ⁿᵈ interface: </label>
            <select name='BATT2COMM'>
                %BATT2COMM%
            </select>

            <div class="if-nissan">
            <label for='CHGSTARQ2'>Balancing strategy: </label>
            <select name='CHGSTARQ2' id='CHGSTARQ2'>
                %CHGSTARQ2%
            </select>
            </div>

        <div class="if-tricapable">
        <label>Triple battery: </label>
        <input type='checkbox' name='TRIBTR' value='on' %TRIBTR% />

        <div class="if-tribtr">
        <label>3ʳᵈ interface: </label>
        <select name='BATT3COMM'>
            %BATT3COMM%
        </select>

        <div class="if-nissan">
        <label for='CHGSTARQ3'>Balancing strategy: </label>
        <select name='CHGSTARQ3' id='CHGSTARQ3'>
            %CHGSTARQ3%
        </select>
        </div>
        </div>

        </div>

        <label for='PARHEADROOM'>Parallel headroom tracking: </label>
        <input type='checkbox' name='PARHEADROOM' id='PARHEADROOM' value='on' %PARHEADROOM% />

        </div>

        </div>

        </div>
        </div>

)rawliteral" JK_CARDS_HTML TEMPERATURE_CARD_HTML R"rawliteral(
        <div class="settings-card needs-hw if-radio">
        <h3>Radio link of two boards</h3>
        <div class='sg'>
        <label>The same code on both boards: </label>
        <input type='text' name='RADIOCODE' value="%RADIOCODE%" pattern="[A-Za-z0-9]{8,32}" maxlength="32"
        autocomplete="off" />
        </div>
        </div>

        <div class="settings-card needs-hw no-radio">
        <h3>Empty battery and restart</h3>
        <div style='display: grid; grid-template-columns: 1fr 1.5fr; gap: 10px; align-items: center;'>
        <label>Wait for a charge with 0 A: </label>
        <input type='checkbox' name='WAITCHARGE' value='on' %WAITCHARGE% />

        <div class="if-waitcharge">
        <label>From this real SOC, &#37;: </label>
        <input type='number' name='WAITSOC' value="%WAITSOC%" min="2" max="50" step="1" />
        </div>

        <label>Close the contactors again automatically: </label>
        <input type='checkbox' name='AUTORESTART' value='on' %AUTORESTART% />

        <div class="if-autorestart">
        <label>Cut the BMS supply while waiting: </label>
        <input type='checkbox' name='CUTBMS' value='on' %CUTBMS% />
        </div>
        </div>
        </div>

        <div class="settings-card needs-hw">
      <h3>Inverter config</h3>
      <div class='sg'>

        <label>Inverter protocol: </label><select name='inverter'>
        %INVTYPE%
        </select>

        <div class="if-inverter">        
        <div class="if-wired">
        <label>Inverter interface: </label><select name='INVCOMM'>
        %INVCOMM%     
        </select>
        </div>
        </div>

        <div class="if-sofar">
        <label>Sofar Battery ID (0-15): </label>
        <input name='SOFAR_ID' type='text' value="%SOFAR_ID%" pattern="[0-9]{1,2}" />
        </div>

        <div class="if-pylon-inverter">
        <label>Pylon, send group (0-1): </label>
        <input name='PYLONSEND' type='text' value="%PYLONSEND%" pattern="[0-9]+" />

        <label>Pylon, 30k offset: </label>
        <input type='checkbox' name='PYLONOFFSET' value='on' %PYLONOFFSET% />

        <label>Pylon, invert byteorder: </label>
        <input type='checkbox' name='PYLONORDER' value='on' %PYLONORDER% />

        <label>Pylon, manufacturer name: </label>
        <select name='PYLONBRAND'>%PYLON_MODEL%</select>
        </div>

        <div class="if-byd">
        <label>Deye avoid over/undercharge fix: </label>
        <input type='checkbox' name='DEYEBYD' value='on' %DEYEBYD% />
        </div>

        <div class="if-dischstop">
        <label>Stop discharging by voltage: </label>
        <input type='checkbox' name='DISCHVSTOP' value='on' %DISCHVSTOP% />
        </div>

        <div class="if-invreboot">
        <label>Accept reboot command from inverter: </label>
        <input type='checkbox' name='INVACCREB' value='on' %INVACCREB% />
        </div>
)rawliteral" GIVENERGY_LV_SETTING_HTML R"rawliteral(
        <div class="if-bydmodbus">
        <label>Fronius Primo, 450V maxvoltage cap: </label>
        <input type='checkbox' name='PRIMOGEN24' value='on' %PRIMOGEN24% />

        <label>WatchDog Timeout: </label><span class='settings-value'>%INVWDT%</span>
        </div>

        <div class="if-pylonish">
        <label>Reported cell count (0 for default): </label>
        <input name='INVCELLS' type='text' value="%INVCELLS%" pattern="[0-9]+" />
        </div>

        <div class="if-pylonish if-solax">
        <label>Reported module count (0 for default): </label>
        <input name='INVMODULES' type='text' value="%INVMODULES%" pattern="[0-9]+" />
        </div>

        <div class="if-pylonish">
        <label>Reported cells per module (0 for default): </label>
        <input name='INVCELLSPER' type='text' value="%INVCELLSPER%" pattern="[0-9]+" />

        <label>Reported voltage level (0 for default): </label>
        <input name='INVVLEVEL' type='text' value="%INVVLEVEL%" pattern="[0-9]+" />
        </div>

        <div class="if-invcapacity">
        <label>Reported Ah capacity (better fill it in): </label>
        <input name='INVCAPACITY' type='text' value="%INVCAPACITY%" pattern="[0-9]+" />
        </div>

        <div class="if-solax">
        <label>Reported battery type (in decimal): </label>
        <input name='INVBTYPE' type='text' value="%INVBTYPE%" pattern="[0-9]+" />
        </div>

        <div class="if-foxess">
        <label>FoxESS battery type (0 for default): </label>
        <input name='FOXESSTYPE' type='text' value="%FOXESSTYPE%" pattern="[0-9]+" />

        <label>FoxESS battery subtype (0 for default): </label>
        <input name='FOXESSSUBTYPE' type='text' value="%FOXESSSUBTYPE%" pattern="[0-9]+" />

        <label>FoxESS module count (0 for default): </label>
        <input name='FOXESSMODULES' type='text' value="%FOXESSMODULES%" pattern="[0-9]+" />
        </div>

        <div class="if-sungrow">
        <label>Battery model: </label>
        <select name='INVSUNTYPE'>%SUNGROW_MODEL%</select>
        </div>
        
        <div class="if-kostal if-solax">
        <label>Inverter Contactor Workaround: </label>
        <select name='INVICNT'>
          %INVICNT%
        </select>
        </div>

        </div>

        <div class="if-inverter">
        <div class='sg sep'>

        <label>Ramp up charge limits gradually:</label>
        <input type='checkbox' name='LOWPASSFILTER' value='on' %LOWPASSFILTER% />

        <div class='no-jk'>
        <label>Charge power tapering based on SOC:</label>
        <input type='checkbox' name='CHGTAPERSOC' value='on' %CHGTAPERSOC% %CHGTAPERMANDATORY% />

        <div class='if-chgtapersoc'>
        <label>Start tapering at SOC, percent: </label>
        <input type='number' name='CHGTAPERSTART' value="%CHGTAPERSTART%"
        min="50" max="%CHGTAPERMAX%" step="1" />

        <label>Float charge power, W: </label>
        <input type='number' name='CHGTAPERFLOOR' value="%CHGTAPERFLOOR%"
        min="0" max="2000" step="10" />
        </div>

        </div>

        <label>Allow longer CAN timeout: </label>
        <input type='checkbox' name='SLOWCANINV' value='on' %SLOWCANINV% />

        <label>Inverter run entirely offgrid: </label>
        <input type='checkbox' name='INVOFFGRID' value='on' %INVOFFGRID% />

        </div>
        </div>
        </div>

        <div class="settings-card needs-hw">
        <h3>Optional components config</h3>
        <div class='sg'>
)rawliteral" CHARGER_SETTINGS_HTML R"rawliteral(

        <label>Measurement: </label><select name='shunttype'>
        %SHUNTTYPE%
        </select>

        <div class="if-shunt">
        <label>Interface: </label><select name='SHUNTCOMM'>
        %SHUNTCOMM%
        </select>
        </div>)rawliteral" CTCLAMP_SETTINGS_HTML QNHCK_SETTINGS_HTML CAB500_SETTINGS_HTML R"rawliteral(
        </div>

        </div>

        <div class="settings-card needs-hw">
        <h3>Hardware settings</h3>
        <div class='sg'>

        <label>Equipment stop button: </label><select name='EQSTOP'>
        %EQSTOP%  
        </select>

        <label>Contactor control via GPIO: </label>
        <input type='checkbox' name='CNTCTRL' value='on' %CNTCTRL% />

        <div class="if-dblbtr">
            <label>2ⁿᵈ battery contactor control via GPIO: </label>
            <input type='checkbox' name='CNTCTRLDBL' value='on' %CNTCTRLDBL% />
            <div class="if-tribtr">
                <label>3ʳᵈ battery contactor control via GPIO: </label>
                <input type='checkbox' name='CNTCTRLTRI' value='on' %CNTCTRLTRI% />
            </div>
        </div>

        <div class="if-cntctrl">
            <label>Precharge time ms: </label>
            <input type='number' name='PRECHGMS' value="%PRECHGMS%" 
            min="1" max="65000" step="1" />

            <label>Use Normally Closed logic: </label>
            <input type='checkbox' name='NCCONTACTOR' value='on' %NCCONTACTOR% />
        </div>

        <div class="if-anycntctrl">
            <label>PWM contactor control: </label>
            <input type='checkbox' name='PWMCNTCTRL' value='on' %PWMCNTCTRL% />

             <div class="if-pwmcntctrl">
            <label>PWM Frequency Hz: </label>
            <input name='PWMFREQ' type='text' value="%PWMFREQ%"             
            min="1" max="65000" step="1" />

            <label>PWM Hold 1-1023: </label>
            <input type='number' name='PWMHOLD' value="%PWMHOLD%" 
            min="1" max="1023" step="1" />
              </div>
        </div>

        <label>Periodic BMS Power reset: </label>
        <input type='checkbox' name='PERBMSRESET' value='on' %PERBMSRESET% /> 

        <div class="if-perbmsreset">
            <label for='PERBMSRESETH'>Every: </label><select name='PERBMSRESETH' id='PERBMSRESETH'>
            %PERBMSRESETH%
            </select>

            <label>Defer reset if SOC less than 15&#37;: </label>
            <input type='checkbox' name='PERBMSDEFSOC' value='on' %PERBMSDEFSOC% />

            <label>Skip reset for one period if balancing: </label>
            <input type='checkbox' name='PERBMSSKIPBAL' value='on' %PERBMSSKIPBAL% />
        </div>

        <label>External precharge via HIA4V1: </label>
        <input type='checkbox' name='EXTPRECHARGE' value='on' %EXTPRECHARGE% />

        <div class="if-extprecharge">
            <label>Precharge, maximum ms before fault: </label>
            <input name='MAXPRETIME' type='text' value="%MAXPRETIME%" pattern="[0-9]+" />

            <label>Precharge, maximum PWM frequency: </label>
            <input name='MAXPREFREQ' type='text' value="%MAXPREFREQ%" pattern="[0-9]+" />

          <label>Normally Open (NO) inverter disconnect contactor: </label>
          <input type='checkbox' name='NOINVDISC' value='on' %NOINVDISC% />
        </div>

        <label>Measure CPU temperature: </label>
        <input type='checkbox' name='MEASURECPUTEMP' value='on' %MEASURECPUTEMP% />

         <div class="if-measurecputemp">
            <label>CPU temperature calibration offset (°C): </label>
            <input name='CPUTEMPOFFSET' type='number' value="%CPUTEMPOFFSET%" pattern="-?[0-9]+" />
        </div>

        <label for='LEDMODE'>Status LED pattern: </label><select name='LEDMODE' id='LEDMODE'>
        %LEDMODE%
        </select>

        )rawliteral" GPIOOPT1_SETTING R"rawliteral(
        )rawliteral" GPIOOPT2_SETTING R"rawliteral(
        )rawliteral" GPIOOPT3_SETTING R"rawliteral(
        )rawliteral" GPIOOPT4_SETTING R"rawliteral(
        )rawliteral" GPIOOPT7_SETTING R"rawliteral(
        )rawliteral" GPIOOPT5_SETTING R"rawliteral(
        )rawliteral" GPIOOPT6_SETTING R"rawliteral(

        </div>
        </div>

        <div class="settings-card needs-hw">
        <h3>Integration settings</h3>
        <div class='sg'>

        <label>Start ESPNow at boot: </label>
        <input type='checkbox' name='ESPNOWENABLED' value='on' %ESPNOWENABLED% />

        <div class='if-espnowenabled'>
        <label>ESPNow receiver MACs: </label>
        <input type='text' name='ESPNOWMACS' value="%ESPNOWMACS%" maxlength="180"
        pattern="\s*[0-9A-Fa-f]{2}([:\-]?[0-9A-Fa-f]{2}){5}(\s*[,;]\s*[0-9A-Fa-f]{2}([:\-]?[0-9A-Fa-f]{2}){5})*\s*" />
        </div>

        <label>Enable MQTT: </label>
        <input type='checkbox' name='MQTTENABLED' value='on' %MQTTENABLED% />

        <div class='if-mqtt'>
        <label>Server: </label>
        <input type='text' name='MQTTSERVER' value="%MQTTSERVER%" 
        pattern="[A-Za-z0-9.\-]+" />
        <label>Port: </label>
        <input type='number' name='MQTTPORT' value="%MQTTPORT%" 
        min="1" max="65535" step="1" />
        <label>Username: </label><input type='text' name='MQTTUSER' value="%MQTTUSER%"         
        pattern="[ -~]+" />
        <label>Password: </label><input type='password' name='MQTTPASSWORD' value="%MQTTPASSWORD%" autocomplete="new-password"
        pattern="[ -~]+" placeholder='Leave blank to keep unchanged' />
        <label>Timeout (ms): </label>
        <input name='MQTTTIMEOUT' type='number' value="%MQTTTIMEOUT%" 
        min="2000" max="20000" step="1" />
        <label>Publish interval (s): </label>
        <input name='MQTTPUBLISHMS' type='number' value="%MQTTPUBLISHMS%" 
        min="1" max="300" step="1" />
        <label>Publish cellvoltages: </label><input type='checkbox' name='MQTTCELLV' value='on' %MQTTCELLV% />
        <label>Publish heap metric diagnostics: </label>
        <input type='checkbox' name='MQTTHEAP' value='on' %MQTTHEAP% />
        <label>Allow remote BMS Power reset: </label>
        <input type='checkbox' name='REMBMSRESET' value='on' %REMBMSRESET% />
        <label>Home Assistant autodiscovery: </label>
        <input type='checkbox' name='HADISCEN' value='on' %HADISCEN% onchange='haDisc(this)' />

        <div class='if-hadiscen'>
        <label>Autodiscovery topic: </label>
        <input type='text' name='HADISCTOPIC' value="%HADISCTOPIC%"
        pattern="[A-Za-z0-9_\-]+" />
        <label>Publish at firmware updates: </label>
        <input type='checkbox' name='HADISCFWU' value='on' %HADISCFWU% />
        <label>Publish at next boot: </label>
        <input type='checkbox' name='HADISC' value='on' %HADISC% />
        </div>

        </div>

        </div>
        </div>

        <div class="settings-card needs-hw">
        <h3>Debug options</h3>
        <div class='sg'>

        <label>Performance profiling on main page: </label>
        <input type='checkbox' name='PERFPROFILE' value='on' %PERFPROFILE% />

        <label>General logging via Webserver: </label>
        <input type='checkbox' name='WEBENABLED' value='on' %WEBENABLED% 
              onclick="handleCheckboxSelection(this)" />

        <label>General logging via USB serial: </label>
        <input type='checkbox' name='USBENABLED' value='on' %USBENABLED% 
              onclick="handleCheckboxSelection(this)" />

        <script> //Make sure user only uses one general logging method, improves performance
        function handleCheckboxSelection(clickedCheckbox) { 
            const usbCheckbox = document.querySelector('input[name="USBENABLED"]');
            const webCheckbox = document.querySelector('input[name="WEBENABLED"]');
            
            if (clickedCheckbox.checked) {
                // If the clicked checkbox is being checked, uncheck the other one
                if (clickedCheckbox.name === 'USBENABLED') {
                    webCheckbox.checked = false;
                } else {
                    usbCheckbox.checked = false;
                }
            }
            // If unchecking, do nothing (allow both to be unchecked)
        }
        </script>

        <label>CAN message logging via USB serial: </label>
        <input type='checkbox' name='CANLOGUSB' value='on' %CANLOGUSB% />

        )rawliteral" SD_SETTING_HTML SYSLOG_SETTING_HTML R"rawliteral(

        </div>
        </div>

        <button type='submit' class='wide'>Зберегти</button>
  </form>

  <div class='pair'><button class='dk' onclick='askReboot()'>Перезавантажити</button><button class='red' onclick='askFactoryReset()'>Заводські налаштування</button></div>
</div>

<div id='mainPage'>
  <h1>Налаштування</h1>
  <div class='settings-card needs-hw'>
    <h3>Ліміти струму</h3>
    <h4 data-h=maxchga><span>Макс. струм заряду: <b>%MAX_CHARGE_SPEED% А</b></span><button onclick='editMaxChargeA()'>Змінити</button></h4>
    <h4 data-h=maxdchga><span>Макс. струм розряду: <b>%MAX_DISCHARGE_SPEED% А</b></span><button onclick='editMaxDischargeA()'>Змінити</button></h4>
  </div>

  <form class='settings-card' action='saveWifi' method='post'>
    <h3>Домашня мережа Wi-Fi</h3>
    <div class='sg'>
      <label>Назва Wi-Fi (SSID)</label>
      <input type='text' name='SSID' value="%SSID%" pattern="[ -~]{1,32}" />
      <label>Пароль</label>
      <input type='password' name='PASSWORD' value="%PASSWORD%" autocomplete="new-password" pattern="[ -~]{8,63}" placeholder='Порожньо = без змін' />
      <label>Статична IP-адреса</label>
      <input type='checkbox' name='STATICIP' value='on' %STATICIP% />
      <div class='if-staticip'>
        <label>IP-адреса плати</label>
        <input type='text' name='LOCALIP' value="%LOCALIP%" pattern="%IPPATTERN%" inputmode="decimal" placeholder="%LOCALIPPH%" />
        <label>Шлюз (роутер)</label>
        <input type='text' name='GATEWAY' value="%GATEWAY%" pattern="%IPPATTERN%" inputmode="decimal" placeholder="%GATEWAYPH%" />
        <label>Маска підмережі</label>
        <input type='text' name='SUBNET' value="%SUBNET%" pattern="%IPPATTERN%" inputmode="decimal" placeholder="%SUBNETPH%" />
        <label>Сервер DNS</label>
        <input type='text' name='DNS' value="%DNS%" pattern="%IPPATTERN%" inputmode="decimal" placeholder="%DNSPH%" />
      </div>
    </div>
    <button type='submit' class='wide'>Зберегти</button>
  </form>

  <script> //Ticking static IP fills empty fields with the addresses in use now (the DHCP lease)
  (function() {
    const box = document.querySelector('input[name="STATICIP"]');
    function field(name) { return document.querySelector('input[name="' + name + '"]'); }
    //Without all three the board would drop off the network, so they must be filled in while it is on
    function need() { ['LOCALIP', 'GATEWAY', 'SUBNET'].forEach(function(name) { field(name).required = box.checked; }); }
    box.addEventListener('change', function() {
      need();
      if (!box.checked) return;
      ['LOCALIP', 'GATEWAY', 'SUBNET', 'DNS'].forEach(function(name) {
        if (!field(name).value && field(name).placeholder.includes('.')) field(name).value = field(name).placeholder;
      });
    });
    need();
  })();
  </script>

  <button type='button' class='wide dk' onclick="location.href='/settings?page=general'">Сервісні налаштування &rarr;</button>
</div>

  <script>
  (function(){var g=location.search.indexOf('page=general')>=0;
  document.getElementById('generalPage').style.display=g?'block':'none';
  document.getElementById('mainPage').style.display=g?'none':'block';})();
  </script>

)rawliteral"

#endif
