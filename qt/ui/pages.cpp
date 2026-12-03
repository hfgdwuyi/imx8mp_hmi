#include "ui/pages.h"
#include "ui/painter.h"
#include "core/appstate.h"
#include <QPainter>
#include <QImage>
#include <QString>
#include <string>
#include <chrono>
#include <cmath>

static const QImage EMPTY_IMAGE;
static const char* PROTO_NAMES[] = {"T1W AX", "T2W AX", "FLAIR", "DWI"};
static const char* PROTO_DESC[] = {"轴位 T1 加权 · 3.0 mm", "轴位 T2 加权 · 4.0 mm",
                                   "轴位 FLAIR · 水抑制", "弥散加权 · b=1000"};

static void header(Painter& p, const std::string& title, const std::string& subtitle, bool pill = true) {
    p.fillRect(0, 0, 1920, 88, HEADER);
    p.fillRect(0, 87, 1920, 88, BORDER);
    p.fillRect(0, 0, 6, 88, TEAL);
    p.fillCircle(52, 44, 24, C(30, 120, 110));
    p.fillCircle(52, 44, 23, C(11, 34, 44));
    p.text(52, 44, "MR", 14, TEAL, 'm', 'm', true);
    p.text(86, 12, title, 33, TEXT, 'l', 'a', true);
    p.text(86, 56, subtitle, 15, DIM);
    if (pill) p.strokeRRect(760, 22, 1180, 68, 23, C(26, 78, 78), 1, C(9, 30, 36));
}

static void clockLine(Painter& p) {
    p.text(1864, 20, fmtTime(), 26, TEXT, 'r', 'a');
    p.text(1864, 60, fmtDate(), 13, DIM, 'r', 'a');
}

