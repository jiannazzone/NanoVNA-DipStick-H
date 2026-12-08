// STM32 DfuSe over WebUSB: just what flashing a NanoVNA-H needs.
// The STM32's built-in bootloader speaks USB DFU 1.1 with ST's DfuSe
// extensions (set address, erase page). No DOM here: the page drives it.

const DFU = { DNLOAD: 1, UPLOAD: 2, GETSTATUS: 3, CLRSTATUS: 4, GETSTATE: 5, ABORT: 6 };
const STATE = { IDLE: 2, DNBUSY: 4, DNLOAD_IDLE: 5, MANIFEST: 7, UPLOAD_IDLE: 9, ERROR: 10 };
const CMD = { SET_ADDRESS: 0x21, ERASE: 0x41 };

export const DFU_FILTER = { vendorId: 0x0483, productId: 0xdf11 };

const sleep = ms => new Promise(r => setTimeout(r, ms));

// "@Internal Flash  /0x08000000/064*0002Kg" -> { base, pageSize, pages }
export function parseLayout(name) {
  const m = /\/0x([0-9a-f]+)\/(\d+)\*(\d+)([ KM ])/i.exec(name || '');
  if (!m) return null;
  const unit = { ' ': 1, K: 1024, M: 1024 * 1024 }[m[4].toUpperCase()];
  return { base: parseInt(m[1], 16), pages: parseInt(m[2], 10), pageSize: parseInt(m[3], 10) * unit };
}

export class DfuSe {
  constructor(device) {
    this.dev = device;
    this.intf = 0;
    this.layout = null;
    this.xfer = 2048;          // wTransferSize; read from the descriptor in open()
    this.log = () => {};
  }

  // Open the device and pick the internal flash.
  async open() {
    const d = this.dev;
    await d.open();
    if (!d.configuration) await d.selectConfiguration(1);
    // The alternates' names carry the memory layout. Browsers don't always
    // pass them on (Chrome on macOS doesn't), so read them from the device.
    const desc = await this.readDescriptors();
    const alts = [];
    for (const i of d.configuration.interfaces)
      for (const a of i.alternates)
        if (a.interfaceClass === 0xfe && a.interfaceSubclass === 0x01) {
          const sd = desc.alts.find(x => x.intf === i.interfaceNumber && x.alt === a.alternateSetting);
          const name = a.interfaceName || (sd && sd.iInterface ? await this.readString(sd.iInterface) : '');
          alts.push({ intf: i.interfaceNumber, alt: a.alternateSetting, name });
        }
    const pick = alts.find(x => /internal flash/i.test(x.name)) || alts.find(x => x.alt === 0) || alts[0];
    if (!pick) throw new Error('This USB device is not in DFU mode.');
    this.intf = pick.intf;
    await d.claimInterface(this.intf);
    await d.selectAlternateInterface(this.intf, pick.alt);
    this.layout = parseLayout(pick.name);
    this.xfer = desc.xfer || this.xfer;
    this.log(`DFU interface ${this.intf} alt ${pick.alt}: ${pick.name || '(no name)'}, ${this.xfer}-byte blocks`);
    await this.toIdle();
  }

  async close() {
    try { await this.dev.close(); } catch (e) { /* already gone */ }
  }

  // From the configuration descriptor: each alternate's name string index,
  // and wTransferSize from the DFU functional descriptor (type 0x21).
  async readDescriptors() {
    const out = { alts: [], xfer: 0 };
    try {
      const r = await this.dev.controlTransferIn(
        { requestType: 'standard', recipient: 'device', request: 6, value: 0x0200, index: 0 }, 1024);
      const b = new Uint8Array(r.data.buffer, r.data.byteOffset, r.data.byteLength);
      for (let i = 0; i + 1 < b.length && b[i] > 0; i += b[i]) {
        if (b[i + 1] === 0x04 && b[i] >= 9) out.alts.push({ intf: b[i + 2], alt: b[i + 3], iInterface: b[i + 8] });
        if (b[i + 1] === 0x21 && b[i] >= 7) out.xfer = b[i + 5] | (b[i + 6] << 8);
      }
    } catch (e) { this.log('Could not read the configuration descriptor: ' + e.message); }
    return out;
  }

  // A string descriptor (UTF-16LE), US English
  async readString(index) {
    try {
      const r = await this.dev.controlTransferIn(
        { requestType: 'standard', recipient: 'device', request: 6, value: 0x0300 | index, index: 0x0409 }, 255);
      const b = new Uint8Array(r.data.buffer, r.data.byteOffset, r.data.byteLength);
      let s = '';
      for (let i = 2; i + 1 < Math.min(b[0], b.length); i += 2) s += String.fromCharCode(b[i] | (b[i + 1] << 8));
      return s;
    } catch (e) { this.log(`Could not read string ${index}: ${e.message}`); return ''; }
  }

