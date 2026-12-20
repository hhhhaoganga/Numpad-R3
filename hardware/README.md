# R3 建模源文件与数字孪生

[手册首页](../README.md) · [Studio 开发](../desktop/README.md) · [装配说明](enclosure/打印与装配.txt) · [轴孔复核记录](model/定位板复核.txt)

![入库的上下壳和 PCB 爆炸视图](enclosure/R3-爆炸预览.png)

## 选哪份文件

| 工作 | 文件与用途 |
|---|---|
| 打开模型、测量、修改 | [FreeCAD 装配](enclosure/R3-包围式装配.FCStd)、[中性 STEP](enclosure/R3-包围式装配.step)。FCStd 包含壳体和校核实体；要持续改尺寸，以 [build_case.py](model/build_case.py) 的构造参数为准，手工改 FCStd 不会自动回写脚本。 |
| 切片与装配 | [底托 STL](enclosure/01-内收底托.stl)、[上盖 STL](enclosure/02-包围式上盖.stl)，单位 mm，各一件，比例 100%。[装配图](enclosure/R3-装配预览.png) 是 CAD 预览，不是实拍。 |
| 查板框、孔位和焊盘 | [立创 EDA R3 工程](pcb/Numpad-R3-EDA.zip)、[四层 Gerber 与钻孔](pcb/Numpad-R3-Gerber.zip)、[PCB 网表](pcb/R3-PCB.tel)、[原理图网表](pcb/R3-schema.tel)。以 R3 为准，不按早期 R2 的 BOM 或配线反推。这里的同步不等于电气 DRC。 |
| 复原元件坐标 | `model/eda_pads.json`、`footprint_reference.json` 是封装 / 焊盘基准，`r3.json` 是 82 个器件的对齐结果；`long.json` 和 [W17PAD 参考 DXF](model/W17PAD-reference.dxf) 用于长键开口。 |
| 重建网页模型 | `model/mesh.json` 是外壳及板网格；`model/元件网格/` 的 `tree.json`、`meshinfo.json`、`meshes.json.gz` 是器件树、包围盒和原始网格。正反面贴图 [F](model/pcb-F.png) / [B](model/pcb-B.png)；不需要回旧项目取件。 |

**实体尺寸**：PCB 78.00 × 99.60 × 1.60 mm；外壳宽 82.20 mm，键面倾角 4.5°。定位板与上盖一体，连续平面，板厚 1.50 mm，顶面距 PCB 正面 5.00 mm。14 个普通方孔与 3 个组合孔中心均为 14 × 14 mm。按 18.30 mm 键帽包络，后排到排母本体的名义水平间隙 1.513 mm。外壳校核还包括 USB 插头、焊接器件包络、装配路径和底部；见[实体记录](model/实体检查.txt)。间隙是名义值，不能据此保证所有打印收缩、轴体、卫星轴和插头都能装配。做新版本时先试装 1U、2U 和 USB 线。

## 只改屏幕里的样子，不改实体

[model.js](../desktop/frontend/src/model.js) → `buildPart`。`deck` 为白色 `0xffffff`，粗糙度 0.56；`base` 为乳白磨砂 `0xd8e4ec`，粗糙度 0.86、透明度 0.55、IOR 1.47，双面渲染和视角相关的磨砂效果。要更不透明，先只改 `opacity`，用斜视和背视确认元件仍可辨认；不要改 PCB 材质，也不要靠加一圈发光边模拟灯。实际灯在 `pcbLayer` 的 17 个 LED 位，键帽、导光轴、外接屏和部分器件细节是脚本生成或借用相近封装的可视化几何，不能作为机加工公差来源。

`./tools/build.ps1 -Target UI` 后用 `--offline` 观察俯视、斜视、爆炸及背面。贴图在 `boardMap` 解码，`updateRear` 延迟加载背部元件。只改材质不需要 FreeCAD，不必重新打包网格。

## 从板到三维界面

在仓库根运行，先完成 `./tools/setup.ps1 -Development`。以下命令写 `build/`，默认不覆盖入库模型。

```powershell
$py = './.local/venv/Scripts/python.exe'
& $py -X utf8 hardware/model/sync_geometry.py
Get-FileHash build/cad/r3.json,hardware/model/r3.json
& $py -X utf8 hardware/model/publish_viewer.py --check
```

1. `sync_geometry.py` 读 EDA 的 `PCB1.epcb2` 和 Gerber 非金属化钻孔，再核对封装基准和焊盘。当前版两份摘要应一致。若 PCB 改版，先核对[坐标记录](model/坐标核对.txt)，按需重新导出焊盘和封装参考；审查后才用 `build/cad/r3.json` 更新 `hardware/model/r3.json`。**后续 CAD 脚本读的是入库版本**。不要直接放宽偏差断言。
2. `publish_viewer.py` 按角色与材质分组，原点偏移 `[0,46.727,15]` mm，顶点量化为 1/400 mm 小端有符号整数，索引按组用 16 或 32 位。`parts.bin` 是 gzip 网格；`parts.json` 包含分组偏移、双面贴图、排母、轴和 LED 坐标。浏览器中 19.05 mm 为 1 单位。按 [共享键位](../shared/protocol/r3.json) 查 SW 位号，不能把 SW 编号、灯链与俯视次序混用。`--check` 比较解压后网格和解析后的元数据。
3. 若修改铜皮，额外在独立 Python 环境安装 `gerbonara`、`PyMuPDF`、`Pillow`，运行 `hardware/model/render_copper.py`，需要 Windows 微软雅黑字体。输出在 `build/cad`，比对方向与开窗后再更新两个 PNG。日常构建使用已入库贴图，不安装这些额外工具。此可选步骤不在自动回归内。

### 重建外壳

```powershell
$cad = 'D:/FreeCAD-1.1.4/bin/python.exe'  # 换成自己的 FreeCAD 自带解释器
& $cad -X utf8 hardware/model/build_case.py
& $cad -X utf8 hardware/model/check_flat.py build/cad hardware/model/W17PAD-reference.dxf
& $py -X utf8 hardware/model/publish_viewer.py --mesh build/cad/mesh.json --check
```

原版已用 FreeCAD 1.1.4 跑过以上流程。改造时先看 `build_case.py` 的壳体、扣位、插头和避让包络计算，不能只移动可见网格。若改了倾角或基准，还需同步 `check_flat.py` 的逆变换。造型变更时最后一步应报告差异；去掉 `--check` 生成候选。检查完实体和预览后，成套更新 `hardware/enclosure` 的 FCStd、STEP、两件 STL 和预览，`hardware/model/mesh.json`，以及 `desktop/frontend/public/parts.bin` 与 `parts.json`。重跑 `./tools/test.ps1 -Development`。切勿只提交一个 `parts.bin`。