void drawScan(QPainter& qp, const QString& family, const QImage& phantom, AppState& app) {
    Painter p(qp, family, phantom);
    background(qp);
    header(p, "磁共振成像系统", "MR-8000 · 3.0T 超导磁共振");

    std::string seq = "t2w_tse", label = "T2W_TSE", tr = "4500 ms", te = "92 ms";
    if (app.proto == 0) { seq = "t1w_tse"; label = "T1W_TSE"; tr = "500 ms"; te = "12 ms"; }
    else if (app.proto == 2) { seq = "t2_flair"; label = "FLAIR"; tr = "9000 ms"; te = "120 ms"; }
    else if (app.proto == 3) { seq = "ep2d_diff"; label = "DWI"; tr = "6000 ms"; te = "80 ms"; }

    // status pill
    if (app.scanning) {
        if (app.blink) p.fillCircle(784, 45, 5, OK);
        p.text(798, 45, "扫描进行中", 19, TEXT, 'l', 'm');
        p.text(1000, 45, seq + " · " + std::to_string((int)(app.progress * 100)) + "%", 14, TEAL, 'l', 'm');
    } else {
        p.fillCircle(784, 45, 5, WARN);
        p.text(798, 45, "已暂停", 19, TEXT, 'l', 'm');
        p.text(920, 45, "等待操作", 14, DIM, 'l', 'm');
    }
    clockLine(p);

    // left panel
    p.strokeRRect(28, 104, 428, 820, 14, BORDER, 1, PANEL);
    p.text(52, 120, "患者信息", 16, C(145, 180, 202), 'l', 'a', true);
    p.text(52, 146, app.patient.name, 34, TEXT, 'l', 'a', true);
    p.strokeRRect(312, 150, 388, 184, 17, C(30, 92, 84), 1, C(18, 48, 44));
    p.text(350, 167, app.patient.type, 14, TEAL, 'm', 'm');
    p.text(52, 208, "检查号", 14, DIM);
    p.text(116, 207, app.patient.id, 17, TEXT, 'l', 'a');
    p.text(52, 240, "部  位", 14, DIM);
    p.text(116, 239, app.patient.exam, 17, TEXT);
    p.text(52, 272, "体重/体位", 14, DIM);
    p.text(140, 271, app.patient.weight + " / " + app.patient.posture, 17, TEXT);
    p.line(52, 304, 404, 304, BORDER);
    p.text(52, 318, "检查协议", 16, C(145, 180, 202), 'l', 'a', true);
    for (int i = 0; i < 4; ++i) {
        int y = 348 + i * 66;
        bool sel = (i == app.proto);
        if (sel) {
            p.strokeRRect(40, y - 6, 412, y + 52, 10, C(26, 104, 96), 1, C(11, 42, 48));
            p.fillCircle(388, y + 22, 6, TEAL);
        }
        p.text(60, y, PROTO_NAMES[i], 19, sel ? TEXT : DIM, 'l', 'a', sel);
        p.text(60, y + 28, PROTO_DESC[i], 13, sel ? C(150, 190, 205) : MUTED);
        p.text(396, y + 4, i < 9 ? "0" + std::to_string(i + 1) : std::to_string(i + 1), 12, MUTED, 'r', 'a');
    }
    p.line(52, 612, 404, 612, BORDER);
    if (app.scanning) {
        p.strokeRRect(52, 628, 240, 680, 10, C(90, 76, 30), 1, C(36, 40, 30));
        p.text(146, 654, "暂停扫描", 19, WARN, 'm', 'm');
    } else {
        p.strokeRRect(52, 628, 240, 680, 10, C(34, 122, 108), 1, C(15, 62, 58));
        p.text(146, 654, "开始扫描", 19, TEAL, 'm', 'm');
    }
    p.strokeRRect(252, 628, 404, 680, 10, BORDER, 1, PANEL);
    p.text(328, 654, "定位", 18, DIM, 'm', 'm');
    p.text(52, 690, "安全检查", 14, DIM);
    const char* checks[] = {"金属植入物筛查", "听力保护", "对比剂过敏史", "生命体征监护"};
    for (int i = 0; i < 4; ++i) {
        p.text(52, 714 + i * 26, "√", 13, TEAL);
        p.text(72, 714 + i * 26, checks[i], 13, C(150, 174, 192));
    }

    // center panel
    p.strokeRRect(452, 104, 1468, 820, 14, BORDER, 1, PANEL);
    p.text(480, 114, "定位像", 14, DIM);
    p.text(480, 134, "AX · " + label, 22, TEXT, 'l', 'a', true);
    p.text(1440, 114, "3.0 T", 14, TEAL, 'r', 'a');
    p.fillRect(650, 160, 1270, 780, C(2, 5, 9));
    p.image( 650, 160, 620, 620);
    p.line(650, 780, 1270, 780, C(30, 78, 92));
    int sy = 162 + (int)(fmod(std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count() * 90.0, 616.0));
    p.line(651, sy, 1269, sy, C(18, 58, 55));
    p.line(651, sy - 1, 1269, sy - 1, C(11, 34, 34));
    int cx = 960, cy = 470;
    p.line(cx - 30, cy, cx - 8, cy, C(46, 160, 148));
    p.line(cx + 8, cy, cx + 30, cy, C(46, 160, 148));
    p.line(cx, cy - 30, cx, cy - 8, C(46, 160, 148));
    p.line(cx, cy + 8, cx, cy + 30, C(46, 160, 148));
    p.strokeCircle(cx, cy, 42, C(22, 76, 72), 2);
    p.text(960, 168, "A", 14, TEAL, 'm', 'a');
    p.text(960, 772, "P", 14, TEAL, 'm', 'b');
    p.text(658, 470, "R", 14, TEAL, 'l', 'm');
    p.text(1262, 470, "L", 14, TEAL, 'r', 'm');
    p.text(662, 172, "AX", 13, TEAL);
    p.text(1258, 770, "3.0T", 12, TEAL, 'r', 'b');
    int slice_no = std::max(1, std::min(24, (int)(app.progress * 24) + 1));
    p.text(650, 794, label + " · 层 " + std::to_string(slice_no) + "/24", 14, TEAL);
    p.text(1270, 794, "W 820 / L 410", 13, DIM, 'r', 'a');

    // right panel
    p.strokeRRect(1492, 104, 1892, 820, 14, BORDER, 1, PANEL);
    p.text(1516, 120, "扫描参数", 16, C(145, 180, 202), 'l', 'a', true);
    const char* labels[] = {"序列", "TR", "TE", "翻转角", "FOV", "层厚", "层数", "平均次数", "矩阵"};
    std::string vals[] = {seq, tr, te, "90°", "240×240", "5.0 mm", "24", "2", "256×256"};
    for (int i = 0; i < 9; ++i) {
        int y = 158 + i * 38;
        p.text(1516, y, labels[i], 14, DIM);
        p.text(1868, y, vals[i], 17, TEXT, 'r', 'a');
    }
    p.line(1516, 482, 1868, 482, BORDER);
    p.text(1516, 498, "采集进度", 14, DIM);
    p.text(1868, 494, std::to_string((int)(app.progress * 100)) + "%", 24, TEAL, 'r', 'a');
    p.fillRRect(1516, 526, 1868, 538, 6, C(20, 38, 54));
    int bw = (int)(352 * app.progress);
    if (bw > 3) p.fillRRect(1516, 526, 1516 + bw, 538, 6, TEAL);
    p.text(1516, 548, "第 " + std::to_string(slice_no) + " / 24 层", 13, DIM);
    p.text(1868, 548, std::to_string((int)(app.progress * 256)) + " / 256", 13, TEXT, 'r', 'a');
    p.line(1516, 572, 1868, 572, BORDER);
    const char* res[] = {"SAR", "梯度温度", "磁体温度", "氦液位", "冷却状态", "网络"};
    const char* rv[] = {"2.1 W/kg", "41.2 °C", "4.21 K", "78 %", "正常", "已连接"};
    QColor rc[] = {OK, WARN, TEXT, TEAL, OK, OK};
    for (int i = 0; i < 6; ++i) {
        p.text(1516, 588 + i * 28, res[i], 14, DIM);
        p.text(1868, 588 + i * 28, rv[i], 15, rc[i], 'r', 'a');
    }
    p.text(1516, 760, "序列状态：采集进行中", 13, DIM);

    // bottom
    p.strokeRRect(28, 836, 1892, 1052, 14, BORDER, 1, PANEL);
    p.text(52, 856, "检查流程", 14, DIM);
    const char* steps[] = {"登记", "定位", "扫描", "重建", "完成"};
    int current = app.scanning ? 2 : 1;
    if (app.progress >= 0.965) current = 3;
    for (int i = 0; i < 5; ++i) {
        int x = 120 + i * 180;
        bool active = i <= current;
        if (i < 4) p.line(x + 24, 922, x + 156, 922, i < current ? TEAL : C(30, 50, 68), 4);
        p.fillCircle(x, 922, 22, active ? TEAL : C(38, 60, 80));
        p.fillCircle(x, 922, 20, C(9, 22, 34));
        if (i < current) {
            p.line(x - 8, 922, x - 2, 928, TEAL, 4);
            p.line(x - 2, 928, x + 10, 914, TEAL, 4);
        } else if (i == current) p.fillCircle(x, 922, 8, TEAL);
        else p.fillCircle(x, 922, 5, C(38, 60, 80));
        p.text(x, 958, steps[i], 16, active ? TEXT : MUTED, 'm', 'a');
    }
    p.strokeRRect(1200, 848, 1864, 1020, 12, C(30, 58, 82), 1, PANEL2);
    p.text(1228, 862, "Loadware", 26, TEXT, 'l', 'a', true);
    p.text(1228, 900, "软件包校验 · 安装 · 回滚", 13, DIM);
    p.text(1228, 930, "当前版本", 13, DIM);
    p.text(1320, 928, app.version, 16, TEAL, 'l', 'm');
    p.strokeRRect(1740, 864, 1836, 912, 10, C(30, 110, 100), 1, C(12, 44, 44));
    p.text(1788, 888, "打开 F4", 15, TEAL, 'm', 'm');
    p.line(52, 1030, 1868, 1030, BORDER);
    p.fillCircle(68, 1042, 3, app.scanning ? OK : WARN);
    p.text(80, 1042, app.scanning ? "系统就绪 · 冷却正常 · 氦液位 78% · SAR 2.1 W/kg · 梯度 41°C"
                                  : "扫描已暂停 · 冷却正常 · 氦液位 78% · 等待操作员确认", 13, DIM);
    p.text(1864, 1042, fmtTime(), 13, MUTED, 'r', 'm');
}

