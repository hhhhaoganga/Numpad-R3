import { castState, castComputed, castMethods } from './cast';
import { keyName, toHex } from './keycodes';
import { bridge, post, pop, model, attachModel } from './bridge';
import { codes, chain, names, protocol, defaults } from '../../../shared/generated/protocol';
import { mapState, mapComputed, mapMethods } from './keymap';
import { profileState, profileComputed, profileMethods } from './profiles';
import { moduleState, moduleComputed, moduleMethods } from './modules';
declare const Vue: any;
window.addEventListener('error', (e) => post('log:' + e.message + ' @' + e.filename + ':' + e.lineno));
window.addEventListener('unhandledrejection', (e) => post('log:' + String(e.reason?.stack || e.reason)));
const glyphs = {
  plus: 'M12 5v14M5 12h14',
  list: 'M9 6h12M9 12h12M9 18h12M3 6h.5M3 12h.5M3 18h.5',
  edit: 'M4 20l4.5-1 12-12-3.5-3.5-12 12L4 20zM14 6.5l3.5 3.5',
  bin: 'M3 6h18M9 6V3h6v3M5 6l1 14h12l1-14M10 10v6M14 10v6',
  lock: 'M5 10h14v11H5zM8 10V7a4 4 0 0 1 8 0v3M12 14v3',

  save: 'M5 4h12l3 3v13H4V4zM8 4v6h8V4M8 20v-6h8v6',
  remap: 'M3 7h17m-5-5 5 5-5 5M21 17H4m5-5-5 5 5 5',
  timing: 'M3 18a10 10 0 1 1 18 0zM12 14l5-6M5 13h1M8 8l1 1M12 6v1M18 13h1',
  gear: 'M9 5 10 2h4l1 3 2 .9 3-1 2 3.6-2.3 2.4v2.2l2.3 2.4-2 3.6-3-1-2 .9-1 3h-4l-1-3-2-.9-3 1-2-3.6 2.3-2.4v-2.2L2 8.5l2-3.6 3 1z M15.5 12a3.5 3.5 0 1 1-7 0 3.5 3.5 0 1 1 7 0',
  lcd: 'M5 2h14v20H5zM9 18h6',
  overview: 'M3 3h7v7H3z M14 3h7v7h-7z M3 14h7v7H3z M14 14h7v7h-7z',
  lighting: 'M9 18h6m-5 3h4M8 15c0-2-3-3-3-7a7 7 0 0 1 14 0c0 4-3 5-3 7z M12 15v-5m-2-2 2 2 2-2',
  keys: 'M4 5h16q2 0 2 2v10q0 2-2 2H4q-2 0-2-2V7q0-2 2-2zM6 9h.1m3.9 0h.1m3.9 0h.1m3.9 0h.1M6 12h.1m3.9 0h.1m3.9 0h.1m3.9 0h.1M8 15h8',
  display: 'M4 3h16q2 0 2 2v10q0 2-2 2H4q-2 0-2-2V5q0-2 2-2zM12 17v4m-5 0h10',
  info: 'M22 12a10 10 0 1 1-20 0 10 10 0 0 1 20 0M12 11v6m0-10v.4',
  chevron: 'm9 6 6 6-6 6',
  right: 'M3 12h17m-6-6 6 6-6 6',
  chart: 'M2 12h5l3-9 4 18 3-9h5',
  sync: 'M20 10a8 8 0 0 0-14-4L4 8m0-5v5h5M4 14a8 8 0 0 0 14 4l2-2m0 5v-5h-5',
  angle: 'm12 2 9 5v10l-9 5-9-5V7zM3 7l9 5 9-5m-9 5v10',
  top: 'M4 4h16v16H4zM4 10h16M10 4v16',
  explode: 'm12 2 10 5-10 5L2 7zM2 12l10 5 10-5M2 17l10 5 10-5',
  reset: 'M3 10a9 9 0 1 1 1 7M3 4v6h6',
  mouse: 'M5 9a7 7 0 1 1 14 0v6a7 7 0 1 1-14 0zM12 6v4',
  expand: 'M3 9V3h6m6 0h6v6M3 15v6h6m6 0h6v-6',
  fold: 'M9 3v6H3m12-6v6h6M3 15h6v6m6 0v-6h6',
  close: 'M6 6l12 12M18 6 6 18',
  check: 'm4 12 5 5L20 6',
  cycle: 'M2 12a5 5 0 0 1 8-4l4 8a5 5 0 1 0 0-8l-4 8a5 5 0 0 1-8-4',
  pause: 'M8 5v14M16 5v14',
  chip: 'M5 5h14v14H5zM9 9h6v6H9zM9 2v3m6-3v3M9 19v3m6-3v3M2 9h3m-3 6h3m14-6h3m-3 6h3',
};
const icons = {
  props: ['id'],
  setup(props) {
    return () =>
      Vue.h(
        'svg',
        {
          viewBox: '0 0 24 24',
          width: 20,
          height: 20,
          stroke: 'currentColor',
          'stroke-width': 1.9,
          'stroke-linecap': 'round',
          'stroke-linejoin': 'round',
          fill: 'none',
          'aria-hidden': true,
        },
        [Vue.h('path', { d: glyphs[props.id] })]
      );
  },
};
const previewPointers = new Map<number, number>();
const pad = (n: number) => String(n).padStart(2, '0');
let notice: any;
const lcd = document.createElement('canvas');
lcd.width = 240;
lcd.height = 320;
const ctx = lcd.getContext('2d')!;
const plots = [0, 2, 1, 9, 10];
const live = {
  cast: { url: '', image: null as HTMLImageElement | null },
  panel: { url: '', image: null as HTMLImageElement | null },
  local: { url: '', image: null as HTMLImageElement | null },
};
async function updateImage(slot: typeof live.panel, url: string | null, redraw: () => void) {
  if (slot.url === (url || '')) return;
  slot.url = url || '';
  if (!url) {
    slot.image = null;
    return;
  }
  const img = new Image();
  img.src = url;
  try {
    await img.decode();
    if (slot.url !== url) return;
    slot.image = img;
  } catch {
    if (slot.url !== url) return;
    slot.url = '';
    slot.image = null;
  }
  redraw();
}
const imgs: any = {};
const files = ['home', 'wave', 'calc_start', '', 'pet', 'badge', 'ripple'];
let lcdReady = false;
const load = Promise.all(
  files.filter(Boolean).map(async (name) => {
    let x = new Image();
    x.src = name + '.png';
    await x.decode();
    imgs[name] = x;
  })
);
const app = Vue.createApp({
  data: () => ({
    ...castState(),
    ...moduleState(),
    ...mapState(),
    ...profileState(),
    tabs: {
      overview: ['overview', '设备概览'],
      lighting: ['lighting', '灯光效果'],
      display: ['display', '屏幕与同步'],
      mapping: ['remap', '按键映射'],
      keys: ['keys', '按键测试'],
      performance: ['timing', '性能测试'],
    },
    views: [
      ['angle', '立体'],
      ['top', '俯视'],
      ['explode', '爆炸图'],
    ],
    tab: 'overview',
    pose: 'angle',
    manual: false,
    wide: false,
    toast: '',
    d: null,
    waiting: !!bridge,
    busy: false,
    sync: false,
    ack: false,
    error: '请使用桌面应用连接 R3',
    metrics: [-1, -1, -1, 0, 0, 0, 0, 0, 0, -1, -1],
    history: [[], [], [], [], []],
    labels: ['CPU', '内存', 'GPU', 'Wi-Fi'],
    colors: ['#305ef1', '#823bd7', '#009b81', '#0897b5', '#f1773d'],
    settings: { startup: false, silent: true, hide: true },
    options: [
      ['startup', '登录 Windows 时启动'],
      ['silent', '登录后静默启动'],
      ['hide', '关闭窗口时收至托盘'],
    ],
    profileNames: ['办公', '均衡', '竞技'],
    modeWaiting: false,
    profileInfo: ['1 kHz · 5 ms', '4 kHz · 1 ms', '4 kHz · 即时'],
    tune: [30, 100, 1],
    editing: [false, false, false],
    pending: ['', '', ''],
    palette: ['#fa3c35', '#ffe32a', '#32c769', '#19cde0', '#2855ff', '#9256f5'],
    pets: ['DeepSeek', 'GPT', 'Claude', 'Gemini'],
    effects: [
      '彩虹波浪',
      '旋转光谱',
      '柔光呼吸',
      '繁星闪烁',
      '往返扫描',
      '按键涟漪',
      '光雨下落',
      '全键常亮',
      '自动轮播',
      '关闭',
    ],
    names,
    chain,
    picked: -1,
    lastSource: '按键详情',
    seen: [],
    held: 0,
    previewHeld: 0,
    peakHeld: 0,
    trial: null,
    resumeTest: null,
    pageOverride: -1,
    loading: true,
    failure: '',
  }),
  computed: {
    ...castComputed,
    ...moduleComputed,
    ...mapComputed,
    ...profileComputed,
    pages() {
      return [
        '主菜单',
        '经典灯效',
        '计算器',
        '电脑状态',
        this.d?.modern && !this.d.hasPet && !this.d.hasModules ? '落色拼图' : '像素桌宠',
        '学院院徽',
      ];
    },
    heldCount() {
      return pop(this.held);
    },
    trialLive() {
      return !!this.trial && !['done', 'error'].includes(this.trial.phase);
    },
    trialLabel() {
      const t = this.trial;
      if (!t) return '';
      if (t.phase === 'arm') return '正在准备，请先松开所有键';
      if (t.phase === 'ready') return '现在同时按下一组键，然后松开';
      if (t.phase === 'capture') return '已触发，正在核对…';
      if (t.phase === 'error') return t.error;
      if (t.board !== t.host) return '两端记录不同';
      return t.peak < pop(t.host) ? '两端一致，按下时段未完全重叠' : '两端一致';
    },
    trialDiff() {
      const t = this.trial;
      if (!t || t.phase !== 'done') return '';
      const labels = (bits) => this.names.filter((_, i) => bits & (1 << i)).join('、');
      return (
        [
          t.board & ~t.host ? '仅板端：' + labels(t.board & ~t.host) : '',
          t.host & ~t.board ? '仅窗口：' + labels(t.host & ~t.board) : '',
        ]
          .filter(Boolean)
          .join('；') || '本次触发：' + labels(t.board)
      );
    },
    perf() {
      return this.d?.timing;
    },
    barMax() {
      return Math.max(1, ...(this.perf?.bins || []));
    },
    perfHint() {
      return !this.d
        ? '请连接 R3 小键盘'
        : !this.d.hasPerf
          ? '当前固件不支持计时，需升级到 Panel V3。'
          : !this.perf
            ? '正在读取键盘统计…'
            : this.d.view === 2
              ? '请先退出计算器，计算器按键不发往电脑。'
              : this.perf.mode === 2
                ? '按下即触发，轴体抖动可能导致误触。'
                : '直接按实体键测试，每档保留最近 256 次。';
    },
    cur() {
      return !this.d ? 0 : !this.d.on ? 9 : this.d.demo ? 8 : this.d.fx;
    },
    page() {
      return this.pageOverride >= 0 ? this.pageOverride : (this.d?.view ?? 0);
    },
    available() {
      return this.metrics.slice(0, 3).every((n) => n >= 0);
    },
    time() {
      const m = this.metrics;
      return this.waiting || !m[7]
        ? '--:--:--'
        : '20' + [m[6], m[7], m[8]].map(pad).join('/') + ' ' + m.slice(3, 6).map(pad).join(':');
    },
    syncText() {
      return !this.moduleOn(9)
        ? '请先在软件设置中启用电脑状态'
        : !this.d
          ? '连接 R3 后可同步'
          : !this.available
            ? '等待 Windows 性能计数器'
            : !this.sync
              ? '同步后，在键盘打开「电脑状态」'
              : !this.ack
                ? '等待键盘确认'
                : this.d.modern
                  ? '已回读确认 · 每秒更新一次'
                  : 'V1 已同步 CPU、GPU、内存和时间，曲线与 Wi-Fi 仅在电脑上预览';
    },
    matrix() {
      let v = protocol.keys[this.picked]?.matrix;
      return 'R' + (1 + (v >> 2)) + ' / C' + (1 + (v % 4));
    },
    usage() {
      const u = this.saved[this.picked];
      return u === 0
        ? '禁用'
        : u >= 232
          ? keyName(u)
          : '0x' + toHex(u) + (u !== defaults[this.picked] ? ' · ' + keyName(u) : '');
    },
    keyTitle() {
      return (
        { 0: '数字锁定', 1: '除号', 2: '乘号', 3: '减号', 7: '加号', 14: '回车', 16: '小数点' }[
          this.picked
        ] || '数字 ' + this.names[this.picked]
      );
    },
    specs() {
      let d = this.d,
        t = Math.floor(d?.ms / 1000) || 0;
      return [
        ['连接状态', d ? '已连接' : this.error],
        ['USB VID / PID', '0483 : 5750'],
        ['设备序列号', d?.serial],
        ['主频', d && d.mhz + ' MHz'],
        ['屏幕 SPI', d && (d.spi ? '正常' : '异常')],
        ['背光 DMA', d && (d.rgb ? '正常' : '异常')],
        ['触控校准', d && (d.cal ? '已保存' : d.points + ' / 3')],
        ['Num Lock', d && (d.locks & 1 ? '开启' : '关闭')],
        ['运行时间', d && [Math.floor(t / 3600), Math.floor(t / 60) % 60, t % 60].map(pad).join(':')],
        ['错误计数', d?.errors],
      ].map(([a, b]) => [a, b ?? '—']);
    },
  },
  methods: {
    ...castMethods,
    ...moduleMethods,
    ...mapMethods,
    ...profileMethods,
    send: post,
    care(cmd) {
      if (this.d?.hasPet && this.d.view === 4) post('pet:' + cmd);
    },
    notify(s) {
      this.toast = s;
      clearTimeout(notice);
      notice = setTimeout(() => (this.toast = ''), 2400);
    },
    msText(n, count) {
      return count > 0 ? (n / 1000).toFixed(2) : '—';
    },
    setMode(i) {
      if (this.modeWaiting || !this.perf) return;
      this.modeWaiting = true;
      post('mode:' + i);
    },
    go(t) {
      this.closeProfile();
      this.mapPicker = false;
      this.recording = false;
      if (t !== 'keys' && this.trialLive) this.finishTrial('已离开测试页');
      if (t === 'performance' || this.tab === 'performance')
        post(t === 'performance' ? 'watch:on' : 'watch:off');
      if (t === 'display' && this.castActive) this.castTab = true;
      this.tab = t;
      this.wide = false;
      document.querySelector('aside')?.scrollTo(0, 0);
      this.pageOverride = -1;
      this.cancelPreviews();
      this.view(t === 'keys' || t === 'mapping' ? 'top' : 'angle');
      this.redrawMap();
      this.$nextTick(() => this.paint());
    },
    view(p) {
      this.pose = p;
      this.manual = false;
      model?.focus(this.tab, p);
    },
    expand() {
      this.wide = !this.wide;
      this.$nextTick(() => model?.resize());
    },
    graph(i, fill) {
      const h = this.history[i],
        max = i < 3 ? 100 : Math.max(1, ...this.history[3], ...this.history[4]);
      let path = '',
        start = -1;
      for (let j = 0; j <= h.length; j++) {
        if (j === h.length || h[j] < 0) {
          if (start >= 0 && fill) path += ' V42 H' + start + ' Z';
          start = -1;
          continue;
        }
        const x = (120 * (60 - h.length + j)) / 59,
          y = 41 - (40 * h[j]) / max;
        if (start < 0) {
          start = Math.max(0, x - 0.6);
          path += 'M' + start + ',' + y;
        }
        path += ' L' + x + ',' + y;
      }
      return path;
    },
    percent(i) {
      let n = this.metrics[plots[i]];
      return n < 0 ? '—' : n + '%';
    },
    rateText(n) {
      if (!(n >= 0)) return '—';
      const u = n >= 1e6 ? 2 : n >= 1e3 ? 1 : 0,
        v = n / 1000 ** u;
      return v.toFixed(u && v < 100 ? 1 : 0) + [' K', ' M', ' G'][u] + 'bps';
    },
    swatch(n) {
      return {
        background:
          n === 7
            ? this.palette[this.tune[2] - 1]
            : [
                'linear-gradient(100deg,#ff516a,#ffbd35,#89dc3d,#2bdbc6,#357afa,#a551fb)',
                'conic-gradient(from 60deg,#368aff,#ec54f1,#f9636c,#ffd568,#30d6ac,#368aff)',
                'linear-gradient(90deg,#e2d3ff,#8146ee,#e2d3ff)',
                'radial-gradient(circle at 25% 50%,white 1px,transparent 2px),radial-gradient(circle at 70% 24%,#fff 1px,transparent 2px),#3836a6',
                'linear-gradient(90deg,#23385c,#00e9ff,#23385c)',
                'repeating-radial-gradient(circle,#133b94 0 4px,#69deff 6px 8px)',
                'repeating-linear-gradient(120deg,#04675e 0 6px,#57e2ba 7px 10px)',
                '#ff6558',
                'linear-gradient(90deg,#7753fe,#f15cab,#ffdb41)',
                '#c0c5cc',
              ][n],
      };
    },
    setFx(n) {
      if (!this.d || this.busy || (n < 8 && !this.moduleOn(n))) return;
      this.busy = true;
      post('fx:' + n);
    },
    toggleSync() {
      post(this.sync ? 'sync:off' : 'sync:on');
    },
    updateModel() {
      const d = this.d;
      model?.status(
        d
          ? { ...d, limit: this.tune[0], rate: this.tune[1], color: this.tune[2] }
          : { fx: 7, on: false, speed: 1, limit: 0, origin: 8, color: 1, rate: 100 }
      );
    },
    adjust(k, n) {
      this.editing[k] = true;
      this.tune[k] = n;
      this.updateModel();
    },
    commit(k) {
      this.editing[k] = false;
      if (!this.d?.modern) return;
      const cmd = 'set:' + (k + 1) + ':' + this.tune[k];
      this.pending[k] = cmd;
      post(cmd);
    },
    choose(i) {
      if (this.transmitting) return;
      if (i >= 0 && this.d?.modern) {
        if (this.d.points < 3) {
          this.notify('请先在触屏上完成校准');
          return;
        }
        this.pageOverride = -1;
        post('set:0:' + i);
        return;
      }
      this.pageOverride = i;
      this.paint();
    },
    pop,
    // The V3.1 ripple list contains every accepted pad press, independent of
    // WebView events. Never infer a held state from the age of a ripple.
    startTrial() {
      if (this.trialLive) {
        this.finishTrial('已取消');
        this.trial = null;
        return;
      }
      if (!this.d?.nkro || this.busy) return;
      if (this.held || [1, 2].includes(this.d.view)) {
        this.notify(this.held ? '请先松开所有键' : '请先回到键盘主菜单');
        return;
      }
      const now = performance.now();
      this.trial = {
        serial: this.d.serial,
        restore: this.cur,
        rate: this.d.rate,
        phase: 'arm',
        ack: false,
        board: 0,
        host: 0,
        peak: 0,
        deadline: now + 12000,
        last: now,
        error: '',
      };
      // Selecting the effect intentionally creates a demo wave on 5. Wait for
      // its expiry, and for a fresh empty snapshot, before accepting any keys.
      this.setFx(5);
    },
    finishTrial(error = '', restore = true) {
      if (!this.trialLive) return;
      const t = this.trial;
      t.error = error;
      t.phase = error ? 'error' : 'done';
      if (restore && this.d?.serial === t.serial && t.restore !== 5 && (!t.ack || this.cur === 5))
        post('fx:' + t.restore);
    },
    startStrike() {
      const t = this.trial;
      if (t?.phase === 'ready') {
        t.phase = 'capture';
        t.deadline = performance.now() + 850;
      }
    },
    observeTrial(command) {
      if (!this.trialLive) return;
      const t = this.trial,
        d = this.d,
        now = performance.now();
      if (!d || d.serial !== t.serial) {
        this.finishTrial('连接中断，请重试', false);
        return;
      }
      if (command === 'fx:5') t.ack = true;
      if (!t.ack) {
        if (now > t.deadline) this.finishTrial('灯效未就绪，请重试');
        return;
      }
      if (this.cur !== 5) {
        this.finishTrial('灯效已切换，请重试', false);
        return;
      }
      if (d.rate !== t.rate || d.view === 2 || d.view === 1) {
        this.finishTrial('请回到键盘主菜单后重试');
        return;
      }
      const waves = d.waves;
      if (t.phase === 'arm') {
        if (now > t.deadline) {
          this.finishTrial('请先松开所有键再试');
          return;
        }
        if (!this.held && waves && waves.length === 0) {
          t.phase = 'ready';
          t.last = now;
          t.deadline = now + 20000;
        }
        return;
      }
      if (!waves || now - t.last >= 145000 / t.rate) {
        this.finishTrial('回读间隔过长，请重试');
        return;
      }
      t.last = now;
      if (waves.length) {
        this.startStrike();
        for (let j = 0; j < waves.length; j += 2) t.board |= 1 << this.chain[waves[j]];
      }
      if (now >= t.deadline) this.finishTrial(t.phase === 'ready' ? '未收到按键，请重试' : '');
    },
    describeKey(n, real) {
      if (!real && this.tab === 'mapping') {
        this.selectSource(n);
        return;
      }
      if (!real && !['keys', 'lighting', 'performance'].includes(this.tab)) this.go('keys');
      this.picked = n;
      this.lastSource = real ? '最近按下' : '模型预览';
      if (real && !this.seen.includes(n)) this.seen.push(n);
    },
    syncKeys() {
      model?.setHeld(this.held | this.previewHeld);
    },
    physical(n, down) {
      const bit = 1 << n;
      if (!!(this.held & bit) === down) return;
      this.held = down ? this.held | bit : this.held & ~bit;
      if (down) {
        this.describeKey(n, true);
        this.peakHeld = Math.max(this.peakHeld, this.heldCount);
        this.startStrike();
        if (this.trial?.phase === 'capture') {
          this.trial.host |= bit;
          this.trial.peak = Math.max(this.trial.peak, this.heldCount);
        }
      }
      this.syncKeys();
    },
    previewPointer(id, n) {
      if (n >= 0) previewPointers.set(id, n);
      else if (!previewPointers.delete(id)) return;
      let mask = 0;
      for (const key of previewPointers.values()) mask |= 1 << key;
      this.previewHeld = mask;
      this.syncKeys();
    },
    previewGrid(e, n) {
      if (e.button !== 0) return;
      e.currentTarget.setPointerCapture(e.pointerId);
      this.previewPointer(e.pointerId, n);
      this.describeKey(n, false);
    },
    cancelPreviews() {
      previewPointers.clear();
      this.previewHeld = 0;
      this.syncKeys();
    },
    releaseAll() {
      this.recording = false;
      if (this.trialLive) this.finishTrial('窗口失去焦点，请重试');
      this.held = 0;
      this.cancelPreviews();
      model?.resetKeys();
    },
    clearKeys() {
      if (this.trialLive) this.finishTrial('已取消');
      this.trial = null;
      // Clearing test history never synthesizes a key-up for a held switch.
      this.seen = codes.map((_, i) => i).filter((i) => this.held & (1 << i));
      this.peakHeld = this.heldCount;
      this.picked = -1;
      this.lastSource = '按键详情';
    },
    paint() {
      if (!lcdReady) return;
      const idx = this.page,
        d = this.d,
        remote = d?.modern && this.pageOverride < 0;
      const source =
        this.transmitting && live.cast.image
          ? live.cast.image
          : remote
            ? live.panel.image
            : idx === 3
              ? live.local.image
              : imgs[idx === 1 && d?.fx === 5 ? 'ripple' : files[idx]];
      const rect = (x, y, w, h, c) => {
          ctx.fillStyle = c;
          ctx.fillRect(x, y, w, h);
        },
        text = (str, x, y, c, size = 17) => {
          ctx.fillStyle = c;
          ctx.textAlign = 'center';
          ctx.textBaseline = 'middle';
          ctx.font = 'bold ' + size + 'px Microsoft YaHei, sans-serif';
          ctx.fillText(str, x, y);
        };
      const navy = '#101c3a',
        gold = '#ffe32a',
        cream = '#fff6dd';
      if (source) ctx.drawImage(source, 0, 0);
      else {
        rect(0, 0, 240, 320, cream);
        text('等待屏幕数据', 120, 160, navy);
      }
      if (!this.transmitting && !remote && idx === 1 && d) {
        const palette = this.palette;
        rect(56, 45, 126, 44, cream);
        text(this.effects[d.fx], 119, 65, navy, 16);
        for (let j = 0; j < 8; j++) rect(62 + 15 * j, 83, 11, 4, j === d.fx ? '#2252f4' : '#cfcfcf');
        if (d.fx === 5) {
          for (let j = 0; j < 17; j++) {
            const k = this.chain[j],
              row = [0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 3, 3, 3, 3, 4, 4][k],
              col = [0, 1, 2, 3, 0, 1, 2, 3, 0, 1, 2, 0, 1, 2, 3, 0, 2][k],
              x = 8 + 57 * col,
              y = 99 + 32 * row,
              w = k === 15 ? 107 : 50,
              h = k === 7 || k === 14 ? 58 : 26;
            rect(x + 2, y + 2, w - 4, h - 4, j === d.origin ? gold : 'white');
            text(this.names[k], x + w / 2, y + h / 2, navy, 15);
          }
        }
        if (d.fx !== 5) {
          for (let j = 0; j < 8; j++) rect(9 + j * 28, 101, 25, 10, palette[(j + d.fx) % 6]);
          for (let j = 0; j < 3; j++)
            for (let r = 0; r < 2; r++) {
              let x = 53 + 60 * j,
                y = 124 + 51 * r;
              rect(
                x + 2,
                y + 2,
                51,
                32,
                j === (r ? [2, 12, 30].indexOf(d.limit) : d.speed) ? gold : 'white'
              );
              text(
                (r ? ['微光', '柔光', '明亮'] : ['慢速', '中速', '快速'])[j],
                x + 27,
                y + 18,
                navy,
                15
              );
            }
          for (let j = 0; j < 6; j++) {
            rect(10 + 38 * j, 224, 28, 28, palette[j]);
            if (j + 1 === d.color) text('✓', 24 + 38 * j, 237, navy);
          }
        }
        rect(10, 272, 64, 35, 'white');
        text(d.on ? '关灯' : '开灯', 42, 290, navy);
        rect(87, 272, 64, 35, palette[d.color - 1] || gold);
        text('换色', 119, 290, d.color >= 5 ? 'white' : navy);
        if (d.demo) {
          rect(164, 272, 64, 35, gold);
          text('轮播', 196, 290, navy);
        }
      }
      const castCtx = this.$refs.castCanvas?.getContext('2d');
      if (castCtx && live.cast.image) {
        // 面板和 3D 模型维持物理朝向；右侧预览转回桌面朝向，方便阅读。
        castCtx.save();
        if (this.castSetup.landscape) {
          castCtx.translate(0, 240);
          castCtx.rotate(-Math.PI / 2);
        }
        castCtx.drawImage(live.cast.image, 0, 0);
        castCtx.restore();
      }
      model?.paint(lcd);
      this.$refs.mini?.getContext('2d').drawImage(lcd, 0, 0);
    },
    // Keep a session bookmark in the tray process rather than retaining WebGL
    // or writing key test data to disk. Never resume held keys or an active test.
    rememberView() {
      this.releaseAll();
      post(
        'bookmark:' +
          JSON.stringify({
            tab: this.tab,
            castTab: this.castTab,
            pose: this.pose,
            wide: this.wide,
            serial: this.d?.serial,
            seen: this.seen,
            peak: this.peakHeld,
            map: this.snapshotDraft(),
            trial: this.trial?.phase === 'done' ? this.trial : null,
          })
      );
    },
    restoreView(bookmark) {
      const v = JSON.parse(bookmark.slice(9));
      if (!(v.tab in this.tabs) && v.tab !== 'settings') return;
      this.castTab = !!v.castTab;
      this.go(v.tab);
      this.wide = !!v.wide;
      if (['top', 'angle', 'explode', 'lcd'].includes(v.pose)) this.view(v.pose);
      this.restoreMap = v.map;
      this.resumeTest = v;
    },
    receive({ data: a }) {
      // 投屏事件与 HID 快照走不同通道；不能让某帧覆盖设备状态或清空按键。
      if (a?.cast) {
        this.castUpdate(a.cast);
        if (!this.castActive) updateImage(live.cast, null, this.paint);
        this.$nextTick(this.paint);
        return;
      }
      if (a?.castWindows) {
        this.castWindows = a.castWindows;
        this.windowToken = '';
        if (!a.castWindows.length) this.castMessage = '没有可用窗口，请打开应用后刷新。';
        return;
      }
      if (typeof a === 'string' && a.startsWith('cast-frame:')) {
        if (this.castActive)
          updateImage(live.cast, a.slice(11), this.paint).finally(() => post('cast:next'));
        return;
      }
      if (a?.park) {
        this.rememberView();
        return;
      }
      if (typeof a === 'string') {
        if (a.startsWith('bookmark:')) this.restoreView(a);
        return;
      }
      if (this.resumeTest) {
        const v = this.resumeTest;
        this.resumeTest = null;
        if (a.device?.serial === v.serial) {
          this.seen = v.seen;
          this.peakHeld = v.peak;
          this.trial = v.trial;
        }
      }
      const before = this.sync,
        prev = this.d,
        d = a.device;
      this.d = d;
      this.sync = a.sync;
      this.waiting = false;
      this.metrics = a.metrics;
      this.settings = a.settings;
      this.error = a.error || '未检测到 R3';
      this.ack = !!d?.confirmed;
      this.receiveModules(d, prev, a);
      this.observeTrial(a.command);
      if (prev?.serial !== d?.serial || prev?.modern !== d?.modern) {
        if (prev) {
          this.releaseAll();
          if (d) this.clearKeys();
        }
        this.pageOverride = -1;
        this.pending = ['', '', ''];
        this.editing = [false, false, false];
      }
      this.updateBindings(d, prev, a);
      if (!before && this.sync) this.notify('同步已开启');
      if (before && !this.sync && d) this.notify('同步已停止');
      if (!d) this.modeWaiting = false;
      if (a.command?.startsWith('mode:')) {
        this.modeWaiting = false;
        const i = +a.command.slice(5);
        this.notify(
          !d
            ? '设备已断开'
            : a.modeBusy
              ? '请松开所有按键后重试'
              : i === 3
                ? '本档记录已清空'
                : d.timing?.mode === i
                  ? '已切换为' + this.profileNames[i] + '模式'
                  : '切换未确认'
        );
      }
      if (a.request >= 0 || !d) {
        this.busy = false;
        if (a.request >= 0)
          this.notify(
            d && this.cur === a.request ? '键盘已切换 · ' + this.effects[a.request] : '切换未确认'
          );
      }
      if (d) {
        [d.limit, d.rate, d.color].forEach((n, k) => {
          if (this.pending[k] === a.command) this.pending[k] = '';
          if (
            !this.editing[k] &&
            !this.pending[k] &&
            (d.modern ||
              !prev ||
              prev.serial !== d.serial ||
              [prev.limit, prev.rate, prev.color][k] !== n)
          )
            this.tune[k] = n;
        });
      }
      if (a.history) this.history = plots.map((i) => a.history.map((row) => row[i]));
      const pageChanged =
        prev?.view !== d?.view || prev?.serial !== d?.serial || prev?.modern !== d?.modern;
      if (pageChanged) updateImage(live.panel, null, this.paint);
      if (a.panelChanged !== false) updateImage(live.panel, d?.modern ? a.screen : null, this.paint);
      if (a.localChanged !== false) updateImage(live.local, a.localImage, this.paint);
      this.updateModel();
      if (pageChanged || !d?.modern || this.pageOverride >= 0 || (a.panelChanged && !a.screen))
        this.paint();
    },
  },
  async mounted() {
    bridge?.addEventListener('message', (e) => this.receive(e));
    post('ready');
    // Only handle foreground WebView events. Keyup must work even if a modifier
    // changed, or if focus moved between controls after the corresponding keydown.
    window.addEventListener(
      'keydown',
      (e) => {
        if (this.profileDialog || this.captureKey(e)) return;
        if (e.target instanceof HTMLInputElement) return;
        if (e.code === 'Escape' && this.wide) this.expand();
        if (this.d?.remapped) return;
        const n = codes.indexOf(e.code);
        if (n < 0) return;
        if (n !== 0 && !e.ctrlKey && !e.altKey && !e.metaKey) e.preventDefault();
        // Idempotence is per key. A repeated event cannot suppress a different switch.
        this.physical(n, true);
      },
      true
    );
    window.addEventListener(
      'keyup',
      (e) => {
        if (this.d?.remapped) return;
        const n = codes.indexOf(e.code);
        if (n >= 0) this.physical(n, false);
      },
      true
    );
    for (const type of ['pointerup', 'pointercancel', 'lostpointercapture']) {
      window.addEventListener(type, (e: PointerEvent) => this.previewPointer(e.pointerId, -1), true);
    }
    window.addEventListener('blur', this.releaseAll);
    window.addEventListener('pagehide', this.releaseAll);
    document.addEventListener('visibilitychange', () => {
      if (document.hidden) this.releaseAll();
    });
    (window as any).previewTab = (t) => {
      if (t === 'exploded') {
        this.go('overview');
        this.view('explode');
      } else if (t === 'cast') {
        this.go('display');
        this.showCast(true);
      } else if (t === 'monitor') {
        this.showCast(false);
        this.go('display');
        this.pageOverride = 3;
        this.view('lcd');
        this.paint();
      } else this.go(t);
      return [
        this.tab,
        this.failure,
        document.body.clientWidth,
        document.body.clientHeight,
        document.querySelector('.pane')?.scrollHeight,
      ];
    };
    try {
      await load;
      lcdReady = true;
      this.paint();
      attachModel(
        await (window as any).R3Model(
          document.querySelector('#twin'),
          (n) => this.describeKey(n, false),
          () => this.go('display'),
          () => (this.manual = true),
          this.previewPointer
        )
      );
      this.syncKeys();
      this.loading = false;
      this.view(this.pose);
      this.redrawMap();
      this.updateModel();
      this.paint();
    } catch (e) {
      this.failure = '模型载入失败，请检查 WebGL 和本地资源';
      post('log:' + String(e.stack || e));
    }
  },
});
app.component('ico', icons);
app.mount('#app');
