#pragma once
#include "core/types.h"
#include "core/loadware_service.h"
#include <atomic>
#include <mutex>
#include <string>
#include <vector>

// Domain/UI state. No QWidget, no socket, no shell commands.
class AppState {
public:
    explicit AppState(LoadwareService& loadware);

    std::mutex mtx;
    std::atomic<bool> quit{false};
    std::string screen = "scan";

    std::vector<Patient> patients;
    Patient patient;
    int worklist_sel = 0, proto = 1, pkg_sel = 0;
    bool scanning = true, blink = true, installing = false;
    double progress = 0.68;
    int lw_pct = 0;
    std::string lw_phase = "准备", last_result, version = "—";
    std::vector<Pkg> pkgs;
    std::vector<Alarm> alarms;
    std::vector<std::string> logs;

    void startExam();
    void refreshPackages();
    void installSelected();
    void rollbackSelected();
    void onKey(int code);
    void log(const std::string& s);

private:
    LoadwareService& loadware_;
};
