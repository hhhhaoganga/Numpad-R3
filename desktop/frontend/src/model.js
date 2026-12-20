'use strict';
window.R3Model = async function (canvas, onKey, onScreen, onMove, onPreview) {
  const renderer = new THREE.WebGLRenderer({
    canvas,
    alpha: true,
    antialias: true,
    powerPreference: 'low-power',
  });
  renderer.outputColorSpace = THREE.SRGBColorSpace;
  renderer.shadowMap.enabled = true;
  renderer.shadowMap.type = THREE.PCFShadowMap;
  const scene = new THREE.Scene(),
    camera = new THREE.PerspectiveCamera(30, 1, 0.05, 90);
  camera.up.set(0, 0, 1);
  camera.position.set(1.7, -6.1, 9.2);

  const controls = new OrbitControls(camera, canvas);
  controls.target.set(0, 0, 0.09);
  controls.enablePan = false;
  controls.enableDamping = false;
  controls.minPolarAngle = 0.0001;
  controls.maxPolarAngle = Math.PI - 0.035;
  controls.minDistance = 2.5;
  controls.maxDistance = 48;
  controls.rotateSpeed = 0.65;
  controls.autoRotateSpeed = 0.8;
  const ambient = new THREE.HemisphereLight(0xfffaf1, 0xb0bbd5, 1.46);
  ambient.position.set(0, 0, 10);
  scene.add(ambient);
  const light = new THREE.DirectionalLight(0xfff9f3, 2.04);
  light.position.set(-3.6, 3.3, 10);
  light.castShadow = true;
  light.shadow.mapSize.set(1024, 1024);
  Object.assign(light.shadow.camera, { left: -5, right: 5, bottom: -5, top: 5, near: 0.1, far: 24 });
  light.shadow.camera.updateProjectionMatrix();
  light.shadow.bias = -0.00022;
  light.shadow.normalBias = 0.009;
  scene.add(light);
  const fill = new THREE.DirectionalLight(0xe4eeff, 0.55);
  fill.position.set(4, -7, 4);
  scene.add(fill);
  // Draw a single hard cel shadow on a flat blue field; no luminous floor or case outline.
  const shadow = new THREE.Mesh(
    new THREE.PlaneGeometry(100, 100),
    new THREE.ShadowMaterial({ color: 0x1a1a2e, opacity: 0.19 })
  );
  shadow.position.z = -0.478;
  shadow.receiveShadow = true;
  scene.add(shadow);
  const body = new THREE.Group();
  scene.add(body);
  const std = (color, roughness = 0.72) => new THREE.MeshStandardMaterial({ color, roughness });
  const shape = (w, h, r) => {
    const x = w / 2,
      y = h / 2,
      s = new THREE.Shape();
    s.moveTo(-x + r, -y);
    s.lineTo(x - r, -y);
    s.quadraticCurveTo(x, -y, x, -y + r);
    s.lineTo(x, y - r);
    s.quadraticCurveTo(x, y, x - r, y);
    s.lineTo(-x + r, y);
    s.quadraticCurveTo(-x, y, -x, y - r);
    s.lineTo(-x, -y + r);
    s.quadraticCurveTo(-x, -y, -x + r, -y);
    return s;
  };
  const mm = (value) => value / 19.05;
  const F = await (await fetch('parts.json')).json();
  const PCB_TOP = mm(-5),
    deckZ = 0;
  const extension = mm(99.6 - 2 * 46.727);
  const headerFit = { x: 0, y: mm((F.headers.J1.y + F.headers.J2.y) / 2), z: mm(3.47) };
  const usb = { x: mm(-39.15), y: mm(94.1 - 46.727), cz: mm(8.4 - 15 - 1.5) };
  const tilt = THREE.MathUtils.degToRad(4.5);
  body.rotation.x = tilt;
  body.updateMatrixWorld(true);
  // The desktop stays horizontal while the board, key axes and module headers tilt together.
  shadow.position.z = -mm(15 * Math.cos(tilt) + 46.727 * Math.sin(tilt) + 0.23 + 0.035);
  function perimeter(w, h, r, dy = 0, dx = 0) {
    const a = shape(w, h, r).getPoints(12);
    a.pop();
    return a.map((v) => new THREE.Vector2(v.x + dx, v.y + dy));
  }
  const shell = new THREE.Group(),
    plate = new THREE.Group(),
    pcbLayer = new THREE.Group(),
    switchLayer = new THREE.Group(),
    capsLayer = new THREE.Group();
  shell.name = 'R3 · 单窗底托';
  plate.name = 'R3 · 包围式上盖与定位板';
  pcbLayer.name = 'R3 · PCB 与焊接器件';
  body.add(shell, plate, pcbLayer, switchLayer, capsLayer);
  const packed = await fetch('parts.bin');
  let meshBytes = await new Response(
    packed.body.pipeThrough(new DecompressionStream('gzip'))
  ).arrayBuffer();
  const loader = new THREE.TextureLoader();
  async function boardMap(side) {
    const map = await loader.loadAsync('data:image/png;base64,' + F.art[side]);
    delete F.art[side];
    map.colorSpace = THREE.SRGBColorSpace;
    map.anisotropy = Math.min(8, renderer.capabilities.getMaxAnisotropy());
    return map;
  }
  const frontMap = await boardMap('F');
  const rearMask = new THREE.MeshStandardMaterial({
    color: 0x1a403c,
    roughness: 0.82,
    flatShading: true,
  });
  function makeBoardMaterials(g, idx, positions) {
    const uv = new Float32Array((positions.length / 3) * 2);
    for (let i = 0; i < positions.length / 3; i++) {
      uv[2 * i] = (positions[3 * i] * 19.05 + 39) / 78;
      uv[2 * i + 1] = (positions[3 * i + 1] * 19.05 + 46.727) / 99.6;
    }
    g.setAttribute('uv', new THREE.BufferAttribute(uv, 2));
    // Group faces in two linear passes; no temporary JS array per triangle.
    const top = mm(-5),
      bottom = mm(-6.6),
      sides = new Uint8Array(positions.length / 3);
    for (let i = 0; i < sides.length; i++) {
      const z = positions[3 * i + 2];
      sides[i] = Math.abs(z - top) < 1e-4 ? 0 : Math.abs(z - bottom) < 1e-4 ? 1 : 2;
    }
    const counts = [0, 0, 0],
      faces = new Uint8Array(idx.length / 3);
    for (let i = 0; i < idx.length; i += 3) {
      const a = sides[idx[i]],
        side = a === sides[idx[i + 1]] && a === sides[idx[i + 2]] ? a : 2;
      faces[i / 3] = side;
      counts[side] += 3;
    }
    const reordered = new idx.constructor(idx.length),
      next = [0, counts[0], counts[0] + counts[1]];
    counts.forEach((n, i) => g.addGroup(next[i], n, i));
    for (let i = 0; i < idx.length; i += 3) {
      const side = faces[i / 3],
        dest = next[side];
      next[side] += 3;
      reordered[dest] = idx[i];
      reordered[dest + 1] = idx[i + 1];
      reordered[dest + 2] = idx[i + 2];
    }
    g.setIndex(new THREE.BufferAttribute(reordered, 1));
    return [
      new THREE.MeshStandardMaterial({ map: frontMap, roughness: 0.82, flatShading: true }),
      rearMask,
      std(0x53765b),
    ];
  }
  // Subtle ambient shading on the actual CAD inset faces (mm), not a line overlay.
  function shadeRebate(geometry, role) {
    const flat = geometry.toNonIndexed(),
      a = flat.attributes.position,
      c = new Float32Array(a.count * 3);
    for (let i = 0; i < a.count; i += 3) {
      const recessed = [0, 1, 2].every(
        (j) => Math.abs(Math.abs(a.getX(i + j) * 19.05) - F.caseSpec.sideRebateX) < 0.016
      );
      const ztop = Math.max(...[0, 1, 2].map((j) => a.getZ(i + j) * 19.05 + 15));
      const shade = recessed ? (role === 'deck' && ztop < 5.84 ? 0.54 : 0.69) : 1;
      c.fill(shade, i * 3, (i + 3) * 3);
    }
    flat.setAttribute('color', new THREE.BufferAttribute(c, 3));
    return flat;
  }
  // The detailed solder-side CAD is invisible in a normal top view. Keep
  // only packed data until the user rotates toward it or explodes the assembly.
  const rearParts = new THREE.Group();
  pcbLayer.add(rearParts);
  const deferred = [];
  function buildPart([role, col, n, count, offset, ib], rear = false) {
    const mid = offset + 6 * n,
      raw = new Int16Array(meshBytes, offset, n * 3);
    const pos = new Float32Array(n * 3);
    for (let i = 0; i < raw.length; i++) pos[i] = mm(raw[i] / 400);
    const indexBytes = meshBytes.slice(mid, mid + count * ib);
    const ix = ib === 2 ? new Uint16Array(indexBytes) : new Uint32Array(indexBytes);
    let g = new THREE.BufferGeometry();
    g.setAttribute('position', new THREE.BufferAttribute(pos, 3));
    g.setIndex(new THREE.BufferAttribute(ix, 1));
    if (role === 'base' || role === 'deck') g = shadeRebate(g, role);
    let mat =
      role === 'pcb'
        ? makeBoardMaterials(g, ix, pos)
        : new THREE.MeshStandardMaterial({
            color: parseInt(col, 16),
            roughness: role === 'electronic' ? 0.55 : 0.75,
          });
    if (role === 'deck')
      mat = new THREE.MeshStandardMaterial({
        color: 0xffffff,
        vertexColors: true,
        roughness: 0.56,
        flatShading: true,
        emissive: 0x202129,
      });
    if (role === 'base') {
      // Milky resin: move toward a denser white at grazing angles. Add fine
      // object-space grain instead of an outline, and render back faces first.
      mat = new THREE.MeshPhysicalMaterial({
        color: 0xd8e4ec,
        vertexColors: true,
        roughness: 0.86,
        metalness: 0,
        ior: 1.47,
        clearcoat: 0.07,
        clearcoatRoughness: 0.77,
        transparent: true,
        opacity: 0.55,
        side: THREE.DoubleSide,
        flatShading: true,
        depthWrite: false,
      });
      mat.onBeforeCompile = (shader) => {
        shader.vertexShader =
          'varying vec3 resinPos;\n' +
          shader.vertexShader.replace(
            '#include <begin_vertex>',
            '#include <begin_vertex>\nresinPos=position;'
          );
        shader.fragmentShader =
          'varying vec3 resinPos;\n' +
          shader.fragmentShader.replace(
            '#include <opaque_fragment>',
            `
        float rim=pow(1.-abs(dot(normalize(vViewPosition),normal)),2.);
        float noise=fract(sin(dot(floor(resinPos*144.),vec3(2.492,13.897,91.654)))*42156.331)-.5;
        outgoingLight=mix(outgoingLight,vec3(.87,.92,1.),.20+.44*rim)+noise*.052;
        diffuseColor.a=clamp(.48+.37*rim+.07*noise,.38,.91);
        #include <opaque_fragment>`
          );
      };
    }
    g.computeVertexNormals();
    g.computeBoundingSphere();
    const mesh = new THREE.Mesh(g, mat);
    mesh.name = role;
    mesh.castShadow = mesh.receiveShadow = true;
    (role === 'base' ? shell : role === 'deck' ? plate : rear ? rearParts : pcbLayer).add(mesh);
  }
  for (const spec of F.groups) {
    const [role, , n, , offset] = spec;
    if (role === 'electronic') {
      // Leave both headers and the projecting USB receptacle in every view.
      const xyz = new Int16Array(meshBytes, offset, n * 3);
      let internal = true;
      for (let i = 0; i < xyz.length; i += 3) {
        if (xyz[i + 2] > -5 * 400 || xyz[i] < -39 * 400) {
          internal = false;
          break;
        }
      }
      if (internal) {
        deferred.push(spec);
        continue;
      }
    }
    buildPart(spec);
  }
  let rearBuilt = false;
  function updateRear() {
    const show =
      spread > 0 ||
      pose === 'explode' ||
      camera.position.z - controls.target.z < 0.45 * camera.position.distanceTo(controls.target);
    if (show && !rearBuilt) {
      rearBuilt = true;
      for (const spec of deferred) buildPart(spec, true);
      meshBytes = null;
      boardMap('B')
        .then((map) => {
          rearMask.color.setHex(0xffffff);
          rearMask.map = map;
          rearMask.needsUpdate = true;
          dirty = true;
        })
        .catch((e) => console.warn('PCB back artwork:', e));
    }
    if (rearParts.visible !== show) {
      rearParts.visible = show;
      renderer.shadowMap.needsUpdate = true;
    }
  }

  function instances(geo, mat, points, parent) {
    const out = new THREE.InstancedMesh(geo, mat, points.length),
      m = new THREE.Matrix4();
    points.forEach(([x, y, z], i) => {
      m.makeTranslation(x, y, z);
      out.setMatrixAt(i, m);
    });
    out.castShadow = out.receiveShadow = true;
    parent.add(out);
    return out;
  }

  function switchGeometry(w, h, z0, z1, r) {
    const g = new THREE.ExtrudeGeometry(shape(w, h, r), {
      depth: z1 - z0,
      bevelEnabled: true,
      bevelSize: mm(0.3),
      bevelThickness: mm(0.24),
      bevelSegments: 1,
      curveSegments: 3,
    });
    g.translate(0, 0, z0);
    return g;
  }
  // The photo has 17 key moulds occupying 20 switch positions. 2U keys are single moulds.
  const definitions = window.R3Layout.definitions;

  const keys = definitions.map(([a, b, c, r, u = 1, v = 1], i) => ({
    a,
    b,
    c,
    r,
    u,
    v,
    i,
    x: mm(F.switches[a][0]),
    y: mm(F.switches[a][1]),
  }));
  // The 17 luminous dies and their soldered packages all use the PCB coordinate system.
  // The plate and switches have no emissive material. Only a close, assembled skirt
  // receives a soft reflected tint based on the actual per-key source location.
  const uniforms = { uLevel: { value: 0.85 }, uPCBOffset: { value: 0 } },
    leds = new THREE.Group();
  leds.name = 'PCB · 17 × 2020 RGB LED';
  pcbLayer.add(leds);
  const ledLocations = F.leds.map(([x, y]) => new THREE.Vector3(mm(x), mm(y), PCB_TOP));
  const housing = new THREE.BoxGeometry(mm(2.0), mm(2.0), mm(0.56)),
    ceramic = std(0xe0dcca),
    solder = std(0xa2aaa9, 0.29),
    dieGeo = new THREE.BoxGeometry(mm(1.62), mm(1.62), mm(0.18));
  instances(
    housing,
    ceramic,
    ledLocations.map((p) => [p.x, p.y, p.z + mm(0.28)]),
    leds
  );
  const terminals = [];
  for (const p of ledLocations)
    for (const x of [-0.98, 0.98])
      for (const y of [-0.53, 0.53]) terminals.push([p.x + mm(x), p.y + mm(y), p.z + mm(0.13)]);
  instances(new THREE.BoxGeometry(mm(0.37), mm(0.5), mm(0.23)), solder, terminals, leds);
  const ledColors = keys.map(() => new THREE.Color()),
    ledMats = [];
  ledLocations.forEach((p, i) => {
    const m = new THREE.MeshStandardMaterial({ color: 0xf0eee2, emissive: 0xffffff, roughness: 0.45 });
    const lens = new THREE.Mesh(dieGeo, m);
    lens.position.copy(p);
    lens.position.z += mm(0.65);
    leds.add(lens);
    ledMats.push(m);
  });

  function capBounce(key) {
    const mat = std(0xb3b3a8);
    const xyz = ledLocations[key.i].clone();
    xyz.z += mm(0.75);
    mat.onBeforeCompile = (s) => {
      Object.assign(s.uniforms, uniforms, {
        ledPos: { value: xyz },
        ledColor: { value: ledColors[key.i] },
      });
      s.vertexShader =
        'varying vec3 objectWorld;\n' +
        s.vertexShader.replace(
          '#include <begin_vertex>',
          '#include <begin_vertex>\nobjectWorld=(modelMatrix*vec4(position,1.0)).xyz;'
        );
      s.fragmentShader =
        'uniform float uLevel,uPCBOffset;uniform vec3 ledPos,ledColor;varying vec3 objectWorld;\n' +
        s.fragmentShader.replace(
          '#include <opaque_fragment>',
          `vec3 localPoint=vec3(objectWorld.x,${Math.cos(tilt).toFixed(9)}*objectWorld.y+${Math.sin(tilt).toFixed(9)}*objectWorld.z,-${Math.sin(tilt).toFixed(9)}*objectWorld.y+${Math.cos(tilt).toFixed(9)}*objectWorld.z);vec3 gap=localPoint-ledPos-vec3(0.,0.,uPCBOffset);float response=exp(-dot(gap.xy,gap.xy)*.98)*(1.-smoothstep(.29,.64,abs(gap.z)));outgoingLight+=1.12*uLevel*response*ledColor;\n#include <opaque_fragment>`
        );
    };
    mat.customProgramCacheKey = () => 'underlit-keycap-v2';
    return mat;
  }
  // Both rows are identified from the actual pad numbers and nets in the R3 board.
  function panelLegend() {
    const w = 62,
      h = 2.65,
      res = 44,
      c = document.createElement('canvas');
    c.width = Math.ceil(w * res);
    c.height = Math.ceil(h * res);
    const t = c.getContext('2d', { willReadFrequently: true });
    t.scale(res, res);
    t.textAlign = 'center';
    t.textBaseline = 'middle';
    t.fillStyle = '#29303b';
    const names = {
      '+3.3V': '3V3',
      TFT_CS: 'CS',
      TFT_RESET: 'RES',
      TFT_DC: 'DC',
      TFT_SDI: 'SDI',
      TFT_SCK: 'SCK',
      TFT_SDO: 'SDO',
      USART1_RX: 'RX',
      USART1_TX: 'TX',
      SWDIO: 'DIO',
      SWCLK: 'CLK',
    };
    for (const [j, y] of [
      ['J2', 0.7],
      ['J1', 1.94],
    ]) {
      t.font = 'bold 1.20px Arial';
      t.fillText(j, 2.3, y);
      for (const p of F.headers[j].pins) {
        t.font = 'bold .90px Arial';
        t.fillText(names[p.net] || p.net, p.x + w / 2, y, 2.37);
      }
    }
    const map = new THREE.CanvasTexture(c);
    map.colorSpace = THREE.SRGBColorSpace;
    map.anisotropy = Math.min(12, renderer.capabilities.getMaxAnisotropy());
    const ink = new THREE.Mesh(
      new THREE.PlaneGeometry(mm(w), mm(h)),
      new THREE.MeshBasicMaterial({ map, transparent: true, depthWrite: false })
    );
    ink.position.set(0, mm(101.18 - 46.727), mm(0.024));
    plate.add(ink);
  }
  panelLegend();

  // A switch per actual key (one for each 2U cap as well). These are custom optical-guide
  // MX-footprint visual models, not optical switches or manufacturer-supplied CAD.
  const switchParts = [];
  const swMaterial = {
    base: std(0x26313b),
    glass: new THREE.MeshPhysicalMaterial({
      color: 0xb9e6eb,
      transparent: true,
      opacity: 0.47,
      depthWrite: false,
      roughness: 0.18,
      clearcoat: 0.8,
    }),
    rim: std(0x87babe, 0.38),
    stem: std(0x42b8a1, 0.44),
    guide: new THREE.MeshPhysicalMaterial({
      color: 0xd8f6fa,
      transparent: true,
      opacity: 0.72,
      depthWrite: false,
      roughness: 0.19,
      clearcoat: 0.8,
    }),
    contact: std(0xc8a35d, 0.35),
    spring: std(0x99acb8, 0.37),
  };
  const inMM = (x, y, z) => new THREE.Vector3(mm(x), mm(y), mm(z));
  function addSwitchPart(geo, mat, x = 0, y = 0, z = 0, act = false) {
    switchParts.push({ geo, mat, dx: mm(x), dy: mm(y), dz: mm(z), act });
  }
  const block = (x, y, z) => new THREE.BoxGeometry(mm(x), mm(y), mm(z));
  function windowedBase(w, z0, z1, r) {
    const outline = shape(mm(w), mm(w), mm(r)),
      h = new THREE.Path();
    h.moveTo(mm(-2.65), mm(3.7));
    h.lineTo(mm(-2.65), mm(6.28));
    h.lineTo(mm(2.65), mm(6.28));
    h.lineTo(mm(2.65), mm(3.7));
    h.closePath();
    outline.holes.push(h);
    const g = new THREE.ExtrudeGeometry(outline, {
      depth: mm(z1 - z0),
      bevelEnabled: false,
      curveSegments: 5,
    });
    g.translate(0, 0, mm(z0));
    return g;
  }
  addSwitchPart(windowedBase(13.18, 0.02, 2.4, 0.85), swMaterial.base);
  addSwitchPart(windowedBase(14.25, 2.3, 2.86, 0.82), swMaterial.rim);
  // A hollow tapered clear lid leaves an opening around the travelling slider.
  function clearLid() {
    const pos = [],
      idx = [],
      profiles = [
        [13.52, 2.68, 1.1],
        [13.15, 3.28, 1.0],
        [11.55, 5.52, 0.94],
        [10.9, 5.96, 0.9],
        [7.95, 5.96, 0.61],
        [7.95, 3.1, 0.61],
      ];
    let prev = null;
    for (const [w, z, r] of profiles) {
      const pts = perimeter(mm(w), mm(w), mm(r));
      const ring = pts.map((p) => {
        const n = pos.length / 3;
        pos.push(p.x, p.y, mm(z));
        return n;
      });
      if (prev)
        for (let i = 0; i < ring.length; i++) {
          const j = (i + 1) % ring.length;
          idx.push(prev[i], prev[j], ring[j], prev[i], ring[j], ring[i]);
        }
      prev = ring;
    }
    const g = new THREE.BufferGeometry();
    g.setIndex(idx);
    g.setAttribute('position', new THREE.Float32BufferAttribute(pos, 3));
    g.computeVertexNormals();
    return g;
  }
  addSwitchPart(clearLid(), swMaterial.glass);
  addSwitchPart(
    switchGeometry(mm(6.8), mm(6.8), mm(4.1), mm(6.32), mm(0.7)),
    swMaterial.stem,
    0,
    0,
    0,
    true
  );
  const cross = new THREE.Shape(),
    crossPts = [
      [-0.57, -2.0],
      [0.57, -2.0],
      [0.57, -0.57],
      [2, -0.57],
      [2, 0.57],
      [0.57, 0.57],
      [0.57, 2],
      [-0.57, 2],
      [-0.57, 0.57],
      [-2, 0.57],
      [-2, -0.57],
      [-0.57, -0.57],
    ];
  crossPts.forEach(([x, y], i) => cross[i ? 'lineTo' : 'moveTo'](mm(x), mm(y)));
  cross.closePath();
  const cg = new THREE.ExtrudeGeometry(cross, {
    depth: mm(3.3),
    bevelEnabled: true,
    bevelSize: mm(0.06),
    bevelThickness: mm(0.06),
    bevelSegments: 1,
  });
  addSwitchPart(cg, swMaterial.stem, 0, 0, 6.24, true);
  addSwitchPart(block(5.85, 1.6, 3.53), swMaterial.guide, 0, 4.85, 3.78);
  addSwitchPart(
    switchGeometry(mm(6.0), mm(2.0), mm(5.34), mm(5.73), mm(0.46)),
    swMaterial.guide,
    0,
    4.95
  );
  for (const x of [-1, 1]) {
    addSwitchPart(block(0.7, 3.6, 1.7), swMaterial.rim, x * 6.42, -0.45, 3.65);
  }
  const coil = [];
  for (let i = 0; i <= 50; i++) {
    const t = (i / 50) * Math.PI * 7;
    coil.push(inMM(2.15 * Math.cos(t), 2.15 * Math.sin(t), 2.45 + (i / 50) * 2.1));
  }
  addSwitchPart(
    new THREE.TubeGeometry(new THREE.CatmullRomCurve3(coil), 50, mm(0.18), 5, false),
    swMaterial.spring
  );
  addSwitchPart(block(0.35, 0.85, 2.75), swMaterial.contact, -3.81, -2.54, -1.25);
  addSwitchPart(block(0.35, 0.85, 2.75), swMaterial.contact, 2.54, -5.08, -1.25);
  const axisPeg = new THREE.CylinderGeometry(mm(1.73), mm(1.6), mm(2.7), 14).rotateX(Math.PI / 2);
  addSwitchPart(axisPeg, swMaterial.base, 0, 0, -1.28);
  function switchMatrix(k, part, press = 0) {
    const angle = k.v > 1 ? Math.PI / 2 : 0,
      co = Math.cos(angle),
      si = Math.sin(angle),
      m = new THREE.Matrix4().makeRotationZ(angle);
    return m.setPosition(
      k.x + co * part.dx - si * part.dy,
      k.y + si * part.dx + co * part.dy,
      PCB_TOP + part.dz + press
    );
  }
  for (const part of switchParts) {
    const m = new THREE.InstancedMesh(part.geo, part.mat, keys.length);
    part.mesh = m;
    m.castShadow = part.mat !== swMaterial.glass;
    m.receiveShadow = true;
    keys.forEach((k, i) => m.setMatrixAt(i, switchMatrix(k, part)));
    switchLayer.add(m);
  }
  // The cap is a loft between independent skirt, shoulder and lip profiles, not an extruded box.
  // Only a fixed amount of plastic is inset on each side, even on the 2U caps.
  function capGeometry(k) {
    const bw = k.u - 0.037,
      bh = k.v - 0.047,
      tw = bw - 0.238,
      th = bh - 0.27;
    const H = [0.515, 0.474, 0.448, 0.448, 0.464][k.r],
      lean = [0.094, 0.079, 0.061, 0.042, 0.03][k.r],
      tilt = [0.047, 0.024, -0.003, -0.024, -0.04][k.r];
    const pos = [],
      uv = [],
      idx = [];
    const add = (x, y, z, u = 0.5, v = 0.5) => {
      pos.push(x, y, z);
      uv.push(u, v);
      return pos.length / 3 - 1;
    };
    function axis(len) {
      const r = 0.079 / (len / 2),
        v = [];
      for (let i = 0; i < 5; i++) v.push(-1 + (r * i) / 5);
      for (let i = 0; i <= 20; i++) v.push(-1 + r + ((2 - 2 * r) * i) / 20);
      for (let i = 1; i <= 5; i++) v.push(1 - r + (r * i) / 5);
      return v;
    }
    const U = axis(tw),
      V = axis(th),
      nx = U.length,
      ny = V.length,
      loop = [];
    for (let x = 0; x < nx; x++) loop.push([x, 0]);
    for (let y = 1; y < ny; y++) loop.push([nx - 1, y]);
    for (let x = nx - 2; x >= 0; x--) loop.push([x, ny - 1]);
    for (let y = ny - 2; y > 0; y--) loop.push([0, y]);
    function corner(u, v, w, h, r) {
      let x = (u * w) / 2,
        y = (v * h) / 2;
      const dx = Math.abs(x) - w / 2 + r,
        dy = Math.abs(y) - h / 2 + r;
      if (dx > 0 && dy > 0) {
        x = Math.sign(x) * (w / 2 - r + dx * Math.sqrt(1 - 0.5 * (dy / r) ** 2));
        y = Math.sign(y) * (h / 2 - r + dy * Math.sqrt(1 - 0.5 * (dx / r) ** 2));
      }
      return [x, y];
    }
    function dish(x, y) {
      return (
        H + tilt * (y / (th / 2)) - 0.037 * (1 - (x / (tw / 2)) ** 2) - 0.009 * (1 - (y / (th / 2)) ** 2)
      );
    }
    const profiles = [
      [bw - 0.036, bh - 0.036, 0.032, 0, 0],
      [bw - 0.005, bh - 0.004, 0.047, 0.016, 0],
      [bw, bh, 0.051, 0.041, 0],
      [bw - 0.008, bh - 0.01, 0.052, 0.073, 0.008],
      [tw + 0.056, th + 0.055, 0.074, H - 0.057, lean * 0.87],
      [tw + 0.03, th + 0.027, 0.078, H - 0.022, lean * 0.97],
      [tw + 0.012, th + 0.012, 0.08, H - 0.008, lean],
      [tw, th, 0.079, H, lean],
    ];
    const rings = [];
    profiles.forEach(([w, h, r, z, offset], ri) => {
      const ring = [];
      for (const [i, j] of loop) {
        const [x, y] = corner(U[i], V[j], w, h, r);
        const influence = ri < 4 ? 0 : [0.82, 0.96, 1, 1][ri - 4];
        ring.push(add(x, y + offset, z + influence * (dish((x * tw) / w, (y * th) / h) - H)));
      }
      rings.push(ring);
    });
    function join(a, b) {
      for (let i = 0; i < a.length; i++) {
        const j = (i + 1) % a.length;
        idx.push(a[i], a[j], b[j], a[i], b[j], b[i]);
      }
    }
    for (let i = 1; i < rings.length; i++) join(rings[i - 1], rings[i]);
    // Hollow underside of a moulded keycap: rim, inner skirt and underside of the roof.
    const inner = rings[0].map((i) => add(pos[3 * i] * 0.89, pos[3 * i + 1] * 0.89, 0));
    const roof = inner.map((i) => add(pos[3 * i] * 0.8, pos[3 * i + 1] * 0.8 + lean * 0.8, H - 0.115));
    for (let i = 0; i < loop.length; i++) {
      const j = (i + 1) % loop.length;
      idx.push(
        rings[0][i],
        inner[j],
        rings[0][j],
        rings[0][i],
        inner[i],
        inner[j],
        inner[i],
        roof[j],
        inner[j],
        inner[i],
        roof[i],
        roof[j]
      );
    }
    const bottom = add(0, lean * 0.8, H - 0.115);
    for (let i = 0; i < loop.length; i++) idx.push(bottom, roof[(i + 1) % loop.length], roof[i]);
    const sideCount = idx.length,
      grid = [];
    for (let j = 0; j < ny; j++) {
      const row = [];
      for (let i = 0; i < nx; i++) {
        const [x, y] = corner(U[i], V[j], tw, th, 0.079);
        row.push(add(x, y + lean, dish(x, y), x / tw + 0.5, y / th + 0.5));
      }
      grid.push(row);
    }
    for (let j = 0; j < ny - 1; j++)
      for (let i = 0; i < nx - 1; i++) {
        const a = grid[j][i],
          b = grid[j][i + 1],
          c = grid[j + 1][i + 1],
          d = grid[j + 1][i];
        idx.push(a, b, c, a, c, d);
      }
    const g = new THREE.BufferGeometry();
    g.setAttribute('position', new THREE.Float32BufferAttribute(pos, 3));
    g.setAttribute('uv', new THREE.Float32BufferAttribute(uv, 2));
    g.setIndex(idx);
    g.addGroup(0, sideCount, 0);
    g.addGroup(sideCount, idx.length - sideCount, 1);
    g.computeVertexNormals();
    return { g, tw, th };
  }
  function printedFace(k, w, h) {
    const c = document.createElement('canvas'),
      px = 288;
    c.width = Math.round(w * px);
    c.height = Math.round(h * px);
    const ctx = c.getContext('2d', { willReadFrequently: true });
    ctx.scale(px, px);
    ctx.fillStyle = '#ffffff';
    ctx.fillRect(0, 0, w, h);
    ctx.textBaseline = 'middle';
    ctx.fillStyle = '#20212a';
    const arrow = ['←', '↑', '→', '↓'].includes(k.b);
    const mark = (text, x, y, size, align = 'left') => {
      ctx.textAlign = align;
      ctx.font = `bold ${size}px Arial, "Segoe UI Symbol", sans-serif`;
      ctx.fillText(text, x, y);
    };
    if (k.output) {
      ctx.fillStyle = '#154ab8';
      const sz = Math.min(0.25, (w - 0.07) / Math.max(1, k.output.length * 0.8));
      mark(k.output, w * 0.5, h * 0.4, sz, 'center');
      ctx.fillStyle = '#586788';
      mark(k.a, w * 0.5, h * 0.78, 0.125, 'center');
    } else if (k.a === '↵') {
      const x = w * 0.48,
        y = h * 0.5;
      ctx.strokeStyle = '#20212a';
      ctx.lineJoin = 'miter';
      ctx.lineWidth = 0.033;
      ctx.beginPath();
      ctx.moveTo(x + 0.11, y - 0.17);
      ctx.lineTo(x + 0.11, y + 0.1);
      ctx.lineTo(x - 0.14, y + 0.1);
      ctx.moveTo(x - 0.055, y + 0.025);
      ctx.lineTo(x - 0.14, y + 0.1);
      ctx.lineTo(x - 0.055, y + 0.17);
      ctx.stroke();
    } else if (k.v > 1) mark(k.a, w * 0.4, h * 0.48, 0.33, 'center');
    else if (k.a === 'Num') mark(k.a, 0.065, h * 0.46, 0.203);
    else if (k.b) {
      mark(k.a, 0.087, h * 0.29, 0.262);
      mark(k.b, arrow ? w - 0.087 : 0.078, h * 0.76, arrow ? 0.23 : 0.17, arrow ? 'right' : 'left');
    } else mark(k.a, 0.087, h * 0.39, 0.27);
    const t = new THREE.CanvasTexture(c);
    t.colorSpace = THREE.SRGBColorSpace;
    t.anisotropy = Math.min(8, renderer.capabilities.getMaxAnisotropy());
    return t;
  }
  const hits = [];
  for (const k of keys) {
    const { g, tw, th } = capGeometry(k),
      top = std(0xe1dece, 0.81);
    k.tw = tw;
    k.th = th;
    top.map = printedFace(k, tw, th);
    const cap = new THREE.Mesh(g, [capBounce(k), top]);
    cap.position.set(k.x, k.y, 0.088);
    cap.castShadow = cap.receiveShadow = true;
    cap.userData.key = k;
    k.mesh = cap;
    capsLayer.add(cap);
    hits.push(cap);
  }
  const mat = (color, rough = 0.6, metal = 0) =>
    new THREE.MeshStandardMaterial({ color, roughness: rough, metalness: metal });
  const m = {
    black: mat(0x171b22),
    chip: mat(0x27292d, 0.83),
    mask: mat(0x262a2e),
    red: mat(0xa92c2d),
    yellow: mat(0xf3be17, 0.42),
    gold: mat(0xd4aa60, 0.38, 0.39),
    solder: mat(0xb8bbba, 0.29, 0.43),
    tin: mat(0xc5c9ce, 0.32, 0.43),
    shade: mat(0x343945),
    tan: mat(0xba9c74),
    flex: mat(0xb77931),
    bezel: mat(0x182a31),
    white: mat(0xebede5),
    crystal: mat(0xd4caba, 0.35, 0.27),
  };
  const group = () => new THREE.Group();
  const box = (g, x, y, z, w, h, d, M) => mesh(g, new THREE.BoxGeometry(w, h, d), M, x, y, z);
  function mesh(g, geo, M, x = 0, y = 0, z = 0) {
    const o = new THREE.Mesh(geo, M);
    o.position.set(x, y, z);
    g.add(o);
    return o;
  }
  function board(g, w, h, z, d, y0, M, holes = [], r = 0.65) {
    const sh = shape(w, h, r);
    for (const [x, y, rad] of holes) {
      const hole = new THREE.Path();
      hole.absarc(x, y - y0 - h / 2, rad, 0, Math.PI * 2, true);
      sh.holes.push(hole);
    }
    return mesh(
      g,
      new THREE.ExtrudeGeometry(sh, { depth: d, bevelEnabled: false, curveSegments: 9 }),
      M,
      0,
      y0 + h / 2,
      z
    );
  }
  function ring(g, x, y, z, inner, outer, M, back = false) {
    const o = mesh(g, new THREE.RingGeometry(inner, outer, 22), M, x, y, z);
    if (back) o.rotation.x = Math.PI;
  }
  function smd(g, x, y, z, w, h, height, M, back = false) {
    const d = back ? -1 : 1;
    box(g, x, y, z + (d * height) / 2, w, h, height, M);
    for (const a of [-1, 1])
      box(
        g,
        x + a * w * 0.41,
        y,
        z + d * (height * 0.5 + 0.016),
        w * 0.18,
        h + 0.024,
        height + 0.035,
        m.tin
      );
  }
  function ic(g, x, y, z, size, num, back = false) {
    const d = back ? -1 : 1;
    box(g, x, y, z + d * 0.49, size, size, 0.9, m.chip);
    const pitch = (size - 0.65) / num;
    for (let i = 0; i < num; i++) {
      const v = (i - (num - 1) / 2) * pitch;
      for (const j of [-1, 1]) {
        box(g, x + v, y + j * (size / 2 + 0.28), z + d * 0.16, pitch * 0.51, 0.71, 0.22, m.tin);
        box(g, x + j * (size / 2 + 0.28), y + v, z + d * 0.16, 0.71, pitch * 0.51, 0.22, m.tin);
      }
    }
    const dot = mesh(
      g,
      new THREE.CircleGeometry(0.21, 12),
      m.shade,
      x - size * 0.34,
      y + size * 0.34,
      z + d * 0.95
    );
    if (back) dot.rotation.x = Math.PI;
  }
  function silk(g, W, L, y0, z, back, paint, res = 18) {
    const cn = document.createElement('canvas');
    cn.width = Math.ceil(W * res);
    cn.height = Math.ceil(L * res);
    const ctx = cn.getContext('2d', { willReadFrequently: true });
    ctx.setTransform(res, 0, 0, -res, (W * res) / 2, (L + y0) * res);
    function text(x, y, v, h = 0.74, rot = 0, color = '#f1eee5', align = 'center') {
      ctx.save();
      ctx.translate(x, y);
      ctx.rotate(rot);
      ctx.scale(back ? -1 : 1, -1);
      ctx.fillStyle = color;
      ctx.font = `bold ${h}px Arial,sans-serif`;
      ctx.textAlign = align;
      ctx.textBaseline = 'middle';
      ctx.fillText(v, 0, 0);
      ctx.restore();
    }
    function line(pts, color, width = 0.14) {
      ctx.beginPath();
      pts.forEach(([x, y], i) => ctx[i ? 'lineTo' : 'moveTo'](x, y));
      ctx.strokeStyle = color;
      ctx.lineWidth = width;
      ctx.stroke();
    }
    paint(text, line, ctx);
    const tex = new THREE.CanvasTexture(cn);
    tex.colorSpace = THREE.SRGBColorSpace;
    tex.anisotropy = Math.min(12, renderer.capabilities.getMaxAnisotropy());
    const geo = new THREE.PlaneGeometry(W, L);
    if (back) {
      geo.rotateY(Math.PI);
      const uv = geo.attributes.uv;
      for (let i = 0; i < uv.count; i++) uv.setX(i, 1 - uv.getX(i));
    }
    mesh(
      g,
      geo,
      new THREE.MeshBasicMaterial({
        map: tex,
        transparent: true,
        alphaTest: 0.08,
        depthWrite: false,
        polygonOffset: true,
        polygonOffsetFactor: -1,
      }),
      0,
      y0 + L / 2,
      z
    );
  }
  function pin(g, x, z, metal = m.tin) {
    box(g, x, 3.1, z, 0.59, 12.8, 0.59, metal);
    const tip = mesh(g, new THREE.CylinderGeometry(0.412, 0.22, 0.45, 4), metal, x, -3.52, z);
    tip.rotation.y = Math.PI / 4;
  }
  function solderDrop(g, x, y, z, back = false) {
    const o = mesh(g, new THREE.SphereGeometry(1, 12, 6), m.solder, x, y, z);
    o.scale.set(0.66, 1.03, 0.34);
  }
  function display() {
    const g = group(),
      W = 55.04,
      L = 89.3,
      Y = 1.34,
      far = Y + L,
      centre = Y + L / 2,
      holes = [];
    for (const x of [-1, 1]) for (const y of [Y + 3, far - 3]) holes.push([x * (W / 2 - 3), y, 1.55]);
    board(g, W, L, -0.8, 1.6, Y, m.red, holes, 0.47);
    for (const [x, y, r] of holes) {
      ring(g, x, y, 0.812, r, r + 0.48, m.gold);
      ring(g, x, y, -0.812, r, r + 0.48, m.gold, true);
    }
    // Separate display glass, bezel, and front-only emissive LCD artwork.
    const glassY = Y + 44.93;
    board(g, 51.95, 78.3, 0.81, 1.05, glassY - 39.15, m.tin, [], 0.8);
    board(g, 51.32, 77.82, 1.87, 0.72, glassY - 38.91, m.bezel, [], 0.66);
    const glass = new THREE.MeshPhysicalMaterial({
      color: 0x293f4c,
      roughness: 0.25,
      metalness: 0.1,
      clearcoat: 0.75,
      clearcoatRoughness: 0.16,
    });
    board(g, 49.82, 69.55, 2.6, 0.27, glassY - 33.46, glass, [], 0.26);
    const screen = mat(0x3c5660, 0.32, 0.12);
    const lcd = box(g, 0, glassY + 1.43, 2.891, 48.6, 64.8, 0.047, screen);
    const liveMat = new THREE.MeshBasicMaterial({ map: lcdTex, toneMapped: false });
    lcd.material = [screen, screen, screen, screen, liveMat, screen];
    lcdHit = lcd;
    box(g, -5.7, Y + 6.9, 1.91, 10.7, 1.76, 0.13, m.flex);
    for (let i = 0; i < 7; i++) box(g, -10.2 + i * 1.42, Y + 6.9, 1.99, 0.4, 1.55, 0.055, m.gold);
    // LCD lies horizontally outside the keyboard. Its edge pins turn down to enter J2.
    // Row centres have 2.54mm spacing. Each bent lead joins the solder tail and socket opening.
    for (let i = 0; i < 14; i++) {
      const x = (i - 6.5) * 2.54;
      box(g, x, 0, -1.88, 2.48, 2.52, 2.42, m.yellow);
      box(g, x, 0, -3.2, 0.62, 0.62, 7.14, m.gold);
      box(g, x, (Y + 2.0) / 2.0, 0.37, 0.62, Y + 2.55, 0.62, m.gold);
      solderDrop(g, x, Y + 2, 0.87);
    }
    // Four plated SD breakout holes near the opposite edge, with a microSD socket on the back.
    for (let i = 0; i < 4; i++) {
      const x = (i - 1.5) * 2.54;
      ring(g, x, far - 2.45, -0.818, 0.48, 0.92, m.gold, true);
      box(g, x, far - 2.45, -0.823, 0.6, 0.6, 0.035, m.mask);
    }
    const sdX = 14.35,
      sdY = Y + 50.7;
    box(g, sdX, sdY, -1.06, 13.8, 14.6, 0.62, m.shade);
    box(g, sdX, sdY + 0.38, -2.25, 13.95, 13.84, 0.27, m.tin);
    for (const x of [-6.8, 6.8]) box(g, sdX + x, sdY + 0.3, -1.66, 0.4, 13.92, 1.31, m.tin);
    box(g, sdX, sdY + 7.25, -1.61, 13.5, 0.34, 1.32, m.tin);
    box(g, sdX, sdY - 6.55, -1.6, 11.82, 0.25, 0.52, m.black);
    for (let i = 0; i < 8; i++) box(g, sdX + 6.9, sdY - 5 + i * 1.32, -0.95, 1.5, 0.43, 0.31, m.solder);
    for (const x of [-4.6, 3.4]) box(g, sdX + x, sdY + 2.75, -2.401, 0.64, 4.1, 0.04, m.shade);
    ic(g, -3.55, Y + 20, -0.8, 3.75, 5, true);
    for (let i = 0; i < 8; i++)
      smd(
        g,
        5 + (i % 2) * 3.4,
        Y + 16.0 + Math.floor(i / 2) * 3.47,
        -0.8,
        1.63,
        0.82,
        0.46,
        i % 3 ? m.tan : m.chip,
        true
      );
    const legends = [
      'VCC',
      'GND',
      'CS',
      'RESET',
      'DC',
      'SDI(MOSI)',
      'SCK',
      'LED',
      'SDO(MISO)',
      'T_CLK',
      'T_CS',
      'T_DIN',
      'T_DO',
      'T_IRQ',
    ];
    silk(g, W, L, Y, -0.83, true, (t, l) => {
      legends.forEach((v, i) => t((i - 6.5) * 2.54, Y + 6.64, v, 0.95, Math.PI / 2));
      t(-22.1, centre, '3.2″ TFT SPI   240×320   V1.0', 1.4, Math.PI / 2);
      ['SD_CS', 'SD_MOSI', 'SD_MISO', 'SD_SCK'].forEach((v, i) =>
        t((1.5 - i) * 2.54, far - 7, v, 0.81, Math.PI / 2)
      );
      for (let i = 0; i < 12; i++) {
        const x = (i - 5.5) * 2.54;
        l(
          [
            [x, Y + 2],
            [x, Y + 9.3],
            [-4 + i * 0.55, Y + 15.2 + i * 0.28],
            [-4 + i * 0.55, Y + 34],
            [1.4 + i * 0.61, Y + 41],
            [1.4 + i * 0.61, far - 11],
          ],
          '#762a2c',
          0.18
        );
      }
      t(4.8, Y + 28, 'R3  R2', 0.92);
      t(-5.75, Y + 24, 'U2', 0.86);
    });
    silk(g, W, 4, Y, 0.821, false, (t, l) => {
      l(
        [
          [-18.2, Y + 0.55],
          [18.2, Y + 0.55],
          [18.2, Y + 3.54],
          [-18.2, Y + 3.54],
          [-18.2, Y + 0.55],
        ],
        '#dcded6',
        0.16
      );
      t(-19.45, Y + 2.28, '1', 0.94);
      t(19.45, Y + 2.28, '14', 0.94);
    });
    silk(g, 48.4, 2.1, glassY - 37.8, 2.605, false, (t) => t(17.25, glassY - 36.7, 'H876  3-3', 1));
    return g;
  }

  // Accessory mating positions follow the R3 header pad coordinates.
  // All mating coordinates are derived from J1/J2 housing boundaries and pitch.
  const headers = F.headers,
    rowY = (j) => headers[j].y,
    at = (j, num) => {
      const pins = headers[j].pins;
      const a = pins.find((p) => p.n === Math.floor(num)),
        b = pins.find((p) => p.n === Math.ceil(num));
      return (a.x + b.x) / 2;
    },
    topMm = headerFit.z / mm(1);

  let lcdHit;
  const surface = document.createElement('canvas');
  surface.width = 240;
  surface.height = 320;
  const lcdTex = new THREE.CanvasTexture(surface);
  lcdTex.colorSpace = THREE.SRGBColorSpace;
  lcdTex.anisotropy = 8;
  const lcdFrame = display();
  lcdFrame.scale.setScalar(mm(1));
  lcdFrame.position.set(mm(at('J2', 7.5)), mm(rowY('J2')), mm(topMm + 3.1));
  body.add(lcdFrame);
  const dial = surface.getContext('2d', { willReadFrequently: true });
  function paint(src) {
    dial.drawImage(src, 0, 0);
    lcdTex.needsUpdate = true;
    dirty = true;
  }
  // Physical LED order differs from the drawing order at the long keys.
  const wire = window.R3Layout.chain;
  let state = { on: true, fx: 0, limit: 30, speed: 1, rate: 100, color: 1, origin: 8 },
    start = performance.now(),
    heldMask = 0,
    tapFrame = 0,
    hover = -1,
    waves = [];
  function addWave(key, age = 0) {
    if (!keys[key]) return;
    waves.push({ key, born: performance.now() - age / (state.rate / 100 || 1) });
    if (waves.length > 128) waves.shift();
    dirty = true;
  }
  function status(s) {
    const now = performance.now(),
      prev = state;
    state = s;
    if (s.fx !== prev.fx || s.on !== prev.on) {
      start = now;
      waves = [];
    } else if (prev.rate !== s.rate) {
      let ratio = (prev.rate || 100) / (s.rate || 100);
      start = now - (now - start) * ratio;
      for (const w of waves) w.born = now - (now - w.born) * ratio;
    }
    if (s.on && s.fx === 5) {
      if (s.modern && s.waves && s.rev !== prev.rev) {
        waves = [];
        for (let n = 0; n < s.waves.length; n += 2) addWave(wire[s.waves[n]], s.waves[n + 1] * 10);
      } else if (!s.modern && (s.origin !== prev.origin || s.fx !== prev.fx)) addWave(wire[s.origin]);
    }
    if (
      s.fx !== prev.fx ||
      s.on !== prev.on ||
      s.rate !== prev.rate ||
      s.limit !== prev.limit ||
      s.color !== prev.color ||
      s.rev !== prev.rev
    )
      dirty = true;
  }
  function lightFrame(now) {
    const rate = state.rate / 100 || [0.5, 1, 2][state.speed] || 1,
      t = (now - start) * rate,
      base = 128 * ((state.color || 1) - 1);
    waves = waves.filter((w) => (now - w.born) * rate <= 1550);
    // The HID slider still has 30 positions. Match firmware rgb_budget() before display gamma.
    const pwm = Math.max(state.limit, Math.round((255 * state.limit * state.limit) / 900));
    uniforms.uLevel.value = state.on ? Math.sqrt(pwm / 255) * 1.2 : 0;
    for (const k of keys) {
      const i = k.i,
        x = k.c * 2 + k.u - 1,
        y = k.r * 2 + k.v - 1,
        di = wire.indexOf(i);
      const { hue, level } = window.R3Effects[state.fx]({ x, y, di, base, t, now, rate, keys, waves });
      const c = ledColors[i].setHSL(hue / 768, 1, 0.5).multiplyScalar(level),
        m = ledMats[i];
      m.emissive.copy(c);
      m.emissiveIntensity = uniforms.uLevel.value * 1.15;
      m.color.setHex(0xb7b6b2).lerp(c, uniforms.uLevel.value * 0.7);
    }
  }
  const points = (x0, x1, y0, y1, z0, z1) =>
    [x0, x1].flatMap((x) =>
      [y0, y1].flatMap((y) =>
        [z0, z1].map((z) => new THREE.Vector3(x, y, z).applyAxisAngle(new THREE.Vector3(1, 0, 0), tilt))
      )
    );
  const pad = points(-2.15, 2.15, -2.53, 3, -0.83, 0.61),
    screenPts = points(-1.78, 1.13, 2.6, 7.42, 0.18, 0.53);
  let mode = 'overview',
    pose = 'angle',
    spread = 0,
    flight = null,
    dirty = true,
    manual = false;
  const V = THREE.Vector3;
  function frame(snap = false) {
    let exploded = pose === 'explode',
      up = pose === 'top',
      full = mode === 'overview' || mode === 'display' || mode === 'settings';
    const dir = (
      pose === 'lcd'
        ? new V(0, -0.079, 1)
        : exploded
          ? new V(8, -13, 6.7)
          : up
            ? new V(0, -0.079, 1)
            : new V(0.68, -1.03, 1.45)
    ).normalize();
    const right = new V().crossVectors(dir, camera.up).normalize(),
      vertical = new V().crossVectors(right, dir);
    let list =
      pose === 'lcd'
        ? screenPts
        : exploded
          ? pad.concat(points(-2.1, 2.1, -2.5, 2.65, 5.6, 6.4))
          : full
            ? pad.concat(screenPts)
            : pad;
    const mid = (axis) => {
      const a = list.map((q) => q.dot(axis));
      return (Math.min(...a) + Math.max(...a)) * 0.5;
    };
    const target = right
      .clone()
      .multiplyScalar(mid(right))
      .addScaledVector(vertical, mid(vertical))
      .addScaledVector(dir, mid(dir));
    const slope = Math.tan((camera.fov * Math.PI) / 360),
      ratio = exploded ? 0.865 : full ? 0.92 : 0.86;
    let dist = Math.max(
      ...list.map((p) => {
        let q = p.clone().sub(target);
        return (
          q.dot(dir) +
          Math.max(Math.abs(q.dot(right)) / camera.aspect, Math.abs(q.dot(vertical))) / (slope * ratio)
        );
      })
    );
    // Balance perspective: the near row projects larger than the rear TFT.
    for (let pass = 0; pass < 3; pass++) {
      let qs = list.map((p) => p.clone().sub(target));
      let sc = qs.map((q) => dist / (dist - q.dot(dir)));
      const center = (axis) => {
        let a = qs.map((q, i) => q.dot(axis) * sc[i]);
        return (Math.max(...a) + Math.min(...a)) / 2;
      };
      target.addScaledVector(vertical, center(vertical)).addScaledVector(right, center(right));
      dist = Math.max(
        ...list.map((p) => {
          let q = p.clone().sub(target);
          return (
            q.dot(dir) +
            Math.max(Math.abs(q.dot(right)) / camera.aspect, Math.abs(q.dot(vertical))) / (slope * ratio)
          );
        })
      );
    }
    const end = target.clone().addScaledVector(dir, dist);
    if (snap) {
      camera.position.copy(end);
      controls.target.copy(target);
      controls.update();
      dirty = true;
      return;
    }
    flight = {
      time: performance.now(),
      from: camera.position.clone().sub(controls.target),
      orig: controls.target.clone(),
      dir,
      dist,
      target,
      was: spread,
      will: exploded ? 1 : 0,
      enabled: (full || pose === 'lcd') && !exploded,
      opacity: lcdFrame.visible ? 1 : 0,
    };
  }
  // Limit only the 3D backbuffer. Text and controls remain native-DPI. Avoid
  // reallocating a multisampled framebuffer for an unchanged viewport.
  let lastSize = '';
  function resize() {
    const w = canvas.clientWidth,
      h = canvas.clientHeight;
    if (!w || !h) return;
    const ratio = Math.min(devicePixelRatio || 1, 1.25, Math.sqrt(1100000 / (w * h)));
    const id = w + 'x' + h + '@' + ratio;
    if (id === lastSize) return;
    lastSize = id;
    renderer.setDrawingBufferSize(w, h, ratio);
    camera.aspect = w / h;
    camera.updateProjectionMatrix();
    if (!manual && !flight) frame(true);
    dirty = true;
  }
  new ResizeObserver(resize).observe(canvas);
  resize();
  function focus(tab, view) {
    mode = tab;
    pose = view;
    manual = false;
    frame();
  }
  controls.addEventListener('change', () => {
    dirty = true;
  });
  controls.addEventListener('start', () => {
    if (flight) flight.manual = true;
    manual = true;
    onMove();
  });
  function move(now) {
    let f = flight;
    if (!f) return;
    const a = smooth((now - f.time) / 760);
    spread = f.was + (f.will - f.was) * a;
    if (!f.manual) {
      const v = f.from.clone().normalize(),
        ang = v.angleTo(f.dir),
        axis = new V().crossVectors(v, f.dir).normalize();
      if (ang > 0.00001) v.applyAxisAngle(axis, ang * a);
      controls.target.lerpVectors(f.orig, f.target, a);
      camera.position
        .copy(controls.target)
        .addScaledVector(v, f.from.length() + (f.dist - f.from.length()) * a);
      controls.update();
    }
    // Isolate the screen assembly in LCD inspection mode without cropping the key row.
    for (const g of [shell, pcbLayer, plate, switchLayer, capsLayer])
      g.visible = pose !== 'lcd' || a < 0.57;
    [pcbLayer, plate, switchLayer, capsLayer].forEach(
      (g, i) => (g.position.z = [2.15, 3.12, 4.42, 5.77][i] * spread)
    );
    uniforms.uPCBOffset.value = pcbLayer.position.z;
    lcdFrame.visible = f.enabled ? spread < 0.12 : f.opacity > 0 && a < 0.25;
    lcdFrame.position.z = mm(topMm + 3.1) + (f.enabled ? (f.opacity ? 0 : 1 - a) : a) * 1.05;
    shadow.material.opacity = 0.19 - 0.12 * spread;
    renderer.shadowMap.needsUpdate = true;
    if (a === 1) flight = null;
    dirty = true;
  }
  const pointers = new Map();
  const ray = new THREE.Raycaster();
  function pick(e) {
    const r = canvas.getBoundingClientRect();
    ray.setFromCamera(
      { x: ((e.clientX - r.left) / r.width) * 2 - 1, y: 1 - ((e.clientY - r.top) / r.height) * 2 },
      camera
    );
    if (camera.position.z < controls.target.z) return -1;
    const obj = ray.intersectObjects(
      lcdFrame.visible ? (capsLayer.visible ? [...hits, lcdHit] : [lcdHit]) : hits,
      false
    )[0]?.object;
    return obj === lcdHit ? -2 : (obj?.userData?.key?.i ?? -1);
  }
  // Press on contact, not on click. OrbitControls also owns pointer capture;
  // crossing the drag threshold cancels the key preview without changing tabs.
  canvas.addEventListener('pointerdown', (e) => {
    if (e.button !== 0) return;
    const n = pick(e);
    if (n === -1) return;
    pointers.set(e.pointerId, { x: e.clientX, y: e.clientY, n });
    if (canvas.hasPointerCapture(e.pointerId) === false && e.isTrusted)
      canvas.setPointerCapture(e.pointerId);
    if (n >= 0) onPreview(e.pointerId, n);
  });
  function cancelPointer(e) {
    if (pointers.delete(e.pointerId)) onPreview(e.pointerId, -1);
  }
  canvas.addEventListener('pointermove', (e) => {
    const p = pointers.get(e.pointerId);
    if (p && Math.hypot(e.clientX - p.x, e.clientY - p.y) > 5) cancelPointer(e);
    if (e.buttons) return;
    const next = pick(e);
    if (next !== hover) {
      hover = next;
      canvas.style.cursor = hover === -1 ? 'grab' : 'pointer';
      dirty = true;
    }
  });
  canvas.addEventListener('pointerleave', () => {
    hover = -1;
    dirty = true;
  });
  canvas.addEventListener('pointercancel', cancelPointer);
  canvas.addEventListener('lostpointercapture', cancelPointer);
  canvas.addEventListener('pointerup', (e) => {
    const p = pointers.get(e.pointerId);
    if (!p) return;
    cancelPointer(e);
    if (Math.hypot(e.clientX - p.x, e.clientY - p.y) > 5) return;
    if (p.n === -2) onScreen();
    else onKey(p.n);
  });
  let selectedKey = -1;
  function bindings(labels, selected) {
    if (selectedKey !== selected) {
      selectedKey = selected;
      dirty = true;
    }
    for (const k of keys) {
      if ((k.output || '') === labels[k.i]) continue;
      k.output = labels[k.i];
      const face = k.mesh.material[1];
      face.map.dispose();
      face.map = printedFace(k, k.tw, k.th);
      face.needsUpdate = true;
      dirty = true;
    }
  }
  function setHeld(mask) {
    if (mask === heldMask) return;
    const rising = mask & ~heldMask;
    // A tap shorter than one frame is still drawn once. Held switches have no timer.
    tapFrame |= rising;
    heldMask = mask;
    dirty = true;
    if (state.on && state.fx === 5) for (const k of keys) if (rising & (1 << k.i)) addWave(k.i);
  }
  function resetKeys() {
    pointers.clear();
    heldMask = tapFrame = 0;
    hover = -1;
    dirty = true;
  }
  renderer.shadowMap.autoUpdate = false;
  renderer.shadowMap.needsUpdate = true;
  let last = -1,
    frameId = 0;
  function draw(now) {
    frameId = 0;
    if (document.hidden) return;
    frameId = requestAnimationFrame(draw);
    const mask = heldMask | tapFrame;
    const anim = keys.some(
      (k) => Math.abs(k.mesh.position.z - (mask & (1 << k.i) ? 0.016 : 0.088)) > 0.00001
    );
    const fxMove =
      capsLayer.visible && state.on && state.fx !== 7 && (state.fx !== 5 || waves.length > 0);
    if (!flight && !anim && !dirty && (!fxMove || now - last < (document.hasFocus() ? 40 : 175))) return;
    const blend = Math.min(1, (now - last) / 48);
    last = now;
    move(now);
    lightFrame(now);
    tapFrame = 0;
    for (let k of keys) {
      const active = !!(mask & (1 << k.i)),
        target = active ? 0.016 : 0.088;
      let z = k.mesh.position.z + (target - k.mesh.position.z) * blend;
      if (Math.abs(target - z) < 0.0001) z = target;
      k.mesh.material[1].color.setHex(
        active
          ? 0xffba00
          : k.i === selectedKey
            ? 0xffd335
            : k.i === hover
              ? 0xfff0b5
              : k.output
                ? 0xbad9ff
                : 0xe1dece
      );
      if (Math.abs(z - k.mesh.position.z) > 0.00001) {
        // Redraw the shadow at the end of travel instead of leaving the previous cap silhouette.
        if (z === target) renderer.shadowMap.needsUpdate = true;
        k.mesh.position.z = z;
        for (let part of switchParts)
          if (part.act) {
            part.mesh.setMatrixAt(k.i, switchMatrix(k, part, z - 0.088));
            part.mesh.instanceMatrix.needsUpdate = true;
          }
      }
    }
    updateRear();
    shadow.visible = shell.visible && camera.position.z > controls.target.z && spread < 0.5;
    renderer.render(scene, camera);
    dirty = false;
  }
  document.addEventListener('visibilitychange', () => {
    if (frameId) cancelAnimationFrame(frameId);
    frameId = 0;
    if (!document.hidden) {
      dirty = true;
      frameId = requestAnimationFrame(draw);
    }
  });
  /* R3_PRE_DRAW */
  draw(performance.now());
  return { focus, status, setHeld, resetKeys, paint, resize, bindings };
};
