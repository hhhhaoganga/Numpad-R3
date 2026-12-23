// Studio 投屏桥的模拟消息。只生成纯色画面，不枚举 Windows 窗口、不访问键盘。
const assert = require('node:assert/strict');
module.exports = async (page) => {
  const button = (name) => page.getByRole('button', { name, exact: true });
  const last = () => page.evaluate(() => msgs.at(-1));
  const emit = (data) => page.evaluate((data) => deliver({ data }), data);
  const idle = { cast: { phase: 'idle', options: null } };
  const live = {
    phase: 'live',
    options: { kind: 'extend', send: true, quality: 1, landscape: true, crop: false, slot: 2, hz: 20 },
    rates: { fps: 12.3, kib: 279.8 },
    location: '800 × 600 / 桌面位置 (-800, 0)',
  };
  await page.evaluate(() => {
    tick({ view: 0, points: 3, castFirmware: false });
    previewTab('display');
  });
  await button('电脑投屏').click();
  assert.equal(await page.evaluate(() => msgs.filter((m) => m.startsWith('cast:')).length), 0);
  assert.ok(await button('启动扩展屏').isDisabled());
  await page.evaluate(() => tick({ castFirmware: true, view: 2 }));
  await button('返回主菜单').click();
  assert.equal(await last(), 'set:0:0');
  await page.evaluate(() => tick({ view: 0, points: 2 }));
  assert.ok(await button('启动扩展屏').isDisabled());
  await page.evaluate(() => tick({ points: 3 }));
  assert.equal(await button('画质均衡').getAttribute('aria-pressed'), 'true');
  await button('横屏 90°').click();
  const modes = page.locator('.cast-selects select');
  await modes.first().selectOption('2');
  await modes.last().selectOption('20');
  assert.match(await page.locator('.cast-panel').textContent(), /800 × 600/);
  await button('启动扩展屏').click();
  assert.equal(await last(), 'cast:start:extend:1:2:0:20:1:-');
  assert.ok(await button('启动扩展屏').isDisabled());
  await emit({ cast: { ...live, phase: 'starting', progress: '正在配置扩展桌面…' } });
  assert.match(await page.locator('.cast-box .note').textContent(), /正在配置/);
  await emit({ cast: live });
  assert.equal(await button('竖屏').count(), 0);
  assert.equal(await button('指定窗口').count(), 0);
  assert.match(await page.locator('.cast-summary').textContent(), /横屏 90°/);
  assert.equal(await page.locator('.cast-panel canvas').getAttribute('width'), '320');
  assert.match(await page.locator('.cast-stat').first().textContent(), /12.3/);
  await button('游戏流畅').click();
  assert.equal(await last(), 'cast:quality:0');
  await emit({ cast: { ...live, options: { ...live.options, quality: 0 } } });
  assert.equal(await button('游戏流畅').getAttribute('aria-pressed'), 'true');
  await page.evaluate(() => {
    const solid = (color) => {
      const src = document.createElement('canvas');
      src.width = 240;
      src.height = 320;
      const ctx = src.getContext('2d');
      ctx.fillStyle = color;
      ctx.fillRect(0, 0, 240, 320);
      return src.toDataURL();
    };
    window.frame = () => deliver({ data: 'cast-frame:' + solid('#cc1122') });
    window.localPanel = () =>
      deliver({
        data: {
          device: {
            serial: 'FIXTURE',
            castFirmware: true,
            points: 3,
            view: 0,
            modern: true,
            fx: 1,
            on: true,
          },
          settings: {},
          metrics: Array(11).fill(0),
          screen: solid('#00aa33'),
          panelChanged: true,
          request: -1,
        },
      });
    frame();
    localPanel();
  });
  await page.waitForFunction(
    () => lcdColor().join(',') === '204,17,34,255' && msgs.at(-1) === 'cast:next'
  );
  assert.equal(await page.locator('.connection .live').count(), 1);
  if (process.env.CAST_PREVIEW) await page.screenshot({ path: process.env.CAST_PREVIEW });
  await button('键盘应用').click();
  assert.ok(await button('主菜单').isDisabled());
  await button('投屏控制').click();
  await emit({ park: true });
  const bookmark = await last();
  assert.ok(bookmark.startsWith('bookmark:') && JSON.parse(bookmark.slice(9)).castTab);
  assert.ok(!bookmark.includes('base64'));
  await emit(bookmark);
  await emit({ cast: live });
  assert.equal(await page.evaluate(() => msgs.filter((m) => m.startsWith('cast:start')).length), 1);
  await button('停止投屏').click();
  assert.equal(await last(), 'cast:stop');
  await emit({ cast: { ...live, phase: 'stopping' } });
  assert.ok(await button('正在停止…').isDisabled());
  await emit(idle);
  await page.waitForFunction(() => lcdColor().join(',') === '0,170,51,255');
  await button('指定窗口').click();
  assert.equal(await last(), 'cast:windows');
  assert.ok(await button('开始投屏').isDisabled());
  const token = 'a'.repeat(32);
  await emit({ castWindows: [{ token, title: '<b>示例</b>' }] });
  await page.locator('.cast-window').selectOption(token);
  await modes.first().selectOption('1');
  await button('本地预览').click();
  assert.equal(await last(), 'cast:preview:window:1:2:1:20:0:' + token);
  await emit({ cast: { ...live, options: { ...live.options, kind: 'window', send: false } } });
  await page.evaluate(() => {
    msgs.length = 0;
    frame();
  });
  await page.waitForFunction(() => msgs.includes('cast:next'));
  assert.deepEqual(await page.evaluate(() => lcdColor()), [0, 170, 51, 255]);
  assert.ok(await button('停止预览').isVisible());
  await emit({ cast: { ...idle.cast, error: '窗口已关闭' } });
  assert.match(await page.locator('.cast-box .warning').textContent(), /窗口已关闭/);
  assert.ok(!(await page.evaluate(() => localStorage.getItem('numpad.r3.display.v1').includes('示例'))));
  await button('刷新窗口').click();
  assert.ok(await button('本地预览').isDisabled());
  await button('像素时钟').click();
  assert.equal(await button('游戏流畅').count(), 0);
  await button('开始投屏').click();
  assert.ok((await last()).startsWith('cast:start:clock:'));
  await emit({ cast: { ...live, options: { ...live.options, kind: 'clock' } } });
  await emit({ device: null, settings: {}, metrics: Array(11).fill(0), request: -1 });
  await button('停止投屏').click();
  assert.equal(await last(), 'cast:stop');
  await emit(idle);
  assert.ok(await button('开始投屏').isDisabled());
  assert.deepEqual(await page.evaluate(() => msgs.filter((m) => m.startsWith('log:'))), []);
  console.log(
    'PASS: Studio cast controls, live quality, frame ACK, HID/twin isolation, restore, preview, errors and unplug'
  );
};
