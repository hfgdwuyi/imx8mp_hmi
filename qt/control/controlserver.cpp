#include "control/controlserver.h"
#include "core/appstate.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <sstream>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

static const char* kSocketPath = "/run/mr-hmi-qt.sock";

ControlServer::ControlServer(AppState& app, ScreenFn screen, ShotFn shot)
    : app_(app), screen_(std::move(screen)), shot_(std::move(shot)) {}

ControlServer::~ControlServer() { stop(); }

void ControlServer::start() {
    if (running_) return;
    int srv = socket(AF_UNIX, SOCK_STREAM, 0);
    if (srv < 0) return;
    sockaddr_un addr; memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, kSocketPath, sizeof(addr.sun_path) - 1);
    unlink(kSocketPath);
    if (bind(srv, (sockaddr*)&addr, sizeof(addr)) < 0) { close(srv); return; }
    chmod(kSocketPath, 0660);
    listen(srv, 8);
    srv_ = srv;
    running_ = true;
    thread_ = std::thread([this]() { run(); });
}

void ControlServer::stop() {
    if (!running_.exchange(false)) {
        if (thread_.joinable()) thread_.join();
        return;
    }
    if (srv_ >= 0) {
        shutdown(srv_, SHUT_RDWR);
        close(srv_);
        srv_ = -1;
    }
    if (thread_.joinable()) thread_.join();
    unlink(kSocketPath);
}

void ControlServer::run() {
    while (running_) {
        int c = accept(srv_, nullptr, nullptr);
        if (c < 0) break;
        char buf[1024] = {0};
        ssize_t n = read(c, buf, sizeof(buf) - 1);
        std::string resp = "ERR\n";
        if (n > 0) {
            buf[n] = 0;
            std::istringstream is(buf);
            std::string cmd; is >> cmd;
            if (cmd == "screen") {
                std::string s; is >> s;
                if (s == "scan" || s == "worklist" || s == "service" || s == "loadware") {
                    if (screen_) screen_(s);
                    resp = "OK screen=" + s + "\n";
                }
            } else if (cmd == "select_patient") {
                int i = 0; is >> i;
                std::lock_guard<std::mutex> lk(app_.mtx);
                if (i >= 0 && i < (int)app_.patients.size()) { app_.worklist_sel = i; resp = "OK\n"; }
            } else if (cmd == "start_exam") {
                app_.startExam();
                if (screen_) screen_("scan");
                resp = "OK\n";
            } else if (cmd == "select") {
                int i = 0; is >> i;
                std::lock_guard<std::mutex> lk(app_.mtx);
                if (i >= 0 && i < (int)app_.pkgs.size()) { app_.pkg_sel = i; resp = "OK\n"; }
            } else if (cmd == "install") {
                app_.installSelected(); resp = "OK started\n";
            } else if (cmd == "rollback") {
                app_.rollbackSelected(); resp = "OK started\n";
            } else if (cmd == "progress") {
                double v = 0; is >> v;
                std::lock_guard<std::mutex> lk(app_.mtx);
                app_.progress = std::max(0.0, std::min(1.0, v)); resp = "OK\n";
            } else if (cmd == "shot") {
                std::string p; is >> p;
                if (shot_) shot_(p);
                resp = "OK\n";
            } else if (cmd == "status") {
                std::lock_guard<std::mutex> lk(app_.mtx);
                resp = "OK screen=" + app_.screen + " patient=" + app_.patient.name + " version=" + app_.version + "\n";
            } else if (cmd == "quit") {
                app_.quit = true; resp = "OK\n";
            }
        }
        (void)::write(c, resp.c_str(), resp.size());
        close(c);
    }
}