void drawWorklist(QPainter& qp, const QString& family, AppState& app) {
    Painter p(qp, family, EMPTY_IMAGE);
    background(qp);
    header(p, "检查工作列表", "患者排程 · 检查状态 · 快速开始", false);
    clockLine(p);
    p.text(40, 106, "今日检查", 36, TEXT, 'l', 'a', true);
    p.text(40, 152, "2024-12-02 · 3 号检查室 · 共 6 例", 14, DIM);
    int pending = 0;
    for (auto& x : app.patients) if (x.status == "待检查" || x.status == "急诊") pending++;
    p.strokeRRect(1480, 112, 1880, 160, 24, C(26, 78, 78), 1, C(9, 30, 36));
    p.fillCircle(1504, 136, 5, OK);
    p.text(1518, 136, "今日 " + std::to_string(app.patients.size()) + " 例 · 待检查 " + std::to_string(pending), 16, TEXT, 'l', 'm');

    p.strokeRRect(28, 184, 1360, 1000, 14, BORDER, 1, PANEL);
    const char* cols[] = {"状态", "姓名", "性别/年龄", "检查号", "检查部位 / 协议", "预约时间", "房间"};
    int cx[] = {52, 180, 360, 500, 760, 1080, 1220};
    for (int i = 0; i < 7; ++i) p.text(cx[i], 210, cols[i], 13, DIM);
    p.line(52, 232, 1336, 232, BORDER);
    p.line(52, 960, 1336, 960, BORDER);
    p.text(52, 976, "F1 工作列表    F2 扫描    F3 服务    F4 Loadware    Enter 开始检查", 13, DIM);

    for (int i = 0; i < (int)app.patients.size() && i < 6; ++i) {
        auto& pat = app.patients[i];
        int y = 252 + i * 100;
        bool sel = (i == app.worklist_sel);
        if (sel) p.strokeRRect(40, y, 1348, y + 88, 10, C(24, 92, 86), 1, C(11, 40, 46));
        QColor sc = pat.status == "检查中" ? TEAL : pat.status == "待检查" ? WARN :
                      pat.status == "已完成" ? OK : DANGER;
        p.strokeRRect(56, y + 26, 144, y + 58, 16, sc, 1, C(12, 30, 38));
        p.text(100, y + 42, pat.status, 13, sc, 'm', 'm');
        p.text(180, y + 16, pat.name, 22, sel ? TEXT : C(200, 216, 230), 'l', 'a', sel);
        p.text(360, y + 20, pat.sex + " / " + std::to_string(pat.age) + " 岁", 16, DIM);
        p.text(500, y + 20, pat.id, 15, C(180, 205, 220));
        p.text(760, y + 16, pat.exam, 16, sel ? TEXT : C(200, 216, 230));
        p.text(760, y + 46, pat.protocol, 13, MUTED);
        p.text(1080, y + 20, pat.time, 15, DIM);
        p.text(1220, y + 20, pat.room, 15, DIM);
    }

    p.strokeRRect(1384, 184, 1892, 1000, 14, BORDER, 1, PANEL);
    p.text(1408, 204, "患者详情", 18, C(145, 180, 202), 'l', 'a', true);
    p.line(1408, 232, 1868, 232, BORDER);
    if (!app.patients.empty()) {
        auto& pat = app.patients[std::min(app.worklist_sel, (int)app.patients.size() - 1)];
        p.text(1408, 248, pat.name, 30, TEXT, 'l', 'a', true);
        p.strokeRRect(1600, 252, 1688, 286, 17, C(30, 92, 84), 1, C(18, 48, 44));
        p.text(1644, 269, pat.type, 13, TEAL, 'm', 'm');
        const char* lab[] = {"检查号", "性别/年龄", "检查部位", "扫描协议", "预约时间", "体重/体位"};
        std::string val[] = {pat.id, pat.sex + " / " + std::to_string(pat.age) + " 岁", pat.exam,
                             pat.protocol, pat.time + " · " + pat.room, pat.weight + " / " + pat.posture};
        for (int i = 0; i < 6; ++i) {
            p.text(1408, 312 + i * 38, lab[i], 13, DIM);
            p.text(1520, 311 + i * 38, val[i], 16, TEXT);
        }
        p.text(1408, 600, "临床指征", 14, DIM);
        p.text(1408, 626, pat.indication, 14, C(170, 192, 210));
        p.text(1408, 706, "安全检查", 14, DIM);
        const char* checks[] = {"金属植入物筛查", "听力保护", "对比剂过敏史", "生命体征监护"};
        for (int i = 0; i < 4; ++i) {
            p.text(1408, 730 + i * 24, "√", 13, TEAL);
            p.text(1428, 730 + i * 24, checks[i], 12, C(150, 174, 192));
        }
        if (pat.status == "已完成") {
            p.fillRRect(1408, 820, 1620, 880, 10, C(18, 28, 40));
            p.text(1514, 850, "已完成", 18, MUTED, 'm', 'm');
        } else {
            p.strokeRRect(1408, 820, 1620, 880, 10, C(34, 122, 108), 1, C(15, 62, 58));
            p.text(1514, 850, "开始检查", 18, TEAL, 'm', 'm');
        }
        p.strokeRRect(1640, 820, 1868, 880, 10, BORDER, 1, PANEL);
        p.text(1754, 850, "返回", 18, C(176, 198, 214), 'm', 'm');
    }
}

