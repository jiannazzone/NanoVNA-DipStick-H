import { DfuSe, DFU_FILTER, flash } from './dfuse.js';

// The NanoVNA-H's STM32F072: 128 KB of flash in 2 KB pages
const H_FLASH = { base: 0x08000000, pageSize: 2048, pages: 64 };

const $ = id => document.getElementById(id);
const ui = {
  fw: $('fw'), file: $('file'), eraseAll: $('erase-all'),
  connect: $('connect'), flashBtn: $('flash'),
  device: $('device'), phase: $('phase'), bar: $('bar'), status: $('status'), log: $('log'),
};

let image = null, imageName = '', dfu = null, busy = false;

function log(msg) { ui.log.textContent += msg + '\n'; ui.log.scrollTop = ui.log.scrollHeight; }
function status(msg, kind = '') { ui.status.textContent = msg; ui.status.className = 'status ' + kind; }
function progress(done, total) { ui.bar.style.width = (total ? 100 * done / total : 0).toFixed(1) + '%'; }
function refresh() {
  ui.connect.disabled = busy;
  ui.flashBtn.disabled = busy || !dfu || !image;
  ui.file.disabled = busy;
}

async function loadRelease() {
  try {
    const m = await (await fetch('firmware/manifest.json', { cache: 'no-cache' })).json();
    const r = await fetch('firmware/' + m.file, { cache: 'no-cache' });
    if (!r.ok) throw new Error(r.status);
    const bin = new Uint8Array(await r.arrayBuffer());
    if (bin.length !== m.size) throw new Error('size mismatch');
    image = bin; imageName = m.file;
    const date = new Date(m.date).toLocaleDateString(undefined, { year: 'numeric', month: 'short', day: 'numeric' });
    ui.fw.replaceChildren(
      Object.assign(document.createElement('strong'), { textContent: m.version }),
      document.createTextNode(` · built ${date} from `),
      Object.assign(document.createElement('a'), { href: m.commit_url, textContent: m.commit.slice(0, 7) }),
      document.createTextNode(` · ${(bin.length / 1024).toFixed(1)} KB`));
  } catch (e) {
    ui.fw.textContent = 'No firmware published here yet: choose a .bin file below.';
  }
  refresh();
}

ui.file.addEventListener('change', async () => {
  const f = ui.file.files[0];
  if (!f) return;
  const bin = new Uint8Array(await f.arrayBuffer());
  if (bin.length > H_FLASH.pages * H_FLASH.pageSize) { status(`${f.name} is too big for the NanoVNA-H (128 KB).`, 'bad'); return; }
  // A firmware image starts with its vector table: stack pointer in RAM, reset vector in flash
  const v = new DataView(bin.buffer);
  if (bin.length < 8 || (v.getUint32(0, true) >>> 24) !== 0x20 || (v.getUint32(4, true) >>> 24) !== 0x08) {
    status(`${f.name} doesn't look like an STM32 firmware .bin.`, 'bad'); return;
  }
  image = bin; imageName = f.name;
  ui.fw.textContent = `${f.name} · ${(bin.length / 1024).toFixed(1)} KB (your file)`;
  status('');
  refresh();
});

ui.connect.addEventListener('click', async () => {
  busy = true; refresh();
  try {
    if (dfu) { await dfu.close(); dfu = null; }
    const device = await navigator.usb.requestDevice({ filters: [DFU_FILTER] });
    const d = new DfuSe(device);
    d.log = log;
    await d.open();
    const L = d.layout;
    if (!L || L.base !== H_FLASH.base || L.pageSize !== H_FLASH.pageSize || L.pages !== H_FLASH.pages) {
      await d.close();
      throw new Error('This is an STM32 in DFU mode, but not a NanoVNA-H: its flash is a different size. ' +
                      'Nothing was written.');
    }
    dfu = d;
    ui.device.textContent = 'NanoVNA-H in DFU mode (STM32F072, 128 KB)';
    ui.device.className = 'device ok';
    status('Connected. Ready to flash.');
  } catch (e) {
    if (e.name === 'NotFoundError') status('No device chosen.');
    else { status(e.message, 'bad'); log('Connect: ' + e.message); }
  }
  busy = false; refresh();
});

ui.flashBtn.addEventListener('click', async () => {
  busy = true; refresh();
  const t0 = performance.now();
  try {
    log(`Flashing ${imageName}, ${image.length} bytes, ${ui.eraseAll.checked ? 'erasing all flash' : 'keeping settings'}`);
    await flash(dfu, image, {
      eraseAll: ui.eraseAll.checked,
      onPhase: p => { ui.phase.textContent = p + '…'; progress(0, 1); log(p); },
      onProgress: progress,
    });
    ui.phase.textContent = 'Done';
    status(`Flashed and verified in ${((performance.now() - t0) / 1000).toFixed(0)} s. ` +
           'Switch the NanoVNA-H off and on to start the new firmware.', 'good');
    log('Done');
  } catch (e) {
    ui.phase.textContent = 'Failed';
    status(e.message + ' Put the H back in DFU mode and try again: it will not start until a flash completes.', 'bad');
    log('Error: ' + e.message);
  }
  await dfu.close(); dfu = null;
  ui.device.textContent = 'Not connected';
  ui.device.className = 'device';
  busy = false; refresh();
});

if (!('usb' in navigator)) {
  $('unsupported').hidden = false;
  ui.connect.disabled = ui.flashBtn.disabled = true;
} else {
  navigator.usb.addEventListener('disconnect', e => {
    if (dfu && e.device === dfu.dev && !busy) {
      dfu = null; ui.device.textContent = 'Not connected'; ui.device.className = 'device'; refresh();
    }
  });
  loadRelease();
}
