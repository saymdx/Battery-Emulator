import {ESPLoader, Transport} from "./esptool.js";
import {flash, UserError} from "./flash.js";

const $ = (id) => document.getElementById(id);
const picked = (name) => document.querySelector(`input[name=${name}]:checked`)?.value;
let firmware = null;  // firmware.json, written by tools/build_installer.py
let release = null;   // the one of firmware.releases that is picked
let busy = false;

function say(text, kind = "") {
  $("msg").hidden = false;
  $("msg").className = kind;
  $("msg").textContent = text;
}

function progress(part) {
  const percent = Math.round(part * 100);
  $("bar").hidden = false;
  $("bar").firstElementChild.style.width = percent + "%";
  $("bar").setAttribute("aria-valuenow", percent);
  say(`Записую прошивку: ${percent}%. Не від’єднуйте кабель.`);
}

const lines = [];
function log(text) {
  lines.push(text);
  $("log").textContent = lines.slice(-300).join("\n");
}
const terminal = {clean() {}, writeLine: log, write: log};

function refresh() {
  let hint = "";
  if (!navigator.serial) {
    hint = "Цей браузер не вміє працювати з платою. Відкрийте сторінку в Chrome або Edge на комп’ютері.";
  } else if (!release) {
    hint = "Готової версії поки немає.";
  } else if (!picked("board")) {
    hint = "Виберіть плату.";
  } else if (!picked("mode")) {
    hint = "Виберіть, що зробити.";
  } else if (!$("safe").checked) {
    hint = "Підтвердьте, що плату від’єднано.";
  }
  $("hint").textContent = hint || "Після натискання виберіть плату у віконці браузера.";
  $("go").disabled = busy || hint !== "";
  document.querySelectorAll("input,select").forEach((i) => i.disabled = busy);
}

async function download({file, sha256}) {
  const answer = await fetch(file);
  if (!answer.ok) {
    throw new UserError("Не вдалося завантажити прошивку. Перевірте інтернет. Плату не змінено.");
  }
  const data = new Uint8Array(await answer.arrayBuffer());
  const hash = new Uint8Array(await crypto.subtle.digest("SHA-256", data));
  if (Array.from(hash, (b) => b.toString(16).padStart(2, "0")).join("") !== sha256) {
    throw new UserError("Прошивка завантажилася з помилкою. Спробуйте ще раз. Плату не змінено.");
  }
  return data;
}

async function install() {
  const board = picked("board");
  const mode = picked("mode");
  const {tag, boards} = release;
  if (mode === "clean" && !confirm(`Стерти все на платі ${board}, разом із налаштуваннями, і встановити ${tag} з нуля?`)) {
    return;
  }
  let port;
  try {
    port = await navigator.serial.requestPort();
  } catch (e) {
    say("Плату не вибрано. Якщо її немає у списку, дивіться «Комп’ютер не бачить плату» нижче.", "bad");
    return;
  }
  busy = true;
  refresh();
  $("bar").hidden = true;
  let transport;
  let writing = false;
  try {
    say("Завантажую прошивку…");
    const image = await download(boards[board].factory);
    say("З’єднуюся з платою…");
    transport = new Transport(port, false);
    const loader = new ESPLoader({transport, baudrate: 460800, terminal});
    await flash({loader, image, board, mode, progress: (p) => {
      writing = true;
      progress(p);
    }});
    try {
      await loader.after();
    } catch (e) {
      log("Reset: " + e);  // the firmware is written and verified by now
    }
    say(`Готово! ${tag} встановлено й перевірено. Якщо плата не запустилася, від’єднайте USB і під’єднайте знову.`,
        "good");
  } catch (e) {
    log(String(e?.stack || e));
    if (e instanceof UserError) {
      say(e.message, "bad");
    } else if (writing) {
      say("Запис перервався, прошивка на платі може бути неповною. Не під’єднуйте плату до батареї. " +
              "Повторіть встановлення.", "bad");
    } else {
      say("Не вдалося з’єднатися з платою, її не змінено. Дивіться «Комп’ютер не бачить плату» нижче.", "bad");
    }
  } finally {
    try {
      await transport?.disconnect();
    } catch (e) {
      log("Disconnect: " + e);
    }
    busy = false;
    refresh();
  }
}

addEventListener("beforeunload", (e) => busy && e.preventDefault());
document.querySelectorAll("input").forEach((i) => i.addEventListener("change", refresh));
$("go").addEventListener("click", install);

try {
  firmware = await (await fetch("firmware.json", {cache: "no-cache"})).json();
} catch (e) {
  log("firmware.json: " + e);
}
const link = (text, href) => Object.assign(document.createElement("a"), {textContent: text, href});
const day = (date) => date.split("-").reverse().join(".");

function pick() {
  release = firmware.releases[$("version").selectedIndex];
  $("notes").href = `${firmware.source}/tag/${encodeURIComponent(release.tag)}`;
  $("old").hidden = $("version").selectedIndex <= newest;
  $("files").replaceChildren(...Object.entries(release.boards).map(([board, {ota}]) => {
    const item = document.createElement("li");
    item.append(link(`${board}, ${release.tag}`, ota.file));
    item.firstChild.download = "";
    return item;
  }));
  refresh();
}

// Newest first. The one offered is the newest that is not a test version, if there is any
const releases = firmware?.releases ?? [];
const newest = Math.max(0, releases.findIndex((r) => !r.test));
if (releases.length) {
  $("ver").textContent = `Найновіша версія: ${releases[newest].tag} · ${day(releases[newest].date)}`;
  $("version").append(...releases.map((r, i) => {
    const mark = r.test ? " · тестова" : i === newest ? " · найновіша" : "";
    return new Option(`${r.tag} · ${day(r.date)}${mark}`, r.tag, i === newest, i === newest);
  }));
  $("version").addEventListener("change", pick);
  $("versions").hidden = false;
  pick();
} else {
  $("ver").textContent = "Перша версія ще готується";
  $("ota").hidden = true;
}
if (firmware?.source) {
  $("src").append(". ", link("Усі версії та вихідний код", firmware.source));
}
refresh();
