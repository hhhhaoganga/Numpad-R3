using System;
using System.Drawing;
using System.Windows.Forms;

internal sealed class DisplayLab : Form
{
    static readonly Color Ink = Color.FromArgb(19, 28, 47), Paper = Color.FromArgb(248, 246, 232),
                          Blue = Color.FromArgb(34, 89, 208), Yellow = Color.FromArgb(255, 211, 51);
    readonly ComboBox source = new ComboBox(), scale = new ComboBox(), rate = new ComboBox();
    readonly PictureBox image = new PictureBox();
    readonly CheckBox rotate = new CheckBox();
    readonly ComboBox resolution = new ComboBox(), quality = new ComboBox();
    readonly Label hint = new Label();
    readonly Label status = new Label(), metrics = new Label(), mode = new Label();
    readonly Button refresh = new Button(), preview = new Button(), send = new Button(), stop = new Button();
    readonly Timer timer = new Timer();
    readonly WindowCapture.Source extension =
        new WindowCapture.Source { Extend = true, Name = "Windows 扩展屏  /  独立桌面" };
    readonly WindowCapture.Source demo = new WindowCapture.Source { Name = "内置画面  /  像素时钟" };
    CastWorker worker;
    bool stopping, live;

    [STAThread]
    static void Main(string[] args)
    {
        if (args.Length > 0 && args[0] == "--display-owner")
        {
            Environment.ExitCode = DisplayOwner.Run(args);
            return;
        }
        WindowCapture.SetProcessDPIAware();
        Application.EnableVisualStyles();
        Application.SetCompatibleTextRenderingDefault(false);
        // 命令行不能指定现有显示器、用户窗口或任意驱动文件。
        Application.Run(new DisplayLab(args.Length == 1 && args[0] == "--clock",
                                       args.Length == 1 && args[0] == "--extend"));
    }

    static Font Face(int size, bool bold = true, string family = "Microsoft YaHei UI")
    {
        return new Font(family, size, bold ? FontStyle.Bold : FontStyle.Regular, GraphicsUnit.Pixel);
    }

    void Add(Control c, int x, int y, int w, int h, string text, Color bg, Color fg, Font face)
    {
        c.SetBounds(x, y, w, h);
        c.Text = text;
        c.BackColor = bg;
        c.ForeColor = fg;
        c.Font = face;
        Controls.Add(c);
    }

    void LabelAt(Label c, int x, int y, int w, int h, string text, Color bg, Color fg, Font face,
                 bool center = false)
    {
        Add(c, x, y, w, h, text, bg, fg, face);
        c.TextAlign = center ? ContentAlignment.MiddleCenter : ContentAlignment.MiddleLeft;
        c.UseMnemonic = false;
    }

    void ActionButton(Button b, int x, int y, int w, string text, Color bg, Color fg, Action click)
    {
        Add(b, x, y, w, 40, text, bg, fg, Face(15));
        b.FlatStyle = FlatStyle.Flat;
        b.FlatAppearance.BorderColor = Ink;
        b.FlatAppearance.BorderSize = 2;
        b.Cursor = Cursors.Hand;
        b.Click += delegate
        {
            click();
        };
    }

    void Options(ComboBox c, int x, int y, int w, params object[] items)
    {
        c.DropDownStyle = ComboBoxStyle.DropDownList;
        Add(c, x, y, w, 32, "", Color.White, Ink, Face(16, false));
        c.Items.AddRange(items);
        c.SelectedIndex = 0;
        c.SelectedIndexChanged += delegate
        {
            if (c == quality)
                State(); // 只改编码参数，不中断预览或正在发送的画面。
            else
                Changed();
        };
    }

