#include "ui/hmiwindow.h"
#include "ui/pages.h"
#include "control/controlserver.h"
#include <QStackedWidget>
#include <QVBoxLayout>
#include <QFrame>
#include <QPainter>
#include <QKeyEvent>
#include <QThread>
#include <QMetaObject>
#include <QCoreApplication>
#include <algorithm>

class Page : public QWidget {
public:
    Page(AppState& app, const QString& family, const QImage& phantom)
        : app_(app), family_(family), phantom_(phantom) {
        setAttribute(Qt::WA_OpaquePaintEvent);
    }
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter qp(this);
        qp.setRenderHint(QPainter::Antialiasing, true);
        qp.setRenderHint(QPainter::SmoothPixmapTransform, true);
        // The design is authored at 1920x1080; scale to the real output.
        if (width() > 0 && height() > 0)
            qp.scale(width() / 1920.0, height() / 1080.0);
        std::lock_guard<std::mutex> lk(app_.mtx);
        draw(qp);
    }
    virtual void draw(QPainter& qp) = 0;
    AppState& app_;
    const QString& family_;
    const QImage& phantom_;
};

class ScanPage : public Page {
public:
    using Page::Page;
protected:
    void draw(QPainter& qp) override { drawScan(qp, family_, phantom_, app_); }
};
class WorklistPage : public Page {
public:
    using Page::Page;
protected:
    void draw(QPainter& qp) override { drawWorklist(qp, family_, app_); }
};
class ServicePage : public Page {
public:
    using Page::Page;
protected:
    void draw(QPainter& qp) override { drawService(qp, family_, app_); }
};
class LoadwarePage : public Page {
public:
    using Page::Page;
protected:
    void draw(QPainter& qp) override { drawLoadware(qp, family_, app_); }
};

HmiWindow::HmiWindow(const QString& family, bool startControl)
    : loadware_(), app_(loadware_), family_(family), startControl_(startControl) {
    setWindowTitle("MR-8000 HMI");
    resize(1920, 1080);
    setCursor(Qt::BlankCursor);
    setFocusPolicy(Qt::StrongFocus);
    setAttribute(Qt::WA_OpaquePaintEvent);
    setWindowFlag(Qt::FramelessWindowHint, true);

    phantom_ = QImage("/opt/mr-hmi/bin/assets/mr_slice_hd.jpg");
    if (phantom_.isNull()) phantom_ = QImage("assets/mr_slice_hd.jpg");

    stack_ = new QStackedWidget(this);
    stack_->setFrameShape(QFrame::NoFrame);
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(stack_);

    pages_[0] = new WorklistPage(app_, family_, phantom_);
    pages_[1] = new ScanPage(app_, family_, phantom_);
    pages_[2] = new ServicePage(app_, family_, phantom_);
    pages_[3] = new LoadwarePage(app_, family_, phantom_);
    for (Page* p : pages_) stack_->addWidget(p);

    connect(&timer_, &QTimer::timeout, [this]() { tick(); });
    timer_.start(66);

    if (startControl_) {
        server_ = new ControlServer(
            app_,
            [this](const std::string& s) { setScreen(s); },
            [this](const std::string& p) { requestShot(p); });
        server_->start();
    }
    setScreen("scan");
}

HmiWindow::~HmiWindow() {
    delete server_;
    server_ = nullptr;
}

int HmiWindow::indexOf(const std::string& screen) {
    if (screen == "worklist") return 0;
    if (screen == "scan") return 1;
    if (screen == "service") return 2;
    if (screen == "loadware") return 3;
    return -1;
}

void HmiWindow::setScreen(const std::string& screen) {
    if (QThread::currentThread() != thread()) {
        const QString q = QString::fromStdString(screen);
        QMetaObject::invokeMethod(this, [this, q]() { setScreen(q.toStdString()); });
        return;
    }
    const int idx = indexOf(screen);
    if (idx < 0) return;
    {
        std::lock_guard<std::mutex> lk(app_.mtx);
        app_.screen = screen;
    }
    stack_->setCurrentIndex(idx);
    if (QWidget* w = stack_->currentWidget()) w->update();
}

void HmiWindow::requestShot(const std::string& path) {
    {
        std::lock_guard<std::mutex> lk(shot_mtx_);
        shot_path_ = path;
    }
    shot_req_ = true;
}

void HmiWindow::keyPressEvent(QKeyEvent* e) {
    int code = -1;
    switch (e->key()) {
        case Qt::Key_F1: code = 59; break;
        case Qt::Key_F2: code = 60; break;
        case Qt::Key_F3: code = 61; break;
        case Qt::Key_F4: code = 62; break;
        case Qt::Key_Tab: code = 15; break;
        case Qt::Key_Escape: code = 1; break;
        case Qt::Key_Return:
        case Qt::Key_Enter: code = 28; break;
        case Qt::Key_Up: code = 103; break;
        case Qt::Key_Down: code = 108; break;
        default: break;
    }
    if (code < 0) return;
    app_.onKey(code);
    std::string s;
    {
        std::lock_guard<std::mutex> lk(app_.mtx);
        s = app_.screen;
    }
    setScreen(s);
}

void HmiWindow::tick() {
    {
        std::lock_guard<std::mutex> lk(app_.mtx);
        if (app_.scanning) {
            app_.progress += 0.0009;
            if (app_.progress >= 1.0) app_.progress = 0.02;
        }
        app_.blink = ((int)(time(nullptr) * 2) % 2) == 0;
    }

    auto now = std::chrono::steady_clock::now();
    if (std::chrono::duration<double>(now - lastRefresh_).count() > 8.0) {
        lastRefresh_ = now;
        app_.refreshPackages();
    }

    if (shot_req_.exchange(false)) {
        std::string p;
        {
            std::lock_guard<std::mutex> lk(shot_mtx_);
            p = shot_path_;
        }
        grab().save(QString::fromStdString(p));
    }

    if (app_.quit) QCoreApplication::quit();
    if (QWidget* w = stack_->currentWidget()) w->update();
}
