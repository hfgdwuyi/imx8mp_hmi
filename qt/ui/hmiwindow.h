#pragma once
#include <QWidget>
#include <QImage>
#include <QString>
#include <QTimer>
#include <atomic>
#include <chrono>
#include <mutex>
#include <string>
#include "core/appstate.h"
#include "core/loadware_service.h"

class QStackedWidget;
class ControlServer;
class Page;

class HmiWindow : public QWidget {
public:
    explicit HmiWindow(const QString& family, bool startControl = true);
    ~HmiWindow() override;

    AppState& state() { return app_; }
    void setScreen(const std::string& screen);
    void requestShot(const std::string& path);

protected:
    void keyPressEvent(QKeyEvent* e) override;

private:
    void tick();
    static int indexOf(const std::string& screen);

    PythonLoadwareService loadware_;
    AppState app_;
    QImage phantom_;
    QString family_;
    QStackedWidget* stack_ = nullptr;
    Page* pages_[4] = {nullptr, nullptr, nullptr, nullptr};
    QTimer timer_;
    ControlServer* server_ = nullptr;
    std::atomic<bool> shot_req_{false};
    std::mutex shot_mtx_;
    std::string shot_path_;
    std::chrono::steady_clock::time_point lastRefresh_ = std::chrono::steady_clock::now();
    bool startControl_ = true;
};
