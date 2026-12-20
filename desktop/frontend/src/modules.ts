import { post } from './bridge';
type ModuleDevice = {
  serial: string;
  hasModules: boolean;
  moduleMask: number;
  availableMask: number;
  moduleVersion: number;
};
export const moduleState = () => ({ moduleDraft: 0, moduleBusy: false, moduleNote: '' });
export const moduleComputed = {
  moduleGroups() {
    return [
      { title: '灯效', offset: 0, names: this.effects.slice(0, 8) },
      { title: '小程序', offset: 8, names: this.pages.slice(2) },
    ];
  },
  moduleDirty() {
    return this.d?.hasModules && this.moduleDraft !== this.d.moduleMask;
  },
};
export const moduleMethods = {
  moduleOn(bit: number) {
    return !this.d?.hasModules || !!(this.d.moduleMask & (1 << bit));
  },
  editModule(bit: number) {
    if (this.moduleBusy || !this.d?.hasModules || !(this.d.availableMask & (1 << bit))) return;
    const next = this.moduleDraft ^ (1 << bit);
    if (!(next & 255)) {
      this.moduleNote = '至少保留一种灯效。关闭背光请使用灯光开关。';
      return;
    }
    this.moduleDraft = next;
    this.moduleNote = '';
  },
  applyModules() {
    if (!this.moduleDirty || this.moduleBusy || !(this.moduleDraft & 255)) return;
    this.moduleBusy = true;
    this.moduleNote = '正在写入…';
    post(`modules:${this.d.moduleVersion}:${this.moduleDraft}`);
  },
  receiveModules(
    d: ModuleDevice | null,
    prev: ModuleDevice | null,
    a: { command?: string; moduleResult?: number }
  ) {
    if (!d?.hasModules) {
      this.moduleBusy = false;
      this.moduleNote = '';
      return;
    }
    if (!prev?.hasModules || prev.serial !== d.serial) {
      this.moduleDraft = d.moduleMask;
      this.moduleBusy = false;
      this.moduleNote = '';
      return;
    }
    if (a.command?.startsWith('modules:')) {
      this.moduleBusy = false;
      const code = a.moduleResult;
      this.moduleNote =
        code === 0
          ? '已写入键盘，回读一致'
          : code === 2
            ? '请松开所有按键后重试'
            : code === 5
              ? '配置有变化，已重新读取'
              : '写入未确认，请重新读取设备';
      if (code === 0 || code === 5) this.moduleDraft = d.moduleMask;
    } else if (prev.moduleMask !== d.moduleMask) {
      this.moduleDraft = d.moduleMask;
      this.moduleNote = '已从键盘更新';
    }
  },
};
