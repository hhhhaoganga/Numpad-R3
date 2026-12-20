// Studio uses top-view order. Codes E8..EF select the firmware's consumer bits.
import { protocol } from '../../../shared/generated/protocol';

const categoryNames = [
  '常用',
  '字母',
  '数字',
  '功能键',
  '导航',
  '修饰键',
  '符号',
  '小键盘',
  '媒体',
  '扩展',
];
const choices: { id: number; label: string; legend: string; group: number; code: string }[] = [];
function key(id: number, label: string, group: number, code = '', legend = label) {
  choices.push({ id, label, legend, group, code });
}
function series(start: number, labels: string, group: number, codes = '') {
  const keys = codes.split(' ');
  labels.split('|').forEach((label, i) => key(start + i, label, group, keys[i] || ''));
}
for (let i = 0; i < 26; i++) {
  const c = String.fromCharCode(65 + i);
  key(4 + i, c, 1, 'Key' + c);
}
for (let i = 0; i < 10; i++) key(30 + i, String((i + 1) % 10), 2, 'Digit' + ((i + 1) % 10));
series(40, 'Enter|Esc|退格|Tab|空格', 0, 'Enter Escape Backspace Tab Space');
series(
  45,
  "-|=|[|]|\\|非美式 #|;|'|`|,|.|/",
  6,
  'Minus Equal BracketLeft BracketRight Backslash IntlHash Semicolon Quote Backquote Comma Period Slash'
);
key(57, 'Caps Lock', 0, 'CapsLock', 'Caps');
for (let i = 1; i <= 24; i++) key(i <= 12 ? 57 + i : 91 + i, 'F' + i, 3, 'F' + i);
series(
  70,
  '截屏|Scroll Lock|Pause|Insert|Home|PgUp|Delete|End|PgDn|→|←|↓|↑',
  4,
  'PrintScreen ScrollLock Pause Insert Home PageUp Delete End PageDown ArrowRight ArrowLeft ArrowDown ArrowUp'
);
series(
  83,
  'Num Lock|小键盘 /|小键盘 *|小键盘 −|小键盘 +|小键盘 ↵|小键盘 1|小键盘 2|小键盘 3|小键盘 4|小键盘 5|小键盘 6|小键盘 7|小键盘 8|小键盘 9|小键盘 0|小键盘 .',
  7,
  'NumLock NumpadDivide NumpadMultiply NumpadSubtract NumpadAdd NumpadEnter Numpad1 Numpad2 Numpad3 Numpad4 Numpad5 Numpad6 Numpad7 Numpad8 Numpad9 Numpad0 NumpadDecimal'
);
key(100, '非美式 \\', 6, 'IntlBackslash');
key(101, '菜单', 0, 'ContextMenu');
key(102, '电源', 9, 'Power');
key(103, '小键盘 =', 7, 'NumpadEqual');
series(
  116,
  '执行|帮助|菜单键|选择|停止|重做|撤销|剪切|复制|粘贴|查找|静音键|音量 + 键|音量 − 键|锁定大写|锁定数字|锁定滚动|小键盘 ,|AS/400 =',
  9,
  'Execute Help Menu Select Stop Again Undo Cut Copy Paste Find Mute VolumeUp VolumeDown LockCaps LockNum LockScroll NumpadComma'
);
for (let i = 0; i < 9; i++) {
  key(135 + i, 'Intl ' + (i + 1), 9, ['IntlRo', 'KanaMode', 'IntlYen', 'Convert', 'NonConvert'][i]);
  key(144 + i, 'Lang ' + (i + 1), 9, 'Lang' + (i + 1));
}
series(153, 'Alt Erase|SysReq|Cancel|Clear|Prior|Return|分隔符|Out|Oper|再清除|CrSel|ExSel', 9);
series(
  176,
  '00|000|千位分隔|小数分隔|货币单位|货币分位|小键盘 (|小键盘 )|小键盘 {|小键盘 }|小键 Tab|小键退格|小键 A|小键 B|小键 C|小键 D|小键 E|小键 F|XOR|^|%|<|>|&|&&|竖线|双竖线|:|#|小键空格|@|!|内存存入|内存读取|内存清空|内存加|内存减|内存乘|内存除|正负号|清除|清除输入|二进制|八进制|十进制|十六进制',
  9
);
series(
  224,
  '左 Ctrl|左 Shift|左 Alt|左 Win|右 Ctrl|右 Shift|右 Alt|右 Win',
  5,
  'ControlLeft ShiftLeft AltLeft MetaLeft ControlRight ShiftRight AltRight MetaRight'
);
protocol.media.forEach((item, i) => key(protocol.mediaBase + i, item.label, 8, item.code));
key(0, '禁用', 0, '', '—');
const byID = new Map(choices.map((item) => [item.id, item]));
const popular = [41, 42, 43, 44, 40, 76, 74, 77, 80, 82, 81, 79, 224, 225, 226, 227, 57, 101, 236, 0];
const keyName = (n: number) => byID.get(n)?.label ?? '—';
const legend = (n: number) =>
  keyName(n)
    .replace('小键盘 ', 'N')
    .replace('播放 / 暂停', '播放')
    .replace('Scroll Lock', 'ScrLk')
    .replace('Caps Lock', 'Caps')
    .replace('Num Lock', 'Num')
    .replace('禁用', '—');
const toHex = (n: number) => n.toString(16).padStart(2, '0').toUpperCase();
export { categoryNames, choices, byID, popular, keyName, legend, toHex };
