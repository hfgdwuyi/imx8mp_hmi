# MR-8000 HMI -- Qt Widgets 版本

Qt 5.15 Widgets + QPainter，Weston/Wayland 全屏；四页：工作列表 / 扫描 /
系统服务 / Loadware。代码已拆成 UI、状态、Loadware 服务和控制通道四层。

## 代码结构

```text
main.cpp                     QApplication / 字体 / 启动参数
core/types.h                 Patient / Pkg / Alarm
core/appstate.h/.cpp         应用状态、患者流程、安装/回滚编排
core/loadware_service.h/.cpp LoadwareService 接口 + PythonLoadwareService
control/controlserver.h/.cpp /run/mr-hmi-qt.sock 控制通道
ui/painter.h                 颜色、字体、QPainter 适配
weston.ini                   HDMI-A-1 强制 1920x1080@60层
ui/pages.h/.cpp              四个页面的绘制函数
ui/hmiwindow.h/.cpp          QStackedWidget + 页面 + QTimer + 键盘
```

数据流：

```text
ControlServer (socket 线程)
        │  set_screen / start_exam / install / shot
        ▼
HmiWindow (GUI 线程，QStackedWidget)
        │
        ├── AppState（mutex 保护）
        └── Page::paintEvent -> pages.cpp -> QPainter
                    │
                    └── LoadwareService（接口）-> PythonLoadwareService
                                                       -> loadware.py
```

线程模型：

- GUI 线程：QStackedWidget、QTimer、QPainter；
- ControlServer 线程：accept/read，屏幕切换通过 `QMetaObject::invokeMethod`
  投递到 GUI 线程；
- 安装线程：`std::thread` + QProcess，结果回到 `AppState`（mutex）。

设计说明见 [ARCHITECTURE.md](ARCHITECTURE.md)。

## 构建

```bash
cd qt
make -j4
```

板端构建：

```bash
scp -r qt/core qt/control qt/ui qt/main.cpp qt/Makefile imx8mp:/opt/mr-hmi/qt/
ssh imx8mp 'cd /opt/mr-hmi/qt && make -j4'
```

依赖：`pkg-config Qt5Widgets`、Qt5 5.15、文泉驿字体、libqjpeg。

## 运行

systemd 默认：

```bash
systemctl status mr-hmi-qt --no-pager
systemctl restart mr-hmi-qt
```

`start-qt-hmi.sh` 优先等待 HDMI `1920x1080`（最多约 16 秒）；没有 1080p 时
使用当前 HDMI 模式，启动 Weston **kiosk-shell** + Qt。`qt/weston.ini` 显式
指定 `HDMI-A-1:1920x1080@60`，避免 Weston 继承 fb0 的 800×600。kiosk-shell
不启动 desktop-shell 面板，所以没有工具栏/桌面栏；如果 EDID 晚到，后台
watchdog 会检测到 1080p 并重启 HMI。

手工启动：

```bash
export XDG_RUNTIME_DIR=/run/user/0
export WAYLAND_DISPLAY=wayland-0
export QT_QPA_PLATFORM=wayland
systemctl stop mr-hmi-qt
pgrep -x weston >/dev/null || /usr/bin/weston --backend=drm-backend.so \
  --tty=7 --socket=wayland-0 --config=/opt/mr-hmi/qt/weston.ini --idle-time=0 --shell=kiosk-shell.so --log=/tmp/weston_qt.log &
cd /opt/mr-hmi/qt
./mr-hmi-qt --screen scan
```

## 控制

```bash
python3 /opt/mr-hmi/bin/qt_ctl.py status
python3 /opt/mr-hmi/bin/qt_ctl.py screen worklist
python3 /opt/mr-hmi/bin/qt_ctl.py select_patient 1
python3 /opt/mr-hmi/bin/qt_ctl.py start_exam
python3 /opt/mr-hmi/bin/qt_ctl.py screen loadware
python3 /opt/mr-hmi/bin/qt_ctl.py select 0
python3 /opt/mr-hmi/bin/qt_ctl.py install
python3 /opt/mr-hmi/bin/qt_ctl.py shot /tmp/qt_shot.png
```

键盘：F1–F4、Tab、Enter、↑↓、Esc。

## Loadware

Qt 只做界面和触发，`LoadwareService` 负责调用：

```bash
python3 /opt/mr-hmi/bin/loadware.py export
python3 /opt/mr-hmi/bin/loadware.py install ...
python3 /opt/mr-hmi/bin/loadware.py rollback ...
```

`FakeLoadwareService` 可以在测试中替换 `PythonLoadwareService`，不需要真实包。

## 实测

| 项目 | C++/FreeType | Qt Widgets |
| --- | --- | --- |
| 内存 RSS | ~17 MB | ~50 MB + Weston |
| 单核 CPU | ~86% | ~44–51% |
| 帧率 | 15 fps | 15 fps |
| UI 技术 | FreeType + fb0 | QPainter + Wayland |

## 切到 C++/FreeType 版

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
