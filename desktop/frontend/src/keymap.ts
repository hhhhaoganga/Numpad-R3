import { defaults } from '../../../shared/generated/protocol';
import { categoryNames, choices, byID, popular, keyName, legend, toHex } from './keycodes';
import { post, model, pop } from './bridge';
import { equalLayout } from './profiles';
const mapState = () => ({
  defaults: defaults.slice(),
  saved: defaults.slice(),
  draft: defaults.slice(),
  source: 4,
  category: 0,
  categories: categoryNames,
  mapPicker: false,
  mapSearch: '',
  recording: false,
  writing: false,
  mapVersion: 0,
  mapMessage: '',
  mapProblem: false,
  mapSerial: '',
  mapWatch: null,
  restoreMap: null,
});
const mapComputed = {
  changed() {
    return this.draft.filter((u, i) => u !== this.saved[i]).length;
  },
  assigned() {
    return this.draft.filter((u, i) => u !== defaults[i]).length;
  },
  mapReady() {
    return !!this.d?.hasMap && this.d.keyMap?.length === 17 && this.mapSerial === this.d.serial;
  },
  mapChoices() {
    const s = this.mapSearch.trim().toLowerCase();
    if (s)
      return choices.filter(
        (k) =>
          k.label.toLowerCase().includes(s) ||
          k.code.toLowerCase().includes(s) ||
          '0x' + toHex(k.id).toLowerCase() === s
      );
    return this.category
      ? choices.filter((c) => c.group === this.category)
      : popular.map((id) => byID.get(id));
  },
};
const mapMethods = {
  keyName,
  legend,
  selectSource(i) {
    if (this.writing) return;
    this.source = i;
    this.mapPicker = false;
    this.recording = false;
    this.mapMessage = '';
    this.redrawMap();
  },
  pickOutput(id) {
    if (this.writing || !byID.has(id)) return;
    this.draft[this.source] = id;
    this.selectSource(this.source);
  },
  togglePicker() {
    this.recording = false;
    this.mapPicker = !this.mapPicker;
    this.mapSearch = '';
    this.category = 0;
    if (this.mapPicker)
      this.$nextTick(() => {
        this.$refs.searchKey?.focus({ preventScroll: true });
      });
  },
  captureKey(e: KeyboardEvent) {
    if (!this.recording || this.tab !== 'mapping') return false;
    e.preventDefault();
    e.stopImmediatePropagation();
    if (e.repeat) return true;
    const entry = choices.find((k) => k.code && k.code === e.code);
    if (entry) this.pickOutput(entry.id);
    else this.notify('未识别此按键，请从列表选择');
    return true;
  },
  redrawMap() {
    const edit = this.tab === 'mapping',
      list = edit ? this.draft : this.d?.view === 2 ? defaults : this.saved;
    model?.bindings?.(
      list.map((u, i) => (u === defaults[i] ? '' : legend(u))),
      edit ? this.source : -1
    );
  },
  writeKeys() {
    if (this.profileDialog || !this.mapReady || this.writing || !this.changed) return;
    if (this.d.mapHeld || this.held) {
      this.mapMessage = '请先松开所有按键';
      this.mapProblem = true;
      return;
    }
    this.writing = true;
    this.mapPicker = false;
    this.recording = false;
    this.mapProblem = false;
    this.mapMessage = '';
    post('map:' + this.mapVersion + ':' + this.draft.map(toHex).join(''));
    clearTimeout(this.mapWatch);
    this.mapWatch = setTimeout(() => {
      if (this.writing) {
        this.writing = false;
        this.mapProblem = true;
        this.mapMessage = '未收到确认，请重新连接以核对键位';
      }
    }, 4500);
  },
  updateBindings(d, prev, a) {
    const fresh = d?.serial !== prev?.serial || d?.hasMap !== prev?.hasMap;
    const ack = a.command?.startsWith('map:');
    if (fresh) {
      this.closeProfile();
      if (prev?.hasMap && this.mapSerial && !this.writing) this.retainedDraft = this.snapshotDraft();
    }
    if (ack || fresh) {
      clearTimeout(this.mapWatch);
      this.writing = false;
      this.recording = false;
      this.mapPicker = false;
      this.mapMessage = '';
    }
    if (!d?.hasMap || d.keyMap?.length !== 17) {
      if (fresh || this.restoreMap) {
        this.saved = defaults.slice();
        this.mapSerial = '';
        this.mapVersion = 0;
        if (this.restoreMap?.serial) this.retainedDraft = this.restoreMap;
        if (!this.resumeDraft(this.restoreMap)) {
          this.draft = defaults.slice();
          this.profileId = 0;
        }
        this.restoreMap = null;
        this.redrawMap();
      }
      if (ack) this.notify('未确认写入，重连后请核对键位');
      return;
    }
    const updated = fresh || this.mapVersion !== d.mapVersion || ack;
    if (updated) {
      const pending = this.changed || this.profileDirty || !!this.profileDialog;
      this.saved = d.keyMap.slice();
      this.mapSerial = d.serial;
      this.mapVersion = d.mapVersion;
      if (fresh) {
        const localPreview = !prev?.hasMap && this.selectedProfile;
        if (
          !localPreview &&
          !this.resumeDraft(this.restoreMap) &&
          !this.resumeDraft(this.retainedDraft)
        ) {
          this.profileId = this.boardProfile.id;
          this.draft = this.saved.slice();
        }
        this.restoreMap = this.retainedDraft = null;
      } else if ((ack && a.mapResult === 0) || (!ack && !pending)) {
        if (!equalLayout(this.selectedProfile?.keys, this.saved)) this.profileId = this.boardProfile.id;
        this.draft = this.saved.slice();
      }
      if (ack) {
        this.mapProblem = a.mapResult !== 0;
        this.mapMessage =
          {
            0: '已写入键盘，回读一致',
            2: '请松开所有按键后再写入',
            3: '键码无效，请重新选择',
            4: '写入未通过校验，请检查键位',
            5: '键盘配置已变化，请核对后重试',
          }[a.mapResult] || '写入未确认';
        if (!this.mapProblem) {
          this.releaseAll();
          this.clearKeys();
        }
      } else if (!fresh && pending) {
        this.mapProblem = true;
        this.mapMessage = '键盘配置已变化，请核对后再写入';
      }
    }
    if (updated || d.view !== prev?.view) this.redrawMap();
    if (d.remapped && document.hasFocus() && !document.hidden) {
      // Recent taps are a union, not a chord. Only the scanner observed their overlap.
      const held = d.mapHeld || 0,
        down = (d.mapPressed || 0) | (held & ~this.held);
      this.held = held;
      this.peakHeld = Math.max(this.peakHeld, pop(held), d.mapPeak || 0);
      for (let i = 0; i < 17; i++) if (down & (1 << i)) this.describeKey(i, true);
      if (down & ~held) model?.setHeld(held | down | this.previewHeld);
      this.syncKeys();
    }
  },
};

export { mapState, mapComputed, mapMethods };
