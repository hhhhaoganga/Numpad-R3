// Offline regression: only this browser's synthetic key events. No real keyboard or USB access.
const { chromium } = require('playwright');
const path = require('node:path'),
  fs = require('node:fs'),
  assert = require('node:assert/strict');
const ui = path.resolve(__dirname, '../../../build/desktop/ui');
(async () => {
  const browser = await chromium.launch({
    channel: 'chrome',
    headless: true,
    args: ['--enable-unsafe-swiftshader'],
  });
  try {
    const page = await browser.newPage({ viewport: { width: 1380, height: 875 } });
    const errors = [];
    page.on('pageerror', (e) => {
      errors.push(e.message);
      console.error(e.message);
    });
    await page.route('**/*', async (r) => {
      const url = new URL(r.request().url());
      const file = path.join(ui, path.basename(url.pathname));
      if (url.origin !== 'https://studio.local' || !fs.existsSync(file)) return r.abort();
      if (url.pathname === '/model.js') {
        // Sample actual mesh positions in this isolated test renderer, never in the shipped app.
        let js = fs.readFileSync(file, 'utf8').replace(
          '/* R3_PRE_DRAW */',
          `window.cadState=()=>({rearBuilt,meshes:rearParts.children.length,shown:rearParts.visible,art:!!rearMask.map,spread});
       window.lcdColor=()=>Array.from(dial.getImageData(5,5,1,1).data);
       window.probe=()=>keys.map(k=>{
         const b=canvas.getBoundingClientRect();const v=k.mesh.localToWorld(new V(0,0,.35)).project(camera);
         return {x:b.x+(v.x+1)*b.width/2,y:b.y+(1-v.y)*b.height/2,z:k.mesh.position.z};
       });/* R3_PRE_DRAW */`
        );
        return r.fulfill({ body: js, contentType: 'text/javascript' });
      }
      return r.fulfill({ path: file });
    });
    await page.addInitScript(() => {
      window.msgs = [];
      window.chrome.webview = {
        postMessage(m) {
          msgs.push(m);
        },
        addEventListener(_, cb) {
          window.deliver = cb;
        },
      };
      const dev = {
        serial: 'FIXTURE',
        modern: true,
        nkro: true,
        hasPerf: true,
        view: 0,
        fx: 1,
        on: true,
        rate: 100,
        limit: 30,
        color: 1,
        origin: 8,
        rev: 1,
        waves: [],
      };
      window.tick = (extra = {}, command = '') => {
        Object.assign(dev, extra);
        deliver({
          data: {
            device: { ...dev },
            metrics: Array(11).fill(0),
            settings: {},
            command,
            request: command ? Number(command.slice(-1)) : -1,
          },
        });
      };
    });
    await page.goto('https://studio.local/index.html');
    await page.waitForFunction(() => !!window.probe);
    await page.getByRole('button', { name: '按键测试', exact: true }).click();
    await page.waitForTimeout(1300);
    assert.equal((await page.evaluate(() => cadState())).rearBuilt, false);
    const codes =
      'NumLock NumpadDivide NumpadMultiply NumpadSubtract Numpad7 Numpad8 Numpad9 NumpadAdd Numpad4 Numpad5 Numpad6 Numpad1 Numpad2 Numpad3 NumpadEnter Numpad0 NumpadDecimal'.split(
        ' '
      );
    const send = (which, type = 'keydown', opts = {}) =>
      page.evaluate(
        ({ which, type, opts }) => {
          for (const code of which)
            window.dispatchEvent(
              new KeyboardEvent(type, { code, cancelable: true, bubbles: true, ...opts })
            );
        },
        { which, type, opts }
      );
    const waitForCaps = async (mask) => {
      await page.waitForFunction(
        (m) => probe().every((k, i) => Math.abs(k.z - ((m >> i) & 1 ? 0.016 : 0.088)) < 0.0002),
        mask,
        { timeout: 6000 }
      );
    };
    const check = async (mask, count, peak, seen) => {
      await waitForCaps(mask);
      assert.equal(await page.locator('.keygrid .down').count(), count);
      assert.deepEqual(
        await page
          .locator('.key-stats b')
          .evaluateAll((items) => items.map((e) => parseInt(e.textContent))),
        [count, peak, seen]
      );
    };
    await send(codes);
    await page.waitForTimeout(1000);
    await check(131071, 17, 17, 17);
    await send(codes, 'keydown', { repeat: true });
    await send(
      codes.filter((_, i) => i % 2 === 0),
      'keyup',
      { ctrlKey: true }
    );
    await check(0xaaaa, 8, 17, 17);
    console.log('PASS: hold all 17 > 1s, ignore repeats, 9 independent releases, 8 still down');
    if (process.env.TWIN_PREVIEW) await page.screenshot({ path: process.env.TWIN_PREVIEW });
    await page.getByRole('button', { name: '清空', exact: true }).click();
    await check(0xaaaa, 8, 8, 8);
    await page.evaluate(() => window.dispatchEvent(new Event('blur')));
    await check(0, 0, 8, 8);
    await page.getByRole('button', { name: '清空', exact: true }).click();
    await check(0, 0, 0, 0);
    await page.keyboard.down('Numpad1');
    await page.keyboard.down('Numpad2');
    await check((1 << 11) | (1 << 12), 2, 2, 2);
    await page.keyboard.up('Numpad1');
    await check(1 << 12, 1, 2, 2);
    await page.locator('.keygrid button').nth(12).hover();
    await page.mouse.down();
    await page.keyboard.up('Numpad2');
    await check(1 << 12, 0, 2, 2);
    await page.mouse.up();
    await check(0, 0, 2, 2);
    const xy = await page.evaluate(() => probe()[7]);
    await page.mouse.move(xy.x, xy.y);
    await page.mouse.down();
    await page.waitForTimeout(650);
    await check(1 << 7, 0, 2, 2);
    await page.mouse.up();
    await check(0, 0, 2, 2);
    await page.mouse.down();
    await page.mouse.move(xy.x - 40, xy.y + 35, { steps: 4 });
    await check(0, 0, 2, 2);
    await page.mouse.up();
    await page.evaluate(() => tick());
    const arm = async () => {
      await page.locator('.compare-key').click();
      assert.equal(await page.evaluate(() => msgs.at(-1)), 'fx:5');
      await page.evaluate(() => tick({ fx: 5, rev: 2, waves: [8, 0] }, 'fx:5'));
      assert.equal(await page.locator('.trial-info.arm').count(), 1);
      await page.evaluate(() => tick({ rev: 3, waves: [] }));
      assert.equal(await page.locator('.trial-info.ready').count(), 1);
    };
    const finish = async () => {
      await page.waitForTimeout(900);
      await page.evaluate(() => tick());
      assert.equal(await page.locator('.trial-info.done').count(), 1);
      assert.equal(await page.evaluate(() => msgs.at(-1)), 'fx:1');
      await page.evaluate(() => tick({ fx: 1, rev: 6, waves: [] }, 'fx:1'));
    };
    await arm();
    await send(codes);
    await send(codes, 'keyup');
    await page.evaluate(() =>
      tick({ rev: 5, waves: Array.from({ length: 17 }, (_, i) => [i, 10]).flat() })
    );
    await finish();
    assert.equal(await page.locator('.keygrid .passed').count(), 17);
    assert.deepEqual(await page.locator('.key-stats b').allTextContents(), ['17', '17', '17']);
    await arm();
    await send(['Numpad0', 'Numpad1']);
    await send(['Numpad0', 'Numpad1'], 'keyup');
    await page.evaluate(() => tick({ rev: 5, waves: [14, 12, 16, 11, 16, 10, 10, 9] }));
    await finish();
    assert.deepEqual(await page.locator('.key-stats b').allTextContents(), ['3', '2', '2']);
    assert.deepEqual(await page.locator('.onlyBoard').allTextContents(), ['+', '↵']);
    assert.deepEqual(await page.locator('.onlyHost').allTextContents(), ['1']);
    if (process.env.TWIN_PREVIEW)
      await page.screenshot({ path: process.env.TWIN_PREVIEW.replace('held', 'chord') });
    // A new WebView has no connection, held-key state or history of its own.
    const bookmark = await page.evaluate(() => {
      deliver({ data: { park: true } });
      return msgs.findLast((m) => m.startsWith('bookmark:'));
    });
    assert.ok(bookmark && bookmark.length <= 2048);
    await page.reload();
    await page.waitForFunction(() => !!window.deliver);
    await page.evaluate((m) => {
      deliver({ data: m });
      tick();
    }, bookmark);
    await page.waitForFunction(() => !!window.probe);
    await waitForCaps(0);
    assert.equal(await page.locator('.keygrid .down').count(), 0);
    assert.deepEqual(await page.locator('.key-stats b').allTextContents(), ['3', '2', '2']);
    assert.deepEqual(await page.locator('.onlyHost').allTextContents(), ['1']);
    await page.evaluate(() => {
      const src = document.createElement('canvas');
      src.width = 240;
      src.height = 320;
      const ctx = src.getContext('2d');
      ctx.fillStyle = '#2496da';
      ctx.fillRect(0, 0, 240, 320);
      const data = {
        device: {
          serial: 'FIXTURE',
          modern: true,
          nkro: true,
          view: 0,
          on: false,
          fx: 1,
          limit: 30,
          rate: 100,
          color: 1,
        },
        metrics: Array(11).fill(0),
        settings: {},
        request: -1,
      };
      window.panelUpdate = () => deliver({ data: { ...data, screen: null, panelChanged: false } });
      deliver({ data: { ...data, screen: src.toDataURL(), panelChanged: true } });
    });
    await page.waitForFunction(() => lcdColor().join(',') === '36,150,218,255');
    await page.evaluate(() => {
      panelUpdate();
      previewTab('keys');
    });
    await page.waitForTimeout(150);
    assert.deepEqual(await page.evaluate(() => lcdColor()), [36, 150, 218, 255]);
    assert.equal((await page.evaluate(() => cadState())).rearBuilt, false);
    await page.getByRole('button', { name: '爆炸图', exact: true }).click();
    await page.waitForFunction(() => cadState().spread === 1 && cadState().art);
    const full = await page.evaluate(() => cadState());
    assert.ok(full.shown && full.meshes > 0);
    if (process.env.TWIN_PREVIEW)
      await page.screenshot({ path: process.env.TWIN_PREVIEW.replace('held', 'exploded') });
    await page.getByRole('button', { name: '俯视', exact: true }).click();
    await page.waitForFunction(() => cadState().spread === 0 && !cadState().shown);
    assert.equal((await page.evaluate(() => cadState())).meshes, full.meshes);
    console.log(
      'PASS: restored tab and completed chord without stuck keys, delta LCD retained, deferred CAD and PCB artwork loaded'
    );
    await page.evaluate(() => tick());
    await arm();
    await page.evaluate(() => window.dispatchEvent(new Event('blur')));
    assert.equal(await page.locator('.trial-info.error').count(), 1);
    assert.equal(await page.evaluate(() => msgs.at(-1)), 'fx:1');
    assert.deepEqual(await page.evaluate(() => msgs.filter((m) => m.startsWith('log:'))), []);
    console.log(
      'PASS: demo wave isolation, 17/17 chord, wire order, dedup, deliberate mismatches, blur and effect restore'
    );
    await page.evaluate(() => {
      tick({ view: 4, hasPet: false, points: 3 });
      previewTab('display');
    });
    assert.equal(await page.locator('.petbar').count(), 0);
    await page.evaluate(() => tick({ hasPet: true, petStyle: 0, petClose: 0 }));
    for (let i = 0; i < 4; i++) {
      await page.locator('.skins button').nth(i).click();
      assert.equal(await page.evaluate(() => msgs.at(-1)), 'pet:' + (i + 4));
      await page.evaluate((petStyle) => tick({ petStyle }), i);
      assert.equal(await page.locator('.skins button').nth(i).getAttribute('aria-pressed'), 'true');
    }
    for (let i = 0; i < 3; i++) {
      await page.locator('.care button').nth(i).click();
      assert.equal(await page.evaluate(() => msgs.at(-1)), 'pet:' + (i + 1));
    }
    await page.locator('.petbar .link').click();
    assert.equal(await page.evaluate(() => msgs.at(-1)), 'pet:8');
    console.log(
      'PASS: V3.1 legacy controls, V3.2 skin selection, feeding, water, pat, and portrait controls'
    );
    await page.evaluate(() => {
      tick({ on: true, limit: 15 });
      previewTab('lighting');
    });
    const slider = page.locator('.tuning input').first();
    assert.equal(await slider.getAttribute('aria-valuetext'), '50%');
    const maxButton = page.getByRole('button', { name: '最高亮度 100%', exact: true });
    await maxButton.click();
    assert.equal(await page.evaluate(() => msgs.at(-1)), 'set:1:30');
    await page.evaluate(() => tick({ limit: 30 }, 'set:1:30'));
    assert.equal(await slider.getAttribute('aria-valuetext'), '100%');
    assert.ok(await maxButton.isDisabled());
    await slider.press('ArrowLeft');
    assert.equal(await page.evaluate(() => msgs.at(-1)), 'set:1:29');
    await page.evaluate(() => tick({ limit: 29 }, 'set:1:29'));
    await slider.press('End');
    assert.equal(await page.evaluate(() => msgs.at(-1)), 'set:1:30');
    console.log('PASS: 50% to 100% quick action, slider End and readback');
    await require('./check-cast.cjs')(page);
    assert.deepEqual(errors, []);
    console.log(
      'PASS: history reset, blur, native browser keyup, overlapping grid + keyboard, pointer hold on 3D +, orbit drag cancellation'
    );
  } finally {
    await browser.close();
  }
})().catch((e) => {
  console.error(e);
  process.exitCode = 1;
});
