# MR-8000 HMI -- C++/FreeType 版本

直接写 `/dev/fb0`，FreeType 渲染中文，libjpeg 载入定位像；四页功能与 Qt 版一致。
Loadware 后端复用 `src/loadware.py`。

## 构建

```bash
cd cpp
make
```

板端：

```bash
scp cpp/main.cpp cpp/Makefile imx8mp:/opt/mr-hmi/cpp/
ssh imx8mp 'cd /opt/mr-hmi/cpp && make -j4'
```

## 运行

C++ 版直接占用 fb0，需要先停 Qt/Weston：

```bash
systemctl stop mr-hmi-qt
pkill -x weston
cd /opt/mr-hmi/cpp
setsid ./mr-hmi-cpp --fps 15 --screen scan </dev/null >/tmp/cpp_run.log 2>&1 &
```

离屏截图：

```bash
./mr-hmi-cpp --screenshot /tmp/cpp_scan.ppm --screen scan
```

## 控制

```bash
python3 /opt/mr-hmi/bin/cpp_ctl.py status
python3 /opt/mr-hmi/bin/cpp_ctl.py screen worklist
python3 /opt/mr-hmi/bin/cpp_ctl.py select_patient 1
python3 /opt/mr-hmi/bin/cpp_ctl.py start_exam
python3 /opt/mr-hmi/bin/cpp_ctl.py select 3
python3 /opt/mr-hmi/bin/cpp_ctl.py install
python3 /opt/mr-hmi/bin/cpp_ctl.py rollback
```

键盘：F1–F4、Tab、Enter、↑↓、Esc。

## 恢复 Qt

```bash
pkill -x mr-hmi-cpp
systemctl start mr-hmi-qt
```
