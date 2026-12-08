// A simulated STM32F072 DfuSe bootloader behind a fake WebUSB device.
// Run: node flasher/test/dfuse.test.mjs
import assert from 'node:assert/strict';
import { DfuSe, flash, parseLayout } from '../dfuse.js';

const BASE = 0x08000000, PAGE = 2048, PAGES = 64, XFER = 2048;
const S = { IDLE: 2, DNBUSY: 4, DNLOAD_IDLE: 5, ERROR: 10 };

class FakeF072 {
  constructor({ name = '@Internal Flash  /0x08000000/064*0002Kg', startState = S.IDLE, failWriteAt = -1, browserNames = true } = {}) {
    this.flash = new Uint8Array(PAGES * PAGE).fill(0x5a);   // old firmware
    this.state = startState; this.status = 0;
    this.ptr = BASE; this.pending = null; this.failWriteAt = failWriteAt;
    this.erased = new Set(); this.name = name;
    // As the F072 lists them: option bytes first, then the flash (string 4)
    this.strings = { 4: name, 5: '@Option Bytes  /0x1FFFF800/01*016 e' };
    this.configuration = { interfaces: [{ interfaceNumber: 0, alternates: [
      { alternateSetting: 1, interfaceClass: 0xfe, interfaceSubclass: 1, interfaceName: browserNames ? this.strings[5] : null },
      { alternateSetting: 0, interfaceClass: 0xfe, interfaceSubclass: 1, interfaceName: browserNames ? name : null },
    ] }] };
  }
  async open() {} async close() {} async selectConfiguration() {} async claimInterface() {}
  async selectAlternateInterface(i, a) { assert.equal(a, 0, 'picks the internal flash'); }

  async controlTransferIn(setup, length) {
    if (setup.requestType === 'standard') {
      if (setup.value >> 8 === 3) {              // string descriptor
        const str = this.strings[setup.value & 0xff];
        const b = new Uint8Array(2 + 2 * str.length); b[0] = b.length; b[1] = 3;
        for (let i = 0; i < str.length; i++) b[2 + 2 * i] = str.charCodeAt(i);
        return { status: 'ok', data: new DataView(b.buffer, 0, Math.min(b.length, length)) };
      }
      // configuration descriptor: two alternates and a DFU functional descriptor
      const b = new Uint8Array([9, 2, 45, 0, 1, 1, 0, 0x80, 50,
                                9, 4, 0, 0, 0, 0xfe, 1, 2, 4,
                                9, 4, 0, 1, 0, 0xfe, 1, 2, 5,
                                9, 0x21, 0x0b, 0xff, 0, XFER & 0xff, XFER >> 8, 0x1a, 0x01]);
      return { status: 'ok', data: new DataView(b.buffer) };
    }
    switch (setup.request) {
      case 3: {                                  // GETSTATUS: runs what was downloaded
        if (this.state === S.DNBUSY) {
          this.run();
          if (this.state !== S.ERROR) this.state = S.DNLOAD_IDLE;
        } else if (this.pending) this.state = S.DNBUSY;
        const b = new Uint8Array([this.status, this.state === S.DNBUSY ? 5 : 0, 0, 0, this.state, 0]);
        return { status: 'ok', data: new DataView(b.buffer) };
      }
      case 2: {                                  // UPLOAD
        assert.ok(this.state === S.IDLE || this.state === 9, `upload from state ${this.state}`);
        assert.ok(setup.value >= 2);
        const a = this.ptr - BASE + (setup.value - 2) * XFER;
        this.state = 9;
        const b = this.flash.slice(a, a + length);
        return { status: 'ok', data: new DataView(b.buffer) };
      }
    }
    throw new Error('unexpected IN ' + setup.request);
  }

  async controlTransferOut(setup, data) {
    switch (setup.request) {
      case 1: {                                  // DNLOAD
        assert.ok(this.state === S.IDLE || this.state === S.DNLOAD_IDLE, `download from state ${this.state}`);
        const d = new Uint8Array(data.buffer ? data.buffer.slice(data.byteOffset, data.byteOffset + data.byteLength) : data);
        this.pending = { block: setup.value, data: d };
        this.state = S.DNBUSY;
        return { status: 'ok' };
      }
      case 4: this.state = S.IDLE; this.status = 0; return { status: 'ok' };          // CLRSTATUS
      case 6: assert.notEqual(this.state, S.ERROR); this.state = S.IDLE; this.pending = null; return { status: 'ok' }; // ABORT
    }
    throw new Error('unexpected OUT ' + setup.request);
  }

