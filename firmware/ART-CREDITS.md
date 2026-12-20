# 像素桌宠素材

四个造型取自项目提供者确认使用 AI 生成的 887 × 887 四格像素图 `tools/pets-source.jpg`。左上、右上、左下、右下依次对应 DeepSeek、GPT、Claude、Gemini。这些角色是项目使用的非官方形象。

使用 Python、Pillow、NumPy 运行 `python tools/pixel_pals.py`，生成 `App/pet_art.h` 及预览 `build/characters.png`。每个造型保留白底、原画轮廓和脚下阴影，局部移除图标，另绘闭眼差分，缩放为两档取景。程序将色表转为 RGB565，逐行存储有效像素。运行时动画由 `App/panel/apps/pet.c` 完成。更换素材后需重编译固件、上位机的屏幕渲染库和独立预览。
