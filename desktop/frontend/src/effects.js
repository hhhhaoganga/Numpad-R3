function hash(n) {
  n ^= n >>> 16;
  n = Math.imul(n, 0x7feb352d);
  n ^= n >>> 15;
  n = Math.imul(n, 0x846ca68b);
  return (n ^ (n >>> 16)) >>> 0;
}
const smooth = (q) => {
  q = Math.max(0, Math.min(q, 1));
  return q * q * (3 - 2 * q);
};
// 渲染器只计算相位和包络；不写 USB 或改动键盘配置。ID 与固件注册表一致。
window.R3Effects = [
  function wave({ x, y, di, base, t, now, rate, keys, waves }) {
    let hue = base,
      level = 1;
    hue += -t / 5 + 76 * x + 18 * y;
    return { hue, level };
  },
  function wheel({ x, y, di, base, t, now, rate, keys, waves }) {
    let hue = base,
      level = 1;
    let dx = x - 3,
      dy = y - 4,
      q = (192 * Math.abs(dy)) / (Math.abs(dx) + Math.abs(dy) || 1);
    if (dx < 0) q = 384 - q;
    if (dy < 0) q = 768 - q;
    hue += q + t / 5;
    return { hue, level };
  },
  function breath({ x, y, di, base, t, now, rate, keys, waves }) {
    let hue = base,
      level = 1;
    level = smooth(1 - Math.abs((t % 3200) - 1600) / 1600);
    return { hue, level };
  },
  function stars({ x, y, di, base, t, now, rate, keys, waves }) {
    let hue = base,
      level = 1;
    let f = t + (hash(di + 27) % 2900);
    level = smooth(1 - Math.abs((f % 2900) - 1400) / 1090);
    hue += hash(Math.floor(f / 2900) + 137 * di) % 768;
    return { hue, level };
  },
  function scan({ x, y, di, base, t, now, rate, keys, waves }) {
    let hue = base,
      level = 1;
    level = smooth(1 - Math.abs(x * 16 - Math.abs(((t / 17) % 240) - 120) + 12) / 47);
    hue += 6 * y;
    return { hue, level };
  },
  function ripple({ x, y, di, base, t, now, rate, keys, waves }) {
    let hue = base,
      level = 1;
    let weight = 0,
      radius = 0,
      unlit = 1;
    for (const w of waves) {
      const o = keys[w.key],
        r = Math.floor(8 * Math.hypot(x - (o.c * 2 + o.u - 1), y - (o.r * 2 + o.v - 1))),
        env = smooth(1 - Math.abs(Math.floor(((now - w.born) * rate) / 15) - r) / 24);
      unlit *= 1 - env;
      weight += env;
      radius += env * r;
    }
    level = 1 - unlit;
    hue = base + (weight ? (5 * radius) / weight : 0);
    return { hue, level };
  },
  function rain({ x, y, di, base, t, now, rate, keys, waves }) {
    let hue = base,
      level = 1;
    let u = ((t / (10 + (x % 3)) + (hash(x + 8) % 244)) % 244) - 28 - y * 16;
    level = smooth(1 - Math.abs(u) / (u < 0 ? 18 : 90));
    hue += u * 2;
    return { hue, level };
  },
  function solid({ base }) {
    return { hue: base, level: 1 };
  },
];