void drawService(QPainter& qp, const QString& family, AppState& app) {
    Painter p(qp, family, EMPTY_IMAGE);
    background(qp);
    header(p, "系统服务", "磁体 / 冷头 / 梯度 / 射频 / 软件版本", false);
    clockLine(p);
    p.text(40, 106, "系统状态", 36, TEXT, 'l', 'a', true);
    p.text(40, 152, "运行 12 天 4 小时 · 3 号检查室", 14, DIM);
    int warns = 0;
    for (auto& a : app.alarms) if (a.level == "警告") warns++;
    p.strokeRRect(1540, 112, 1880, 160, 24, C(26, 78, 78), 1, C(9, 30, 36));
    p.fillCircle(1564, 136, 5, warns ? WARN : OK);
    p.text(1578, 136, warns ? ("系统正常 · " + std::to_string(warns) + " 条警告") : "系统正常",
           16, warns ? WARN : OK, 'l', 'm');

    const char* titles[] = {"磁体温度", "氦液位", "冷头 / 压缩机", "梯度温度", "射频系统", "网络 / DICOM"};
    int boxes[][4] = {{28, 184, 620, 360}, {640, 184, 1232, 360}, {1252, 184, 1892, 360},
                      {28, 384, 620, 560}, {640, 384, 1232, 560}, {1252, 384, 1892, 560}};
    for (int i = 0; i < 6; ++i) {
        p.strokeRRect(boxes[i][0], boxes[i][1], boxes[i][2], boxes[i][3], 14, BORDER, 1, PANEL);
        p.text(boxes[i][0] + 24, boxes[i][1] + 20, titles[i], 15, DIM);
    }
    auto bar = [&](int x, int y, int w, double ratio, QColor col) {
        p.fillRRect(x, y, x + w, y + 12, 6, C(20, 38, 54));
        if (ratio > 0.02) p.fillRRect(x, y, x + (int)(w * std::min(1.0, ratio)), y + 12, 6, col);
    };
    p.text(52, 236, "4.21", 40, TEXT);
    p.text(170, 258, "K", 20, TEAL);
    p.text(52, 296, "目标 4.20 K · 稳定", 13, DIM);
    bar(52, 324, 520, 4.21 / 5.0, TEAL);

    p.text(664, 236, "78", 40, WARN);
    p.text(752, 258, "%", 20, WARN);
    p.text(664, 296, "建议 ≥ 80% · 请安排补液", 13, WARN);
    bar(664, 324, 520, 0.78, WARN);

    p.fillCircle(1290, 250, 10, OK);
    p.text(1314, 228, "正常", 34, OK);
    p.text(1276, 292, "冷头运行 12 天 · 无异常", 13, DIM);
    p.text(1276, 320, "振动 0.8 um · 水温 22 C", 13, DIM);

    p.text(52, 436, "41.2", 40, WARN);
    p.text(170, 458, "°C", 20, WARN);
    p.text(52, 496, "阈值 45 C · 接近上限", 13, WARN);
    bar(52, 524, 520, 41.2 / 50.0, WARN);

    p.fillCircle(664, 450, 10, OK);
    p.text(688, 428, "正常", 34, OK);
    p.text(664, 492, "RF 功率 0 W · 待机", 13, DIM);
    p.text(664, 520, "SAR 2.1 W/kg · 线圈 头线圈", 13, DIM);

    p.fillCircle(1276, 450, 10, OK);
    p.text(1300, 428, "已连接", 34, OK);
    p.text(1276, 492, "eth0 192.168.1.50 · PACS 在线", 13, DIM);
    p.text(1276, 520, "DICOM AE: MR8000 · 队列 0", 13, DIM);

    p.strokeRRect(28, 584, 1100, 1000, 14, BORDER, 1, PANEL);
    p.text(52, 604, "报警与事件", 18, C(145, 180, 202), 'l', 'a', true);
    p.line(52, 632, 1076, 632, BORDER);
    for (int i = 0; i < (int)app.alarms.size() && i < 4; ++i) {
        auto& a = app.alarms[i];
        QColor col = a.level == "警告" ? WARN : a.level == "提示" ? TEAL : DIM;
        int y = 652 + i * 78;
        p.fillCircle(64, y + 10, 4, col);
        p.text(80, y, a.time, 13, MUTED);
        p.text(140, y - 1, a.level, 13, col);
        p.text(200, y - 1, a.text, 15, C(190, 210, 225));
    }

    p.strokeRRect(1120, 584, 1892, 1000, 14, BORDER, 1, PANEL);
    p.text(1144, 604, "软件版本", 18, C(145, 180, 202), 'l', 'a', true);
    p.strokeRRect(1660, 596, 1868, 640, 10, C(30, 110, 100), 1, C(12, 44, 44));
    p.text(1764, 618, "Loadware F4", 13, TEAL, 'm', 'm');
    p.line(1144, 828, 1868, 828, BORDER);
    p.text(1144, 842, "系统日志", 14, DIM);

    auto activeVer = [&](const std::string& name, const std::string& fallback) {
        for (auto& pkg : app.pkgs) if (pkg.name == name && pkg.active) return pkg.version;
        for (auto& pkg : app.pkgs) if (pkg.name == name) return pkg.version;
        return fallback;
    };
    const char* lab[] = {"主控台", "梯度固件", "序列包", "重建引擎"};
    const char* nm[] = {"mr-console", "gradient-fw", "mr-seq-epi", "mr-recon"};
    std::string ver[] = {app.version, activeVer("gradient-fw", "—"), activeVer("mr-seq-epi", "—"),
                         activeVer("mr-recon", "—")};
    for (int i = 0; i < 4; ++i) {
        int y = 658 + i * 42;
        p.text(1144, y, lab[i], 14, DIM);
        p.text(1260, y, nm[i], 15, C(190, 210, 225));
        p.text(1490, y, "v" + ver[i], 15, TEAL);
        bool isActive = false;
        for (auto& pkg : app.pkgs) if (pkg.name == nm[i] && pkg.active) isActive = true;
        p.text(1868, y, isActive ? "已激活" : "已安装", 13, MUTED, 'r', 'a');
    }
    for (int i = 0; i < (int)app.logs.size() && i < 5; ++i)
        p.text(1144, 876 + i * 22, app.logs[i], 12, C(150, 172, 190));
}