    internal DisplayLab(bool clock = false, bool extend = false)
    {
        AutoScaleMode = AutoScaleMode.None;
        BackColor = Paper;
        DoubleBuffered = true;
        ClientSize = new Size(758, 586);
        FormBorderStyle = FormBorderStyle.FixedSingle;
        MaximizeBox = false;
        StartPosition = FormStartPosition.CenterScreen;
        Text = "NUMPAD Display  ·  USB 投屏与扩展桌面";
        Icon = Icon.ExtractAssociatedIcon(Application.ExecutablePath);
        LabelAt(new Label(), 24, 11, 306, 44, "NUMPAD  /  DISPLAY", Ink, Paper, Face(25, true, "Consolas"));
        LabelAt(new Label(), 578, 18, 154, 30, "R3   USB  LAB", Yellow, Ink, Face(16, true, "Consolas"), true);
        Add(image, 42, 110, Wire.Width, Wire.Height, "", Ink, Ink, Font);
        LabelAt(new Label(), 34, 451, 260, 25, "240 × 320    /    RGB565", Paper, Ink,
                Face(16, true, "Consolas"), true);
        LabelAt(new Label(), 334, 95, 200, 26, "01   画面来源", Paper, Ink, Face(16));
        Options(source, 336, 132, 290, demo, extension);
        source.DropDownWidth = 490;
        ActionButton(refresh, 638, 126, 94, "刷新窗口", Paper, Ink, RefreshSources);
        LabelAt(new Label(), 334, 187, 200, 26, "02   显示方式", Paper, Ink, Face(16));
        Options(scale, 336, 222, 158, "等比完整显示", "居中裁切");
        Options(resolution, 336, 222, 158, "240 × 320 原生", "480 × 640", "720 × 960");
        resolution.Visible = false;
        Options(rate, 505, 222, 107, "30 fps", "20 fps", "15 fps", "10 fps", "5 fps");
        Options(quality, 336, 266, 158, "游戏流畅", "画质均衡", "原色保真");
        LabelAt(hint, 505, 261, 227, 39, "", Paper, Blue, Face(14, false));
        Add(rotate, 628, 219, 104, 34, "横屏 90°", Paper, Ink, Face(15, false));
        rotate.CheckedChanged += delegate
        {
            int selected = resolution.SelectedIndex;
            resolution.BeginUpdate();
            resolution.Items.Clear();
            resolution.Items.AddRange(rotate.Checked
                                          ? new object[] { "320 × 240 原生", "640 × 480", "800 × 600" }
                                          : new object[] { "240 × 320 原生", "480 × 640", "720 × 960" });
            resolution.SelectedIndex = selected;
            resolution.EndUpdate();
            Changed();
        };
        ActionButton(preview, 336, 326, 122, "本地预览", Paper, Ink, delegate { Start(false); });
        ActionButton(send, 470, 326, 160, "开始投屏  →", Blue, Color.White, delegate { Start(true); });
        ActionButton(stop, 642, 326, 90, "停止", Yellow, Ink, Stop);
        LabelAt(mode, 336, 398, 396, 26, "待机", Paper, Blue, Face(15));
        LabelAt(metrics, 336, 430, 396, 30, "", Paper, Ink, Face(16, true, "Consolas"));
        LabelAt(status, 336, 465, 390, 60, "", Paper, Ink, Face(14, false));
        ActionButton(new Button(), 26, 532, 160, "系统显示设置 ↗", Paper, Ink, delegate {
            try
            {
                System.Diagnostics.Process.Start("ms-settings:display");
            }
            catch (Exception e)
            {
                status.Text = e.Message;
            }
        });
        LabelAt(new Label(), 204, 536, 530, 32, "在画面来源中选择 Windows 扩展屏。轻触键盘屏幕即可退出。",
                Paper, Ink, Face(14, false));
        State();
        timer.Interval = 40;
        timer.Tick += delegate
        {
            UpdatePreview();
        };
        Shown += delegate
        {
            if (extend)
                source.SelectedItem = extension;
            Start(clock || extend);
            timer.Start();
        };
        FormClosed += delegate
        {
            timer.Dispose();
            if (worker != null)
                worker.Stop();
            SetImage(null);
        };
    }

    protected override void OnPaint(PaintEventArgs e)
    {
        base.OnPaint(e);
        using (SolidBrush ink = new SolidBrush(Ink),
               blue = new SolidBrush(Blue)) using (var pen = new Pen(Ink, 3))
        {
            var g = e.Graphics;
            g.FillRectangle(ink, 0, 0, Width, 66);
            g.FillRectangle(ink, 31, 99, 272, 352);
            g.FillRectangle(blue, 26, 94, 272, 352);
            g.DrawRectangle(pen, 26, 94, 272, 352);
            g.DrawRectangle(pen, 41, 109, 242, 322);
            g.DrawLine(pen, 336, 383, 730, 383);
        }
    }

    void SetImage(Bitmap next)
    {
        var old = image.Image;
        image.Image = next;
        if (old != null)
            old.Dispose();
    }

    void RefreshSources()
    {
        source.BeginUpdate();
        try
        {
            source.Items.Clear();
            source.Items.Add(demo);
            source.Items.Add(extension);
            source.Items.AddRange(WindowCapture.Sources());
            source.SelectedIndex = 0;
        }
        finally
        {
            source.EndUpdate();
        }
        source.DroppedDown = true;
    }

