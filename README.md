# MR-8000 MRI HMI（Qt + C++）

i.MX8MP 上的 1920×1080 磁共振 HMI。当前保留两套实现：

- `qt/`：**默认运行**，Qt 5.15 Widgets + QPainter，Wayland/Weston 全屏；
- `cpp/`：C++/FreeType 直接写 `/dev/fb0`，作为轻量备选。

Loadware 的包管理后端仍是 Python：`src/loadware.py`，两套 UI 共用。
Python 不再提供 HMI 页面。

## 目录

```text
qt/                     Qt Widgets HMI（core/control/ui 分层）
qt/ARCHITECTURE.md      架构与学习路线
cpp/                    C++/FreeType HMI
src/loadware.py         Loadware 后端（校验/安装/激活/回滚）
src/assets/             定位像与字体许可
packages/               .lwpkg 演示包
tools/qt_ctl.py         Qt 控制客户端
tools/cpp_ctl.py        C++ 控制客户端
tools/board.py 等        板端串口/调试工具
screenshots/            Qt 实际运行截图
```

## Qt 代码结构

```text
qt/main.cpp                  QApplication / 字体 / 启动参数
qt/core/appstate.*           状态、患者流程、安装/回滚编排
qt/core/loadware_service.*   LoadwareService 接口 + Python 实现
qt/control/controlserver.*   Unix socket 控制通道
qt/ui/hmiwindow.*            QStackedWidget + 页面 + QTimer
qt/ui/pages.*                四页 QPainter 绘制
qt/ui/painter.h              颜色/字体/QPainter 适配
qt/weston.ini                HDMI-A-1 强制 1920x1080@60
```

详细设计见 [qt/ARCHITECTURE.md](qt/ARCHITECTURE.md)。

## 构建

当前是板端原生编译（`g++ 9.2` + Qt 5.15）：

```bash
cd qt && make -j4      # 约 32 秒
cd cpp && make -j4     # 约 27 秒
```

主机交叉编译尚未启用；工程变大后建议使用与镜像匹配的 Yocto SDK。

## 运行

默认 systemd 服务：

```bash
systemctl status mr-hmi-qt --no-pager
systemctl restart mr-hmi-qt
```

`mr-hmi-qt.service` 调用 `/opt/mr-hmi/bin/start-qt-hmi.sh`：

```text
等待 HDMI 出现 1920x1080
  -> 启动 Weston（tty7 / wayland-0）
  -> 启动 Qt 全屏
  -> Qt 退出后 systemd 自动重启
```

EDID 未就绪时脚本只等待并写日志，不再启动 Python 800×600 兜底。

## 控制

```bash
python3 /opt/mr-hmi/bin/qt_ctl.py status
python3 /opt/mr-hmi/bin/qt_ctl.py screen worklist
python3 /opt/mr-hmi/bin/qt_ctl.py select_patient 1
python3 /opt/mr-hmi/bin/qt_ctl.py start_exam
python3 /opt/mr-hmi/bin/qt_ctl.py screen loadware
python3 /opt/mr-hmi/bin/qt_ctl.py select 4
python3 /opt/mr-hmi/bin/qt_ctl.py install
python3 /opt/mr-hmi/bin/qt_ctl.py shot /tmp/qt_shot.png
```

键盘：F1–F4、Tab、Enter、↑↓、Esc。

![Qt 扫描页](screenshots/qt_live_scan.png)

![Qt 工作列表](screenshots/qt_live_worklist.png)

![Qt 系统服务](screenshots/qt_live_service.png)

![Qt Loadware](screenshots/qt_live_loadware_installed.png)

## Loadware

```bash
python3 /opt/mr-hmi/bin/loadware.py list
python3 /opt/mr-hmi/bin/loadware.py status
```

当前包：

| 包 | 版本 | 类型 | 状态 |
| --- | --- | --- | --- |
| `mr-console` | 2.5.0 | 主控台 | 已激活 |
| `mr-console` | 2.4.1 | 主控台 | 已安装 |
| `mr-recon` | 1.3.0 | 重建 | 已激活 |
| `mr-seq-epi` | 1.8.2 | 序列 | 已激活 |
| `gradient-fw` | 3.1.0 | 固件 | 可安装 |

安装流程：SHA256 校验 -> staging -> `apps/<name>/<version>` -> 原子切换
`current` 软链 -> `state.json` / `journal.jsonl`。当前不会停止/重启正在运行的
服务；真实项目需要加服务编排、健康检查和自动回滚。

## 性能

| 项目 | C++/FreeType | Qt Widgets |
| --- | --- | --- |
| 内存 RSS | ~17 MB | ~50 MB + Weston ~28 MB |
| 单核 CPU | ~86% | ~44–51% |
| 帧率 | 15 fps | 15 fps |
| 输入 | 键盘 + socket | 键盘 + socket |

## HDMI / EDID

每次重启都会重新从显示器读 EDID。读到 256 字节时：

```bash
cat /sys/class/drm/card1-HDMI-A-1/edid | wc -c    # 256
cat /sys/class/drm/card1-HDMI-A-1/modes           # 包含 1920x1080
cat /sys/class/graphics/fb0/virtual_size          # 1920,1080
```

如果 EDID 是 0 字节，驱动只有 800×600 模式，启动脚本会一直等待，不会启动
错误尺寸的 UI。此时需要一次彻底断电（拔板子电源，不是 `reboot`）或给显示器
重新上电；`echo detect`、`udevadm trigger`、DRM debugfs `force` 都不能恢复
0 字节 EDID。

## C++/FreeType 备选

```bash
systemctl stop mr-hmi-qt
pkill -x weston
cd /opt/mr-hmi/cpp
setsid ./mr-hmi-cpp --fps 15 --screen scan </dev/null >/tmp/cpp_run.log 2>&1 &
```

恢复 Qt：

```bash
pkill -x mr-hmi-cpp
systemctl start mr-hmi-qt
```

## 图片来源

`src/assets/mr_slice_hd.jpg`：CC BY-SA 4.0，作者 511KeV；许可见
`src/assets/CREDITS.txt`。