void drawLoadware(QPainter& qp, const QString& family, AppState& app) {
    Painter p(qp, family, EMPTY_IMAGE);
    background(qp);
    header(p, "Loadware", "MRI 软件包加载器 · 校验 / 安装 / 激活 / 回滚", false);
    clockLine(p);
    p.text(40, 106, "软件包管理", 36, TEXT, 'l', 'a', true);
    p.text(40, 152, "仓库位于 /opt/mr-hmi/loadware/repo，安装后按版本原子切换", 14, DIM);
    p.strokeRRect(1580, 112, 1880, 160, 24, C(26, 78, 78), 1, C(9, 30, 36));
    p.fillCircle(1604, 136, 5, app.installing ? WARN : OK);
    p.text(1618, 136, app.installing ? ("安装中 " + std::to_string(app.lw_pct) + "%") : "就绪",
           17, app.installing ? WARN : OK, 'l', 'm');

    p.strokeRRect(28, 184, 980, 1052, 14, BORDER, 1, PANEL);
    p.text(52, 204, "软件包仓库", 18, C(145, 180, 202), 'l', 'a', true);
    p.text(52, 232, "/opt/mr-hmi/loadware/repo", 12, MUTED);
    const char* cols[] = {"名称", "版本", "类型", "大小", "状态"};
    int cx[] = {52, 400, 520, 680, 910};
    for (int i = 0; i < 5; ++i) p.text(cx[i], 264, cols[i], 13, DIM, i == 4 ? 'r' : 'l');
    p.line(52, 284, 956, 284, BORDER);
    p.line(52, 960, 956, 960, BORDER);
    p.text(52, 980, "F1 工作列表    F2 扫描    F3 服务    F4 Loadware    Enter 安装", 12, DIM);

    for (int i = 0; i < (int)app.pkgs.size() && i < 6; ++i) {
        auto& pkg = app.pkgs[i];
        int y = 300 + i * 92;
        bool sel = (i == app.pkg_sel);
        if (sel) p.strokeRRect(40, y, 968, y + 80, 10, C(24, 92, 86), 1, C(11, 40, 46));
        p.text(56, y + 12, pkg.name, 22, sel ? TEXT : C(200, 216, 230), 'l', 'a', sel);
        p.text(56, y + 44, pkg.file, 10, MUTED);
        p.text(400, y + 12, pkg.version, 18, C(180, 205, 220));
        if (pkg.installed) p.text(400, y + 44, "已部署", 11, MUTED);
        p.text(520, y + 12, pkg.kind, 16, DIM);
        p.text(680, y + 14, pkg.size, 13, MUTED);
        QColor sc = pkg.status == "已激活" ? OK : pkg.status == "已安装" ? TEAL :
                      pkg.status == "校验失败" ? DANGER : DIM;
        p.text(910, y + 12, pkg.status, 16, sc, 'r', 'a');
    }

    p.strokeRRect(1000, 184, 1892, 1052, 14, BORDER, 1, PANEL);
    p.text(1024, 204, "软件包详情", 18, C(145, 180, 202), 'l', 'a', true);
    p.line(1024, 232, 1868, 232, BORDER);
    if (!app.pkgs.empty()) {
        auto& pkg = app.pkgs[std::min(app.pkg_sel, (int)app.pkgs.size() - 1)];
        p.text(1024, 248, pkg.name, 34, TEXT, 'l', 'a', true);
        p.text(1024, 292, "v" + pkg.version, 17, TEAL);
        p.strokeRRect(1210, 282, 1310, 316, 17, C(30, 92, 84), 1, C(18, 48, 44));
        p.text(1260, 299, pkg.kind, 14, TEAL, 'm', 'm');
        QColor sc = pkg.status == "已激活" ? OK : pkg.status == "已安装" ? TEAL :
                      pkg.status == "校验失败" ? DANGER : DIM;
        p.text(1868, 292, pkg.status, 16, sc, 'r', 'm');
        p.text(1024, 332, pkg.desc, 14, C(190, 210, 225));
        p.text(1024, 416, "更新说明", 15, DIM);
        p.text(1024, 442, pkg.notes, 14, C(166, 190, 208));
        p.text(1024, 566, "平台", 13, MUTED);
        p.text(1076, 566, "aarch64", 13, DIM);
        p.text(1200, 566, "校验", 13, MUTED);
        p.text(1250, 566, pkg.valid ? "SHA256 通过" : "校验失败", 13, pkg.valid ? OK : DANGER);
        p.text(1024, 594, "文件", 13, MUTED);
        p.text(1076, 594, pkg.file, 12, DIM);

        bool canInstall = pkg.valid && !pkg.active && !app.installing;
        bool canRollback = !app.installing;
        if (canInstall) {
            p.strokeRRect(1024, 632, 1200, 688, 8, C(34, 122, 108), 1, C(15, 62, 58));
            p.text(1112, 660, "安装", 18, TEAL, 'm', 'm');
        } else {
            p.fillRRect(1024, 632, 1200, 688, 8, C(18, 28, 40));
            p.text(1112, 660, "安装", 18, MUTED, 'm', 'm');
        }
        if (canRollback) p.strokeRRect(1216, 632, 1380, 688, 8, C(34, 90, 82), 1, PANEL);
        else p.fillRRect(1216, 632, 1380, 688, 8, C(18, 28, 40));
        p.text(1298, 660, "回滚", 18, canRollback ? TEAL : MUTED, 'm', 'm');
        p.strokeRRect(1396, 632, 1560, 688, 8, BORDER2, 1, PANEL);
        p.text(1478, 660, "校验", 18, C(176, 198, 214), 'm', 'm');

        if (app.installing) {
            p.fillRRect(1024, 712, 1868, 724, 6, C(20, 38, 54));
            int w = (int)(844 * app.lw_pct / 100.0);
            if (w > 3) p.fillRRect(1024, 712, 1024 + w, 724, 6, WARN);
            p.text(1024, 736, app.lw_phase + " · " + std::to_string(app.lw_pct) + "%", 14, WARN);
        } else if (!app.last_result.empty()) {
            p.fillRRect(1024, 712, 1868, 724, 6, OK);
            p.text(1024, 736, app.last_result, 14, OK);
        } else {
            p.text(1024, 736, "Enter 安装并激活 · R 回滚到上一版本", 13, MUTED);
        }
    }
    p.strokeRRect(1024, 770, 1868, 1016, 10, BORDER, 1, C(5, 10, 18));
    p.text(1036, 780, "操作日志", 12, DIM);
    for (int i = 0; i < (int)app.logs.size() && i < 7; ++i)
        p.text(1036, 808 + i * 24, app.logs[app.logs.size() - 1 - i], 12, C(150, 172, 190));
}

