import { bridge, post } from './bridge';

type Kind = 'extend' | 'window' | 'clock';
type Options = {
  kind: Kind;
  landscape: boolean;
  crop: boolean;
  slot: number;
  hz: number;
  quality: number;
};
type CastStatus = {
  phase: 'idle' | 'starting' | 'live' | 'stopping';
  options: (Options & { send: boolean }) | null;
  progress?: string;
  location?: string;
  error?: string;
  rates?: { fps: number; kib: number; regions: number };
  offline?: boolean;
};
type Source = { token: string; title: string };
const key = 'numpad.r3.display.v1';
const rates = [5, 10, 15, 20, 30];
const defaults: Options = { kind: 'extend', landscape: false, crop: false, slot: 0, hz: 30, quality: 1 };
// 不存标题、窗口令牌、图像或运行状态。普通启动与开机自启都不会触发采集。
function preferences(): Options {
  try {
    const saved = JSON.parse(localStorage.getItem(key) || 'null');
    if (
      saved &&
      ['extend', 'window', 'clock'].includes(saved.kind) &&
      rates.includes(saved.hz) &&
      [0, 1, 2].includes(saved.quality) &&
      [0, 1, 2].includes(saved.slot)
    ) {
      return {
        kind: saved.kind,
        landscape: saved.landscape === true,
        crop: saved.crop === true,
        slot: saved.slot,
        hz: saved.hz,
        quality: saved.quality,
      };
    }
  } catch {
    /* 本地存储不可用时仍允许投屏。 */
  }
  return { ...defaults };
}
export const castState = () => ({
  castTab: false,
  cast: { phase: 'idle', options: null } as CastStatus,
  castForm: preferences(),
  castWindows: [] as Source[],
  windowToken: '',
  castBusy: false,
  castMessage: '',
  castRates: rates,
  castSources: { extend: '扩展屏', window: '指定窗口', clock: '像素时钟' },
  qualities: ['游戏流畅', '画质均衡', '原色保真'],
});
export const castComputed = {
  castActive() {
    return this.cast.phase !== 'idle';
  },
  transmitting() {
    return !!this.cast.options?.send;
  },
  castLocked() {
    return this.castBusy || this.castActive;
  },
  castSetup() {
    return this.cast.options || this.castForm;
  },
  castKind() {
    return this.castSetup.kind;
  },
  castDisabled() {
    return !bridge || this.cast.offline;
  },
  castResolutions() {
    return this.castSetup.landscape
      ? ['320 × 240', '640 × 480', '800 × 600']
      : ['240 × 320', '480 × 640', '720 × 960'];
  },
  castStatus() {
    if (this.cast.phase === 'stopping') return '正在停止';
    if (this.cast.phase === 'starting' || this.castBusy) return '正在启动';
    if (this.castActive) return this.transmitting ? '投屏中' : '本地预览';
    return '未启动';
  },
  castBlock() {
    if (this.castDisabled) return '离线模式下无法启动投屏。';
    if (!this.d) return '请连接 R3 小键盘。';
    if (!this.d.castFirmware) return '此固件没有投屏接口，请升级到投屏版固件。';
    if (this.d.points !== 3) return '请先在键盘上完成触控校准。';
    if (this.d.view === 2) return '请先退出计算器。';
    return '';
  },
  castHint() {
    if (this.cast.phase === 'stopping')
      return this.castKind === 'extend' ? '正在移除临时显示器…' : '正在释放画面来源…';
    if (this.cast.phase === 'starting') return this.cast.progress || '正在等待首帧确认…';
    if (this.castActive) {
      if (!this.transmitting) return '仅在此处预览，未发送到键盘。速率为编码估算值。';
      if (this.castKind === 'extend')
        return '选中窗口，按 Win + Shift + ← / → 移到小屏。静止时不重复发帧。';
      return '收至托盘后继续投屏。轻触键盘屏幕也可停止。';
    }
    return this.castKind === 'extend'
      ? '创建独立的 Windows 桌面。每次启动需管理员确认，首次会下载虚拟显示驱动。'
      : this.castKind === 'window'
        ? '仅采集选中的窗口。请保持窗口打开，不要最小化。'
        : '使用电脑时间生成画面，无需安装显示驱动。';
  },
};
export const castMethods = {
  showCast(open: boolean) {
    this.castTab = open;
    if (open) this.pageOverride = -1;
    document.querySelector('aside')?.scrollTo(0, 0);
    this.$nextTick(() => this.paint());
  },
  saveCast() {
    try {
      localStorage.setItem(key, JSON.stringify(this.castForm));
    } catch {
      /* 只影响下次启动的默认值。 */
    }
  },
  selectCast(kind: Kind) {
    if (this.castLocked) return;
    this.castMessage = '';
    this.castForm.kind = kind;
    this.saveCast();
    if (kind === 'window') this.listWindows();
  },
  listWindows() {
    if (this.castLocked || this.castDisabled) return;
    this.windowToken = '';
    this.castWindows = [];
    this.castMessage = '';
    post('cast:windows');
  },
  selectQuality(i: number) {
    if (this.castKind === 'clock' || this.cast.phase === 'stopping' || this.castBusy) return;
    this.castForm.quality = i;
    this.saveCast();
    if (this.castActive) post('cast:quality:' + i);
  },
  startCast(send: boolean) {
    const f = this.castForm;
    if (
      this.castLocked ||
      this.castDisabled ||
      (send ? this.castBlock : f.kind === 'extend') ||
      (f.kind === 'window' && !this.windowToken)
    )
      return;
    this.castBusy = true;
    this.castMessage = '';
    this.saveCast();
    post(
      [
        'cast',
        send ? 'start' : 'preview',
        f.kind,
        +f.landscape,
        f.slot,
        +f.crop,
        f.hz,
        f.quality,
        f.kind === 'window' ? this.windowToken : '-',
      ].join(':')
    );
  },
  castUpdate(status: CastStatus) {
    this.castBusy = false;
    this.cast = status;
    this.castMessage = status.error || '';
  },
};