  async out(request, value, data) {
    const r = await this.dev.controlTransferOut(
      { requestType: 'class', recipient: 'interface', request, value, index: this.intf }, data);
    if (r.status !== 'ok') throw new Error(`DFU request ${request} failed: ${r.status}`);
  }

  async in(request, value, length) {
    const r = await this.dev.controlTransferIn(
      { requestType: 'class', recipient: 'interface', request, value, index: this.intf }, length);
    if (r.status !== 'ok') throw new Error(`DFU request ${request} failed: ${r.status}`);
    return r.data;
  }

  async getStatus() {
    const d = await this.in(DFU.GETSTATUS, 0, 6);
    return { status: d.getUint8(0), poll: d.getUint8(1) | (d.getUint8(2) << 8) | (d.getUint8(3) << 16), state: d.getUint8(4) };
  }

  // Back to dfuIDLE from wherever the bootloader is.
  async toIdle() {
    let s = await this.getStatus();
    if (s.state === STATE.ERROR) { await this.out(DFU.CLRSTATUS, 0); s = await this.getStatus(); }
    if (s.state !== STATE.IDLE) { await this.out(DFU.ABORT, 0); s = await this.getStatus(); }
    if (s.state !== STATE.IDLE) throw new Error(`Bootloader stuck in state ${s.state}`);
  }

  // After a download: poll until the bootloader has done it.
  async waitDone(what) {
    for (;;) {
      const s = await this.getStatus();
      if (s.state === STATE.ERROR || s.status !== 0) throw new Error(`${what} failed (status ${s.status}, state ${s.state})`);
      if (s.state !== STATE.DNBUSY) return s;
      await sleep(s.poll);
    }
  }

  async command(cmd, addr, what) {
    const b = new Uint8Array([cmd, addr & 0xff, (addr >>> 8) & 0xff, (addr >>> 16) & 0xff, (addr >>> 24) & 0xff]);
    await this.out(DFU.DNLOAD, 0, b);
    await this.waitDone(what);
  }

  async erasePage(addr) { await this.command(CMD.ERASE, addr, `Erasing 0x${addr.toString(16)}`); }

  async write(addr, data, progress) {
    for (let off = 0; off < data.length; off += this.xfer) {
      const chunk = data.subarray(off, Math.min(off + this.xfer, data.length));
      await this.command(CMD.SET_ADDRESS, addr + off, 'Setting the address');
      await this.out(DFU.DNLOAD, 2, chunk);
      await this.waitDone(`Writing 0x${(addr + off).toString(16)}`);
      progress && progress(off + chunk.length, data.length);
    }
  }

  async read(addr, length, progress) {
    const out = new Uint8Array(length);
    await this.toIdle();
    await this.command(CMD.SET_ADDRESS, addr, 'Setting the address');
    await this.toIdle();                                   // uploads start from dfuIDLE
    for (let off = 0, block = 2; off < length; off += this.xfer, block++) {
      const n = Math.min(this.xfer, length - off);
      const d = await this.in(DFU.UPLOAD, block, n);
      if (d.byteLength !== n) throw new Error(`Short read at 0x${(addr + off).toString(16)}`);
      out.set(new Uint8Array(d.buffer, d.byteOffset, n), off);
      progress && progress(off + n, length);
    }
    await this.toIdle();
    return out;
  }
}

// Erase, write, verify. eraseAll: every page of flash (settings and
// calibrations too); otherwise only the pages the firmware covers.
// The bootloader is left in DFU mode: switching off and on starts the firmware.
export async function flash(dfu, image, { eraseAll, onPhase = () => {}, onProgress = () => {} }) {
  const L = dfu.layout;
  const base = L.base, page = L.pageSize;
  const pages = eraseAll ? L.pages : Math.ceil(image.length / page);
  if (image.length > L.pages * page) throw new Error('The firmware is bigger than this chip\'s flash.');

  onPhase('Erasing');
  for (let i = 0; i < pages; i++) {
    await dfu.erasePage(base + i * page);
    onProgress(i + 1, pages);
  }
  onPhase('Writing');
  await dfu.write(base, image, onProgress);
  onPhase('Verifying');
  const back = await dfu.read(base, image.length, onProgress);
  for (let i = 0; i < image.length; i++)
    if (back[i] !== image[i]) throw new Error(`Verify failed at 0x${(base + i).toString(16)}`);
}