    void State()
    {
        bool running = worker != null, locked = running && live;
        source.Enabled = rate.Enabled = refresh.Enabled = !locked;
        bool ext = source.SelectedItem == extension;
        rotate.Enabled = !locked && source.SelectedIndex > 0;
        scale.Enabled = rotate.Enabled && !ext;
        scale.Visible = !ext;
        resolution.Visible = ext;
        resolution.Enabled = !locked;
        bool clock = source.SelectedItem == demo;
        quality.Visible = !clock;
        hint.Left = clock ? 336 : 505;
        hint.Text = clock                        ? "内置时钟使用 RGB565 原色"
                    : quality.SelectedIndex == 0 ? "动态每块 4 色，静止恢复原色"
                    : quality.SelectedIndex == 1 ? "动态每块 16 色，静止恢复原色"
                                                 : "RGB565 无额外损失";
        if (worker != null && !stopping)
            worker.Quality = SelectedQuality();
        preview.Enabled = !ext && !locked && !stopping;
        send.Enabled = !locked && !stopping;
        send.Text = ext ? "启动扩展屏  →" : "开始投屏  →";
        if (!running && ext)
        {
            mode.Text = "扩展桌面  /  沿用系统显示器布局";
            status.Text = "将请求管理员确认并临时添加一块屏幕。首次使用会下载并安装 Virtual Display Driver。";
        }
        stop.Enabled = running && !stopping;
    }

    void Changed()
    {
        if (worker != null && !live)
            Stop();
        if (worker == null)
        {
            SetImage(null);
            metrics.Text = "";
            mode.Text = "待机";
            status.Text = "点击本地预览，检查画面的方向与裁切。";
        }
        State();
    }

    ImageQuality SelectedQuality()
    {
        return source.SelectedItem == demo ? ImageQuality.Exact : (ImageQuality)quality.SelectedIndex;
    }

    void Start(bool transmit)
    {
        if (source.SelectedItem == null || stopping || (worker != null && live))
            return;
        if (worker != null)
            worker.Stop();
        live = transmit;
        SetImage(null);
        mode.Text = live ? "正在连接  /  USB" : "本地预览  /  未发送";
        metrics.Text = "等待首帧…";
        status.Text = live ? "请先退出键盘计算器并完成触控校准。" : "正在生成本地预览…";
        if (source.SelectedItem == extension)
        {
            mode.Text = "正在启动  /  Windows 扩展屏";
            status.Text = "仅为本次会话创建扩展桌面。首次安装时请核对驱动发布者 SignPath Foundation。";
        }
        worker =
            new CastWorker((WindowCapture.Source)source.SelectedItem, scale.SelectedIndex == 1, rotate.Checked,
                           live, int.Parse(rate.Text.Split(' ')[0]),
                           MonitorModes.SizeAt(rotate.Checked, resolution.SelectedIndex), SelectedQuality());
        State();
    }

    void Stop()
    {
        if (worker == null)
            return;
        worker.Stop();
        stopping = true;
        mode.Text = "正在停止…";
        State();
    }

    void UpdatePreview()
    {
        if (worker == null)
            return;
        string stats, result;
        var next = worker.Read(out stats, out result);
        if (next != null)
        {
            SetImage(next);
            if (live)
            {
                mode.Text = "正在投屏  /  USB";
                status.Text = "仅统计屏幕已确认的更新帧。画面静止时不发送像素。";
                if (source.SelectedItem == extension)
                {
                    status.Text =
                        "用「系统显示设置」查看屏幕位置，或用 Win + Shift + 方向键移动窗口。停止时移除扩展屏。";
                }
            }
            else
                status.Text = "预览显示编码估算值。画面不变时，图像数据量为零。";
        }
        if (live && !stopping && source.SelectedItem == extension && worker.Location != null &&
            image.Image != null && mode.Text != worker.Location)
            mode.Text = worker.Location;
        if (stats.Length > 0)
            metrics.Text = stats;
        if (result != null)
        {
            mode.Text = "已停止";
            status.Text = result;
            metrics.Text = "";
            worker = null;
            bool showResult = live && !stopping;
            stopping = false;
            SetImage(null);
            State();
            if (showResult)
            {
                mode.Text = "已停止";
                status.Text = result;
            }
        }
    }
}
