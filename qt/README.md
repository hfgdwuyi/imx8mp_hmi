# MR-8000 HMI -- Qt Widgets 版本

Qt 5.15 Widgets + QPainter，运行在 Weston/Wayland 上；四页：工作列表 / 扫描 /
系统服务 / Loadware。Loadware 后端复用 `src/loadware.py`。

## 构建

```bash
cd qt
make
```

板端原生构建（当前方式）：

```bash
scp qt/main.cpp qt/Makefile imx8mp:/opt/mr-hmi/qt/
ssh imx8mp 'cd /opt/mr-hmi/qt && make -j4'
```

依赖：`pkg-config Qt5Widgets`、Qt5 5.15、文泉驿字体、libqjpeg。

## 运行

当前默认由 systemd 启动：

```bash
systemctl status mr-hmi-qt --no-pager
systemctl restart mr-hmi-qt
```

手工运行：

```bash
export XDG_RUNTIME_DIR=/run/user/0
export WAYLAND_DISPLAY=wayland-0
export QT_QPA_PLATFORM=wayland
systemctl stop mr-hmi-qt
pgrep -x weston >/dev/null || /usr/bin/weston --backend=drm-backend.so \
  --tty=7 --socket=wayland-0 --idle-time=0 --log=/tmp/weston_qt.log &
cd /opt/mr-hmi/qt
./mr-hmi-qt --screen scan
```

`start-qt-hmi.sh` 会等待 HDMI 出现 `1920x1080` 后再启动 Weston + Qt；EDID 未就绪
时只等待并写日志，不再启动 Python 800×600 兜底。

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

## Loadware

Qt 只做界面和触发，实际校验/安装/回滚由：

```bash
python3 /opt/mr-hmi/bin/loadware.py export
python3 /opt/mr-hmi/bin/loadware.py install ...
python3 /opt/mr-hmi/bin/loadware.py rollback ...
```

包仓库、state、journal 与 C++ 版共用。

## 实测

| 项目 | C++/FreeType | Qt Widgets |
| --- | --- | --- |
| 内存 RSS | ~17 MB | ~43 MB + Weston |
| 单核 CPU | ~86% | ~44–51% |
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