  run() {
    const { block, data } = this.pending; this.pending = null;
    if (block === 0) {
      const addr = data[1] | (data[2] << 8) | (data[3] << 16) | (data[4] << 24) >>> 0;
      if (data[0] === 0x21) { this.ptr = addr >>> 0; return; }
      if (data[0] === 0x41) {
        const a = (addr >>> 0) - BASE;
        assert.equal(a % PAGE, 0, 'erase on a page boundary');
        this.flash.fill(0xff, a, a + PAGE); this.erased.add(a / PAGE); return;
      }
      throw new Error('unknown DfuSe command ' + data[0]);
    }
    assert.ok(block >= 2);
    const a = this.ptr - BASE + (block - 2) * XFER;
    if (a === this.failWriteAt) { this.state = S.ERROR; this.status = 0x0a; return; }   // errPROG
    for (let i = 0; i < data.length; i++) {
      assert.equal(this.flash[a + i], 0xff, `write to an unerased byte at 0x${(BASE + a + i).toString(16)}`);
      this.flash[a + i] = data[i];
    }
  }
}

function image(n) { const b = new Uint8Array(n); for (let i = 0; i < n; i++) b[i] = (i * 7 + (i >> 8)) & 0xff; return b; }

async function connect(dev) { const d = new DfuSe(dev); await d.open(); return d; }

let passed = 0;
async function test(name, fn) { await fn(); passed++; console.log('  ok  ' + name); }

await test('parses the F072 layout', () => {
  assert.deepEqual(parseLayout('@Internal Flash  /0x08000000/064*0002Kg'), { base: BASE, pages: 64, pageSize: 2048 });
  assert.deepEqual(parseLayout('@Internal Flash  /0x08000000/128*0002Kg'), { base: BASE, pages: 128, pageSize: 2048 });
  assert.equal(parseLayout(''), null);
});

await test('reads wTransferSize and the layout', async () => {
  const d = await connect(new FakeF072());
  assert.equal(d.xfer, XFER);
  assert.deepEqual(d.layout, { base: BASE, pages: 64, pageSize: 2048 });
});

await test('reads the layout itself when the browser gives no names (Chrome on macOS)', async () => {
  const d = await connect(new FakeF072({ browserNames: false }));
  assert.deepEqual(d.layout, { base: BASE, pages: 64, pageSize: 2048 });
  const dev = new FakeF072({ browserNames: false }), img = image(9000);
  await flash(await connect(dev), img, { eraseAll: true });
  assert.deepEqual(dev.flash.subarray(0, img.length), img);
});

await test('full erase: every page erased, firmware written and verified, rest blank', async () => {
  const dev = new FakeF072(), img = image(115066);
  const phases = [];
  await flash(await connect(dev), img, { eraseAll: true, onPhase: p => phases.push(p) });
  assert.deepEqual(phases, ['Erasing', 'Writing', 'Verifying']);
  assert.equal(dev.erased.size, 64);
  assert.deepEqual(dev.flash.subarray(0, img.length), img);
  assert.ok(dev.flash.subarray(img.length).every(b => b === 0xff));
});

await test('keep settings: only the firmware pages erased, settings pages untouched', async () => {
  const dev = new FakeF072(), img = image(115066);
  await flash(await connect(dev), img, { eraseAll: false });
  assert.equal(dev.erased.size, Math.ceil(img.length / PAGE));
  assert.deepEqual(dev.flash.subarray(0, img.length), img);
  assert.ok(dev.flash.subarray(Math.ceil(img.length / PAGE) * PAGE).every(b => b === 0x5a));
});

await test('recovers a bootloader left in an error state', async () => {
  const dev = new FakeF072({ startState: S.ERROR }), img = image(5000);
  await flash(await connect(dev), img, { eraseAll: false });
  assert.deepEqual(dev.flash.subarray(0, img.length), img);
});

await test('a write error stops with a message', async () => {
  const dev = new FakeF072({ failWriteAt: 4096 });
  await assert.rejects(flash(await connect(dev), image(10000), { eraseAll: false }), /Writing 0x8001000 failed/);
});

await test('refuses an image bigger than the flash', async () => {
  await assert.rejects(flash(await connect(new FakeF072()), image(131073), { eraseAll: true }), /bigger/);
});

console.log(`${passed} passed`);
