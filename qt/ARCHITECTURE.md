# HMI 架构与学习方案

这份文档给“只想关注 HMI 架构和技术细节”的读者一个最小但完整的参考。
当前 Qt 版已经按这个结构落地，C++/FreeType 版保留为轻量备选。

## 1. 推荐的学习架构

```text
┌─────────────────────────────────────────────┐
│ UI 层（Qt Widgets）                          │
│  HmiWindow / QStackedWidget / Pages          │
│  只负责显示、输入、页面切换                   │
├─────────────────────────────────────────────┤
│ 应用状态层（AppState）                        │
│  患者、扫描进度、包列表、日志、互斥锁          │
├─────────────────────────────────────────────┤
│ 服务接口层（LoadwareService）                 │
│  list / install / rollback                   │
│  PythonLoadwareService / FakeLoadwareService │
├─────────────────────────────────────────────┤
│ 控制通道（ControlServer）                     │
│  Unix socket 行协议，线程隔离，回调到 UI       │
├─────────────────────────────────────────────┤
│ 平台层（Weston/Wayland/systemd/HDMI）         │
└─────────────────────────────────────────────┘
```

这不是完整的医疗设备架构，但边界清晰、代码量小，适合学习：
UI 不直接碰 shell，状态不依赖 QWidget，控制通道不依赖绘制。

## 2. 模块职责

| 模块 | 职责 | 不负责 |
| --- | --- | --- |
| `main.cpp` | QApplication、字体、参数 | 业务/绘制 |
| `HmiWindow` | QStackedWidget、QTimer、键盘、窗口 | 包管理细节 |
| `Page`/`pages.cpp` | QPainter 绘制四页 | 状态修改 |
| `AppState` | 数据、流程、线程同步 | QWidget/socket |
| `LoadwareService` | 调 Python 后端 | UI/页面 |
| `ControlServer` | socket 协议 | 绘制/写 UI |
| `Painter` | QPainter 适配/字体度量 | 业务 |

## 3. 关键设计点

### 3.1 为什么用 QStackedWidget

原来单文件在 `paintEvent` 里按 `screen` 分支绘制。现在每页是独立 QWidget：

- 页面可以单独 `update()`；
- 切页不依赖字符串分支；
- 后续可以换成 `QTableView`/`QScrollArea`/QML 页面；
- 页面生命周期由 Qt 管理。

屏幕切换统一走 `HmiWindow::setScreen()`；socket 线程调用时用
`QMetaObject::invokeMethod` 投递到 GUI 线程，避免跨线程操作 QWidget。

### 3.2 为什么抽 LoadwareService

UI 不应该知道 `python3 /opt/mr-hmi/bin/loadware.py` 这个细节。

- `LoadwareService` 是接口；
- `PythonLoadwareService` 是生产实现；
- `FakeLoadwareService` 可用于单元测试；
- 未来可换成 C++/D-Bus/HTTP 实现，不改 UI。

### 3.3 线程模型

```text
GUI 线程
  ├── QTimer::tick
  ├── Page::paintEvent
  └── setScreen / shot

ControlServer 线程
  └── accept/read -> 回调 -> invokeMethod 到 GUI

安装线程
  └── QProcess loadware.py -> 锁内更新 AppState
```

规则：

- `AppState` 的共享字段用 `mtx` 保护；
- 不在非 GUI 线程直接操作 QWidget；
- 安装/回滚不阻塞 GUI 线程；
- 页面绘制只在 GUI 线程。

### 3.4 为什么不用 QML/EGLFS

当前 BSP：

- EGLFS 报 `drmModeGetResources ... not supported`；
- 没有 linuxfb 插件；
- Wayland + Weston 可用。

Qt Widgets + QPainter 是这台板子上最稳的路径。QML 可以作为下一步，
但需要 QML 运行时模块和可用的 GPU/EGLFS 集成。

## 4. 学习路线

建议按这个顺序读代码：

1. `main.cpp`：QApplication、字体、启动模式；
2. `HmiWindow`：窗口、QStackedWidget、QTimer、键盘；
3. `Page`/`pages.cpp`：QPainter 绘制、坐标、字体度量；
4. `AppState`：状态和线程同步；
5. `LoadwareService`：接口与生产实现；
6. `ControlServer`：socket 协议、线程、回调；
7. `start-qt-hmi.sh` / `.service`：部署与启动。

## 5. 下一步练习

1. **Model/View**：把工作列表换成 `QTableView` + `QAbstractTableModel`；
2. **Fake 服务**：写 `FakeLoadwareService`，给 `AppState` 做单元测试；
3. **布局/设计 token**：把颜色、字号、间距、面板尺寸抽成常量/JSON；
4. **截图回归**：offscreen `--shot` + 基准图 diff；
5. **错误处理**：安装失败、EDID 缺失、Weston 崩溃的 UI 提示；
6. **QML/GPU**：等 BSP 的 EGLFS/GPU 可用后再评估。

## 6. 生产化提醒

- Qt 版本/BSP 固定，使用 Qt LTS，评估 LGPL/商业许可；
- UI 进程与实时采集/重建分离，走 IPC；
- Loadware 独立服务，不要让 UI 直接 `system()`；
- 加日志、健康检查、systemd watchdog；
- 医疗项目按 IEC 62304 做需求、单元/集成/UI 回归；
- 保留最小降级界面，Qt/Weston 异常时能提示。

## 7. 一句话

对本项目最合适的学习方案是：**Qt Widgets + QStackedWidget + AppState +
LoadwareService + ControlServer 的分层单体**。它足够小、能跑在真实板子上，
又把 UI、状态、服务、控制通道的边界讲清楚；QML/GPU/微服务可以以后再加。
