#pragma once
#include <atomic>
#include <functional>
#include <string>
#include <thread>

class AppState;

// Unix-socket control plane, independent of QWidget. Screen changes are
// handed back to the UI through a callback (the UI marshals to its thread).
class ControlServer {
public:
    using ScreenFn = std::function<void(const std::string&)>;
    using ShotFn = std::function<void(const std::string&)>;

    ControlServer(AppState& app, ScreenFn screen, ShotFn shot);
    ~ControlServer();

    void start();
    void stop();

private:
    void run();
    AppState& app_;
    ScreenFn screen_;
    ShotFn shot_;
    std::thread thread_;
    std::atomic<bool> running_{false};
    int srv_ = -1;
};
