// What gets written where, and the checks before it. No page and no serial port in here, so that
// all of it can be tested without a board.

// The images are laid out by the partition tables min_spiffs.csv and default_16MB.csv, which agree
// on everything up to the first app: the settings (NVS) are at 0x9000-0xDFFF
export const TABLE = 0x8000;
export const TABLE_SIZE = 0xc00;
export const OTADATA = 0xe000;
export const APP = 0x10000;

export const BOARDS = {
  "T-CAN485": {chip: "ESP32", id: 0, flash: 4},
  "T-2CAN": {chip: "ESP32-S3", id: 9, flash: 16},
};

// An error whose text is meant for the person at the page
export class UserError extends Error {}

// The partition entries as text, without the checksum and padding after them. Empty when there is no table
export function partitions(table) {
  const out = [];
  for (let i = 0; i + 32 <= table.length && table[i] === 0xaa && table[i + 1] === 0x50; i += 32) {
    out.push(Array.from(table.subarray(i, i + 32), (b) => b.toString(16).padStart(2, "0")).join(""));
  }
  return out.join("\n");
}

// Throws unless this is a full image for that board
export function checkImage(image, board) {
  const {id} = BOARDS[board];
  const ok = image.length > APP + 0x1000 && partitions(image.subarray(TABLE, TABLE + TABLE_SIZE)) !== "" &&
      image[OTADATA] === 1 && image[APP] === 0xe9 && (image[APP + 12] | (image[APP + 13] << 8)) === id;
  if (!ok) {
    throw new UserError("Файл прошивки пошкоджено або він не для цієї плати. Плату не змінено.");
  }
}

// The pieces to write. An update skips the settings, and switches to the new app only once it is
// written and verified: until then a board that ran the second app slot still starts the old one
export function plan(image, mode) {
  if (mode === "clean") {
    return [{address: 0, data: image}];
  }
  return [
    {address: APP, data: image.subarray(APP)},
    {address: OTADATA, data: image.subarray(OTADATA, APP)},
  ];
}

export function checkChip(chip, flash, board) {
  const want = BOARDS[board];
  if (chip !== want.chip) {
    const other = Object.keys(BOARDS).find((b) => BOARDS[b].chip === chip);
    throw new UserError(`Вибрано ${board}, а під’єднано ${other ? "схожу на " + other : "іншу"} плату (процесор ${
        chip}). Плату не змінено.`);
  }
  const size = /^(\d+)MB$/.exec(flash || "");
  if (!size || Number(size[1]) < want.flash) {
    throw new UserError(`Для ${board} потрібно ${want.flash} МБ пам’яті, а плата повідомляє: ${
        flash || "невідомо"}. Плату не змінено.`);
  }
}

// An update keeps the partition table of the board, so it has to be the one the image was built for
export function checkTable(onBoard, image) {
  const table = partitions(onBoard);
  if (table === "") {
    throw new UserError("На платі не знайдено прошивки. Виберіть «Встановити з нуля». Плату не змінено.");
  }
  if (table !== partitions(image.subarray(TABLE, TABLE + TABLE_SIZE))) {
    throw new UserError("На платі інша розмітка пам’яті, тому оновити зі збереженням налаштувань не можна. " +
                        "Запишіть налаштування й виберіть «Встановити з нуля». Плату не змінено.");
  }
}

export async function flash({loader, image, board, mode, progress}) {
  checkImage(image, board);
  await loader.main();
  if (loader.secureDownloadMode || !loader.IS_STUB) {
    throw new UserError("Плата не дозволяє перевірити й записати прошивку. Плату не змінено.");
  }
  checkChip(loader.chip.CHIP_NAME, await loader.detectFlashSize(), board);
  if (mode !== "clean") {
    checkTable(await loader.readFlash(TABLE, TABLE_SIZE), image);
  }
  const parts = plan(image, mode);
  const total = parts.reduce((n, p) => n + p.data.length, 0);
  let before = 0;
  progress(0);
  // One at a time, so that the order holds. Each is read back as a checksum before the next
  for (const part of parts) {
    await loader.writeFlash({
      fileArray: [part],
      flashSize: "keep",
      flashMode: "keep",
      flashFreq: "keep",
      eraseAll: mode === "clean",
      compress: true,
      calculateMD5Hash: md5,
      reportProgress: (i, sent, size) => progress((before + part.data.length * sent / size) / total),
    });
    before += part.data.length;
  }
}

// The browser has no MD5 of its own, and it is what the chip answers with
export function md5(data) {
  const rot = [7, 12, 17, 22, 5, 9, 14, 20, 4, 11, 16, 23, 6, 10, 15, 21];
  const k = Array.from({length: 64}, (_, i) => Math.floor(Math.abs(Math.sin(i + 1)) * 2 ** 32) | 0);
  const padded = new Uint8Array(((data.length + 8) >> 6) * 64 + 64);
  padded.set(data);
  padded[data.length] = 0x80;
  const view = new DataView(padded.buffer);
  view.setUint32(padded.length - 8, (data.length * 8) >>> 0, true);
  view.setUint32(padded.length - 4, Math.floor(data.length / 2 ** 29), true);
  let a0 = 0x67452301, b0 = 0xefcdab89 | 0, c0 = 0x98badcfe | 0, d0 = 0x10325476;
  for (let off = 0; off < padded.length; off += 64) {
    let a = a0, b = b0, c = c0, d = d0;
    for (let i = 0; i < 64; i++) {
      let f, g;
      if (i < 16) {
        f = (b & c) | (~b & d);
        g = i;
      } else if (i < 32) {
        f = (d & b) | (~d & c);
        g = (5 * i + 1) % 16;
      } else if (i < 48) {
        f = b ^ c ^ d;
        g = (3 * i + 5) % 16;
      } else {
        f = c ^ (b | ~d);
        g = (7 * i) % 16;
      }
      f = (f + a + k[i] + view.getInt32(off + g * 4, true)) | 0;
      a = d;
      d = c;
      c = b;
      const s = rot[(i >> 4) * 4 + i % 4];
      b = (b + ((f << s) | (f >>> (32 - s)))) | 0;
    }
    a0 = (a0 + a) | 0;
    b0 = (b0 + b) | 0;
    c0 = (c0 + c) | 0;
    d0 = (d0 + d) | 0;
  }
  const out = new DataView(new ArrayBuffer(16));
  [a0, b0, c0, d0].forEach((v, i) => out.setInt32(i * 4, v, true));
  return Array.from(new Uint8Array(out.buffer), (b) => b.toString(16).padStart(2, "0")).join("");
}
