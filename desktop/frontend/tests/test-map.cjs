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
            moduleResult: extra.moduleResult,
            mapResult: extra.mapResult,
            request: command.startsWith('fx:') ? Number(command.slice(-1)) : -1,
          },
        });
      };
    });
    await page.goto('https://studio.local/index.html');
    await page.waitForFunction(() => !!window.probe);

    const orig = [83, 84, 85, 86, 95, 96, 97, 87, 92, 93, 94, 89, 90, 91, 88, 98, 99];
    const start = {
      hasMap: true,
      hasPet: true,
      keyMap: orig,
      mapVersion: 1,
      remapped: false,
      mapHeld: 0,
      mapPressed: 0,
      points: 3,
    };
    const deliver = (data, cmd = '') => page.evaluate(([v, m]) => tick(v, m), [data, cmd]);
    const button = (label) => page.getByRole('button', { name: label, exact: true });
    await deliver({ hasMap: false, hasPet: true });
    await button('按键映射').click();
    await page.waitForTimeout(1000);
    assert.equal(await page.locator('.mapgrid button').count(), 17);
    await button('按键录入').click();
    await page.keyboard.press('KeyA');
    assert.ok(await button('写入键盘').isDisabled());
    await deliver(start);
    assert.equal(await page.locator('.mapgrid .mapped').count(), 0);
    const codeOut = path.resolve(__dirname, '../../../build/keycodes.cjs');
    require('esbuild').buildSync({
      entryPoints: [path.join(__dirname, '../src/keycodes.ts')],
      format: 'cjs',
      bundle: true,
      outfile: codeOut,
    });
    const ids = require(codeOut)
      .choices.map((k) => k.id)
      .sort((a, b) => a - b);
    const allowed = Array.from({ length: 256 }, (_, i) => i).filter(
      (i) => i === 0 || (i >= 4 && i <= 0xa4) || (i >= 0xb0 && i <= 0xdd) || (i >= 0xe0 && i <= 0xef)
    );
    assert.equal(ids.length, 224);
    assert.deepEqual(ids, allowed);
    await button('实体键 0').click();
    await button('按键录入').click();
    await page.evaluate(() => window.dispatchEvent(new Event('blur')));
    await page.keyboard.press('KeyQ');
    assert.ok(await button('写入键盘').isDisabled());
    await button('选择按键').click();
    await page.getByRole('searchbox').pressSequentially('Ctrl');
    assert.equal(await page.locator('.choices button').count(), 2);
    await page.keyboard.press('Escape');
    await button('按键录入').click();
    await page.keyboard.press('Space');
    assert.equal(await page.locator('.mapgrid .edited').getAttribute('aria-label'), '实体键 0');
    await button('还原此键').click();
    assert.ok(await button('写入键盘').isDisabled());
    const pos = await page.evaluate(() => probe()[7]);
    await page.mouse.click(pos.x, pos.y);
    assert.equal(
      await page.locator('.mapgrid [aria-pressed=true]').getAttribute('aria-label'),
      '实体键 +'
    );
    await button('按键录入').click();
    await page.keyboard.press('ControlLeft');
    await button('实体键 7').click();
    await button('选择按键').click();
    await page.getByRole('searchbox').fill('F12');
    await page.locator('.choices button').getByText('F12', { exact: true }).click();
    await button('实体键 8').click();
    await button('按键录入').click();
    await page.keyboard.press('KeyW');
    await button('实体键 4').click();
    await button('按键录入').click();
    await page.keyboard.press('KeyA');
    await button('实体键 5').click();
    await button('按键录入').click();
    await page.keyboard.press('KeyS');
    await button('实体键 6').click();
    await button('按键录入').click();
    await page.keyboard.press('KeyD');
    await button('实体键 ↵').click();
    await button('选择按键').click();
    await button('媒体').click();
    await button('播放 / 暂停').click();
    await button('实体键 7').click();
    await page.waitForTimeout(370);
    assert.equal(await page.locator('.mapgrid .edited').count(), 7);
    const preview = (name) =>
      page.screenshot({ path: path.resolve(__dirname, '../../../build/previews/' + name + '.png') });
    const modal = page.getByRole('dialog'),
      action = (label) => modal.getByRole('button', { name: label, exact: true });
    const tab = (label) =>
      page.locator('.profile-tabs').getByRole('button', { name: label, exact: true });
    const selected = async (label) => assert.equal(await tab(label).getAttribute('aria-pressed'), 'true');
    const edit = async (key, code) => {
      await button('实体键 ' + key).click();
      await button('按键录入').click();
      await page.keyboard.press(code);
    };
    const mapped = async (n) => assert.equal(await page.locator('.mapgrid .mapped').count(), n);
    const writes = () => page.evaluate(() => msgs.filter((m) => m.startsWith('map:')));
    const setName = async (name) => modal.getByLabel('配置名称').fill(name);
    const target = async (label) => {
      await action(label).click();
      await action('确认保存').click();
    };
    await selected('默认配置');
    await button('保存配置').click();
    assert.equal(await action('默认配置').count(), 0);
    await preview('save-profile');
    await target('配置 1');
    await selected('配置 1');
    await mapped(7);
    await tab('默认配置').click();
    await mapped(0);
    assert.ok(await button('写入键盘').isDisabled());
    await tab('配置 1').click();
    await mapped(7);
    await page.waitForTimeout(2450);
    await preview('map');
    await button('选择按键').click();
    await button('功能键').click();
    await page.waitForTimeout(220);
    await preview('picker');
    await button('收起列表').click();
    const wanted = orig.slice();
    wanted[4] = 69;
    wanted[7] = 224;
    wanted[5] = 26;
    wanted[8] = 4;
    wanted[9] = 22;
    wanted[10] = 7;
    wanted[14] = 236;
    const msg = 'map:1:' + Buffer.from(wanted).toString('hex').toUpperCase();
    assert.equal(await page.evaluate(() => msgs.filter((m) => m.startsWith('map:')).length), 0);
    await button('新建配置').click();
    assert.equal(await modal.getByLabel('配置名称').inputValue(), '配置 4');
    await setName('配置 1');
    assert.ok(await action('创建配置').isDisabled());
    await setName('默认配置');
    assert.ok(await action('创建配置').isDisabled());
    await setName('   ');
    assert.ok(await action('创建配置').isDisabled());
    await setName('游戏');
    await preview('new-profile');
    await action('创建配置').click();
    await mapped(7);
    await selected('游戏');
    await button('管理配置').click();
    assert.equal(await action('删除 默认配置').count(), 0);
    await preview('manage-profiles');
    await action('重命名 游戏').click();
    await setName('快捷操作');
    await page.keyboard.press('Enter');
    await selected('快捷操作');
    await button('管理配置').click();
    await action('删除 快捷操作').click();
    await action('取消').click();
    await selected('快捷操作');
    await button('管理配置').click();
    await action('删除 快捷操作').click();
    await action('确认删除').click();
    await mapped(7);
    await button('撤销修改').click();
    await mapped(0);
    await edit('0', 'KeyX');
    await tab('配置 2').click();
    await action('取消').click();
    await mapped(1);
    await tab('配置 1').click();
    await action('先保存').click();
    await target('配置 2');
    await mapped(7);
    await tab('配置 2').click();
    await mapped(1);
    assert.equal(await page.locator('.mapgrid .mapped b').innerText(), 'X');
    await edit('+', 'KeyC');
    await tab('默认配置').click();
    await action('放弃并切换').click();
    await mapped(0);
    await tab('配置 2').click();
    await mapped(1);
    await edit('0', 'KeyY');
    await button('保存配置').click();
    await action('确认覆盖').click();
    await button('新建配置').click();
    await setName('纯数字');
    await action('默认键位').click();
    await action('创建配置').click();
    await mapped(0);
    await button('管理配置').click();
    await action('配置 3').click();
    await edit('↵', 'KeyM');
    await button('保存配置').click();
    await target('配置 3');
    assert.deepEqual(await writes(), []);
    // WebView teardown/recreation: committed profiles are independent of the board or the draft bookmark.
    await page.reload();
    await page.waitForFunction(() => !!window.probe);
    await deliver(start);
    await button('按键映射').click();
    await selected('默认配置');
    await tab('配置 2').click();
    await mapped(1);
    assert.equal(await page.locator('.mapgrid .mapped b').innerText(), 'Y');
    await tab('配置 3').click();
    await mapped(1);
    assert.equal(await page.locator('.mapgrid .mapped b').innerText(), 'M');
    await tab('配置 1').click();
    await edit('0', 'KeyV');
    const bm = await page.evaluate(() => {
      deliver({ data: { park: true } });
      return msgs.findLast((m) => m.startsWith('bookmark:'));
    });
    await page.reload();
    await page.waitForFunction(() => !!window.probe);
    await page.evaluate((m) => deliver({ data: m }), bm);
    await deliver(start);
    await selected('配置 1');
    await mapped(8);
    await button('撤销修改').click();
    await mapped(7);
    assert.deepEqual(await writes(), []);
    console.log(
      'PASS: immutable factory, separate slots 1/2/3, save-as and overwrite, create, rename, delete, switch guard, reload and tray draft; zero HID writes'
    );
    await button('写入键盘').click();
    assert.equal(await page.evaluate(() => msgs.at(-1)), msg);
    assert.ok(await page.locator('.save-map').isDisabled());
    await deliver({ mapResult: 2 }, msg);
    assert.ok((await page.locator('.mapstate').innerText()).includes('松开'));
    await button('写入键盘').click();
    await deliver({ mapResult: 0, mapVersion: 2, keyMap: wanted, remapped: true }, msg);
    assert.ok(await button('写入键盘').isDisabled());
    assert.ok((await page.locator('.mapstate').innerText()).includes('回读一致'));
    await button('恢复默认').click();
    assert.ok(await button('写入键盘').isEnabled());
    await button('撤销修改').click();
    assert.ok(await button('写入键盘').isDisabled());
    await button('按键测试').click();
    await deliver({ mapHeld: 192, mapPressed: 192 });
    assert.equal(await page.locator('.keygrid .down').count(), 2);
    await deliver({ mapHeld: 64, mapPressed: 0 });
    assert.equal(await page.locator('.keygrid .down').count(), 1);
    await deliver({ mapHeld: 0, mapPressed: 0 });
    await button('清空').click();
    const stat = async (i) => parseInt(await page.locator('.key-stats b').nth(i).innerText(), 10);
    await deliver({ mapHeld: 0, mapPressed: 65539, mapPeak: 1 }); // three taps in a single poll
    assert.deepEqual(await Promise.all([stat(0), stat(1), stat(2)]), [0, 1, 3]);
    await deliver({ mapHeld: 65536, mapPressed: 65536, mapPeak: 1 });
    await deliver({ mapHeld: 1, mapPressed: 1, mapPeak: 1 }); // one up, one down, never overlapping
    assert.deepEqual(await Promise.all([stat(0), stat(1)]), [1, 1]);
    await deliver({ mapHeld: 0, mapPressed: 131071, mapPeak: 17 });
    assert.deepEqual(await Promise.all([stat(0), stat(1), stat(2)]), [0, 17, 17]);
    await deliver({ mapHeld: 0, mapPressed: 0, mapPeak: 0 });
    await button('按键映射').click();
    for (const width of [940, 1050, 1185, 1330, 1440]) {
      await page.setViewportSize({ width, height: width < 1100 ? 640 : 850 });
      await page.waitForTimeout(260);
      const dims = await page.evaluate(() => {
        const head = document.querySelector('header'),
          area = document.querySelector('aside');
        return [
          head.clientWidth,
          head.scrollWidth,
          area.clientHeight,
          area.scrollHeight,
          document.querySelector('.save-map').getBoundingClientRect().bottom,
          innerHeight,
        ];
      });
      console.log('layout:', dims);
      if (width === 940) await preview('compact');
      assert.equal(dims[0], dims[1]);
      assert.ok(dims[4] <= dims[5]);
    }
    await selected('配置 1');
    assert.ok((await page.locator('.profile-live').innerText()).includes('配置 1'));
    await button('管理配置').click();
    await action('纯数字').click();
    await selected('纯数字');
    await mapped(0);
    await button('管理配置').click();
    await action('删除 配置 1').click();
    await action('确认删除').click();
    assert.ok((await page.locator('.profile-live').innerText()).includes('自定义键位'));
    await button('查看键盘').click();
    await mapped(7);
    assert.ok(await button('写入键盘').isDisabled());
    await edit('1', 'KeyP');
    await page.evaluate(() =>
      deliver({ data: { device: null, settings: {}, metrics: [], command: '', request: -1 } })
    );
    await deliver({ mapVersion: 2, keyMap: wanted, remapped: true });
    await mapped(8);
    await button('保存配置').click();
    await page.evaluate(() => {
      Storage.prototype.setItem = () => {
        throw new Error('quota exceeded');
      };
    });
    await action('确认覆盖').click();
    assert.ok((await modal.getByRole('alert').innerText()).includes('失败'));
    await action('关闭').click();
    await mapped(8);
    assert.deepEqual(await writes(), [msg, msg]);
    await page.reload();
    await page.waitForFunction(() => !!window.probe);
    await deliver({ hasMap: false });
    await button('按键映射').click();
    await tab('配置 2').click();
    await mapped(1);
    assert.ok(await button('写入键盘').isDisabled());
    await deliver(start);
    await selected('配置 2');
    await mapped(1);
    assert.ok(await button('写入键盘').isEnabled());
    assert.deepEqual(await writes(), []);
    await page.evaluate(() => localStorage.setItem('numpad.r3.keymaps.v1', '{bad'));
    await page.reload();
    await page.waitForFunction(() => !!window.probe);
    await deliver(start);
    await button('按键映射').click();
    assert.ok((await page.locator('.mapstate').innerText()).includes('备份'));
    await tab('配置 1').click();
    await mapped(7);
    console.log(
      'PASS: board matching, no implicit writes, preserved on disconnect, storage failure, older firmware and backup recovery'
    );
    await page.locator('.connection').click();
    assert.equal(await page.locator('.module-editor').count(), 0);
    await deliver({ hasModules: true, moduleVersion: 3, moduleMask: 4095, availableMask: 4095 });

    await button('像素桌宠').click();
    await button('旋转光谱').click();
    if (process.env.MODULE_PREVIEW) {
      await page.setViewportSize({ width: 1540, height: 1040 });
      await page.waitForTimeout(600);
      await page.screenshot({ path: process.env.MODULE_PREVIEW, animations: 'disabled' });
    }
    const updates = () => page.evaluate(() => msgs.filter((m) => m.startsWith('modules:')));
    assert.deepEqual(await updates(), []);
    await button('写入模块配置').click();
    assert.deepEqual(await updates(), ['modules:3:3069']);
    await deliver(
      { moduleVersion: 4, moduleMask: 3069, moduleResult: 0, hasPet: false },
      'modules:3:3069'
    );
    assert.equal(await button('像素桌宠').getAttribute('aria-pressed'), 'false');
    await button('灯光效果').click();
    assert.equal(await button('旋转光谱').count(), 0);
    await button('屏幕与同步').click();
    assert.equal(await button('像素桌宠').count(), 0);
    await page.locator('.connection').click();
    await deliver({ moduleVersion: 5, moduleMask: 1, availableMask: 1 });
    await button('彩虹波浪').click();
    assert.ok(await button('写入模块配置').isDisabled());
    console.log('PASS: module capability, explicit commit, disabled modules, last effect guard');
    assert.deepEqual(errors, []);
    console.log(
      'PASS: 224 IDs, blur, nonoverlapping taps and true peak, map preview, 3D key picking, capture/search/media, deferred writes, echo, busy guard, reset/undo, held source masks and old firmware'
    );
  } finally {
    await browser.close();
  }
})().catch((e) => {
  console.error(e);
  process.exitCode = 1;
});
