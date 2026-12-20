import { defaults } from '../../../shared/generated/protocol';
import { byID } from './keycodes';
// Local templates and the keyboard's verified Flash image are deliberately separate.
// Never send USB commands when opening, editing, renaming or selecting a template.
type LayoutProfile = { id: number; name: string; keys: number[] | null };
const profileKey = 'numpad.r3.keymaps.v1';
const profileBackup = profileKey + '.backup';
const defaultProfile: LayoutProfile = { id: 0, name: '默认配置', keys: defaults };
const liveProfile = -1; // current keyboard layout has no matching local template
const equalLayout = (a: number[] | null, b: number[]) =>
  !!a && a.length === 17 && a.every((x, i) => x === b[i]);
const validLayout = (a: any) => Array.isArray(a) && a.length === 17 && a.every((n) => byID.has(n));
function validName(s: any) {
  return (
    typeof s === 'string' &&
    s.trim() === s &&
    s.length > 0 &&
    s.length <= 20 &&
    !/[\u0000-\u001f\u007f]/.test(s) &&
    !['默认配置', '当前键盘'].includes(s)
  );
}
function profileList(raw: string | null): LayoutProfile[] | null {
  if (!raw) return null;
  try {
    const { version, items } = JSON.parse(raw);
    if (version !== 1 || !Array.isArray(items)) return null;
    const ids = new Set(),
      names = new Set();
    for (const p of items) {
      if (
        !p ||
        !Number.isSafeInteger(p.id) ||
        p.id < 1 ||
        ids.has(p.id) ||
        !validName(p.name) ||
        names.has(p.name.toLowerCase()) ||
        !(p.keys === null || validLayout(p.keys))
      )
        return null;
      ids.add(p.id);
      names.add(p.name.toLowerCase());
    }
    return items;
  } catch {
    return null;
  }
}
function loadProfiles() {
  const seed = [1, 2, 3].map((id) => ({ id, name: '配置 ' + id, keys: null }));
  try {
    const raw = localStorage.getItem(profileKey),
      items = profileList(raw);
    if (items) return { profiles: items, libraryWarning: '' };
    const backup = localStorage.getItem(profileBackup),
      prior = profileList(backup);
    if (prior) return { profiles: prior, libraryWarning: '已从本机备份恢复配置' };
    if (raw !== null || backup !== null)
      return { profiles: seed, libraryWarning: '配置文件异常，已暂停保存' };
    return { profiles: seed, libraryWarning: '' };
  } catch {
    return { profiles: seed, libraryWarning: '本机存储不可用，不能保存配置' };
  }
}
const profileState = () => ({
  ...loadProfiles(),
  profileId: 0,
  profileDialog: '',
  profileTarget: 0,
  profileName: '',
  profileBaseDefault: false,
  profileError: '',
  profileSwitch: null as number | null,
  retainedDraft: null as any,
});
const profileComputed = {
  selectedProfile() {
    return this.profiles.find((p) => p.id === this.profileId);
  },
  targetProfile() {
    return this.profiles.find((p) => p.id === this.profileTarget);
  },
  boardProfile() {
    if (equalLayout(defaults, this.saved)) return defaultProfile;
    return (
      this.profiles.find((p) => equalLayout(p.keys, this.saved)) || {
        id: liveProfile,
        name: '当前键盘',
        keys: this.saved,
      }
    );
  },
  previewBase() {
    return this.profileId === liveProfile ? this.saved : this.selectedProfile?.keys || defaults;
  },
  profileDirty() {
    return !equalLayout(this.previewBase, this.draft);
  },
  profileTabs() {
    const slots = this.profiles.slice(0, 3);
    if (this.selectedProfile && !slots.includes(this.selectedProfile)) slots[2] = this.selectedProfile;
    return [defaultProfile, ...slots];
  },
  profileDialogTitle() {
    return {
      manage: '管理配置',
      create: '新建配置',
      save: '保存配置',
      rename: '重命名配置',
      delete: '删除配置',
      switch: '切换配置',
    }[this.profileDialog];
  },
  profileNameError() {
    const name = this.profileName.trim();
    if (!name) return '请输入配置名称';
    if (!validName(name)) return '请使用其他名称（最多 20 个字符）';
    if (
      this.profiles.some(
        (p) =>
          p.name.toLowerCase() === name.toLowerCase() &&
          !(this.profileDialog === 'rename' && p.id === this.profileTarget)
      )
    )
      return '已有同名配置';
    return '';
  },
};
const profileMethods = {
  profileSummary(p) {
    if (!p.keys) return '空配置';
    const count = p.keys.filter((x, i) => x !== defaults[i]).length;
    return count ? count + ' 个改键' : '原始键位';
  },
  nextName() {
    let i = 1;
    while (this.profiles.some((p) => p.name === '配置 ' + i)) i++;
    return '配置 ' + i;
  },
  openProfile(mode: string, id?: number) {
    if (this.writing) return;
    this.recording = false;
    this.mapPicker = false;
    this.profileError = '';
    this.toast = '';
    if (!this.profileDialog) this.profileSwitch = null;
    if (mode === 'save' && !this.profiles.length) mode = 'create';
    if (mode === 'save')
      id =
        this.selectedProfile?.id ?? this.profiles.find((p) => p.keys === null)?.id ?? this.profiles[0].id;
    this.profileTarget = id || 0;
    this.profileName =
      mode === 'rename' ? this.targetProfile.name : mode === 'create' ? this.nextName() : '';
    this.profileBaseDefault = false;
    this.profileDialog = mode;
    this.$nextTick(() => {
      const dialog = this.$refs.profileBox;
      if (!dialog || !this.profileDialog) return;
      if (!dialog.open) dialog.showModal();
      if (this.$refs.profileInput) {
        this.$refs.profileInput.focus();
        this.$refs.profileInput.select();
      } else if (this.$refs.profileList)
        this.$refs.profileList.querySelector('[aria-pressed=true]')?.scrollIntoView({ block: 'nearest' });
    });
  },
  closeProfile() {
    if (this.$refs.profileBox?.open) this.$refs.profileBox.close();
    this.profileDialog = '';
    this.profileError = '';
    this.profileSwitch = null;
  },
  // Only a change to the active draft may be discarded. Stored configurations are never edited in place.
  chooseProfile(id: number) {
    if (this.writing) return;
    if (this.profileId === id && this.profileDirty && id > 0) {
      this.closeProfile();
      return;
    }
    if (this.profileDirty) {
      this.openProfile('switch', id);
      this.profileSwitch = id;
      return;
    }
    this.loadProfile(id);
  },
  loadProfile(id: number) {
    const p = this.profiles.find((row) => row.id === id);
    if (id > 0 && !p) return;
    this.closeProfile();
    this.profileId = id;
    this.draft = (id === liveProfile ? this.saved : p?.keys || defaults).slice();
    this.selectSource(this.source);
  },
  undoProfile() {
    if (this.writing) return;
    this.loadProfile(this.profileDirty ? this.profileId : this.boardProfile.id);
  },
  persistProfiles(items: LayoutProfile[]) {
    try {
      const raw = JSON.stringify({ version: 1, items });
      if (!profileList(raw)) throw Error('invalid local profile data');
      const current = localStorage.getItem(profileKey);
      if (current !== null && profileList(current)) localStorage.setItem(profileBackup, current);
      else if (
        (current !== null || localStorage.getItem(profileBackup) !== null) &&
        !profileList(localStorage.getItem(profileBackup))
      ) {
        this.profileError = '配置库损坏，已保留原文件，未覆盖。';
        return false;
      }
      localStorage.setItem(profileKey, raw);
      if (localStorage.getItem(profileKey) !== raw) throw Error('local readback failed');
      this.profiles = items;
      this.libraryWarning = '';
      return true;
    } catch {
      this.profileError = '本机保存失败，键盘和草稿未改动。';
      return false;
    }
  },
  commitProfile() {
    if (this.writing) return;
    const mode = this.profileDialog,
      p = this.targetProfile,
      name = this.profileName.trim(),
      after = this.profileSwitch;
    if ((mode === 'create' || mode === 'rename') && this.profileNameError) return;
    let items = this.profiles.slice(),
      id = this.profileTarget;
    if (mode === 'create') {
      id = items.reduce((max, row) => Math.max(max, row.id), 0) + 1;
      items.push({ id, name, keys: (this.profileBaseDefault ? defaults : this.draft).slice() });
    } else if (!p || p.id <= 0) return;
    else if (mode === 'delete') items = items.filter((row) => row.id !== id);
    else if (mode === 'rename') items = items.map((row) => (row.id === id ? { ...row, name } : row));
    else if (mode === 'save')
      items = items.map((row) => (row.id === id ? { ...row, keys: this.draft.slice() } : row));
    else return;
    if (!this.persistProfiles(items)) return;
    this.closeProfile();
    this.mapMessage = '';
    if (mode === 'delete') {
      // Deleting the selected template must not erase its draft or undo a device write.
      if (this.profileId === id) this.profileId = this.boardProfile.id;
      this.notify('已删除本机配置');
      return;
    }
    if (mode === 'rename') {
      this.notify('已重命名');
      return;
    }
    this.loadProfile(after ?? id);
    this.notify('已保存到本机 · ' + this.profiles.find((row) => row.id === id).name);
  },
  snapshotDraft() {
    if (this.writing) return null;
    return {
      serial: this.mapSerial,
      version: this.mapVersion,
      source: this.source,
      values: this.draft.slice(),
      profile: this.profileId,
    };
  },
  resumeDraft(m) {
    if (!m || m.serial !== this.mapSerial || m.version !== this.mapVersion || !validLayout(m.values))
      return false;
    this.profileId =
      m.profile === liveProfile || m.profile === 0 || this.profiles.some((p) => p.id === m.profile)
        ? m.profile
        : this.boardProfile.id;
    this.draft = m.values.slice();
    this.source = Number.isInteger(m.source) && m.source >= 0 && m.source < 17 ? m.source : 4;
    return true;
  },
};

export { profileState, profileMethods, profileComputed, equalLayout };
