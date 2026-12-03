#include "core/appstate.h"
#include <algorithm>
#include <ctime>
#include <thread>

AppState::AppState(LoadwareService& loadware) : loadware_(loadware) {
    Patient a{"张伟", "男", "门诊", "MR20241202-0017", "头颅 · 平扫", "T2W AX", "72 kg", "仰卧",
              "09:30", "3 号", "检查中", "头痛、眩晕 3 个月，排除颅内占位。", 42};
    patients.push_back(a);
    Patient b{"李静", "女", "门诊", "MR20241202-0018", "头颅 · 增强", "T1W AX", "56 kg", "仰卧",
              "10:00", "3 号", "待检查", "垂体微腺瘤复查，增强扫描。", 35}; patients.push_back(b);
    Patient c{"王强", "男", "住院", "MR20241202-0019", "腰椎", "T2W SAG", "81 kg", "仰卧",
              "10:30", "2 号", "待检查", "腰腿痛伴下肢麻木，腰椎间盘突出。", 58}; patients.push_back(c);
    Patient d{"赵敏", "女", "门诊", "MR20241202-0020", "膝关节", "PDW SAG", "52 kg", "仰卧",
              "11:00", "1 号", "已完成", "运动后右膝疼痛，半月板损伤评估。", 29}; patients.push_back(d);
    Patient e{"陈晨", "男", "门诊", "MR20241202-0021", "头颅 · 癫痫", "FLAIR", "24 kg", "仰卧",
              "11:30", "3 号", "待检查", "发作性意识丧失 2 次，癫痫灶定位。", 7}; patients.push_back(e);
    Patient f{"刘洋", "男", "急诊", "MR20241202-0022", "腹部", "DWI", "78 kg", "仰卧",
              "13:00", "2 号", "急诊", "急性腹痛，排除胆系/胰腺病变。", 46}; patients.push_back(f);
    patient = patients[0];
    alarms = {{"警告", "02:31", "氦液位 78%，低于建议值 80%，请安排补液。"},
              {"提示", "02:28", "梯度温度 41.2°C，接近阈值 45°C。"},
              {"信息", "02:20", "Loadware 安装 mr-console 2.5.0 成功。"},
              {"信息", "02:13", "HMI 启动，显示输出 1920×1080。"}};
    logs = {"02:31 氦液位低于建议值", "02:28 梯度温度 41.2°C",
            "02:20 Loadware mr-console 2.5.0 成功", "02:13 HMI 启动", "02:13 HDMI 1920x1080"};
    refreshPackages();
}

void AppState::log(const std::string& s) {
    time_t t = time(nullptr); struct tm m; localtime_r(&t, &m);
    char b[16]; strftime(b, sizeof(b), "%H:%M:%S", &m);
    logs.push_back(std::string(b) + " " + s);
    if (logs.size() > 40) logs.erase(logs.begin());
}

void AppState::startExam() {
    std::lock_guard<std::mutex> lk(mtx);
    if (patients.empty()) return;
    patient = patients[worklist_sel];
    patients[worklist_sel].status = "检查中";
    if (patient.protocol == "T1W AX") proto = 0;
    else if (patient.protocol == "T2W AX") proto = 1;
    else if (patient.protocol == "FLAIR") proto = 2;
    else if (patient.protocol == "DWI") proto = 3;
    screen = "scan";
    scanning = true;
    log("开始检查: " + patient.name + " " + patient.exam);
}

void AppState::refreshPackages() {
    std::vector<Pkg> tmp = loadware_.list();
    std::lock_guard<std::mutex> lk(mtx);
    pkgs.swap(tmp);
    if (pkg_sel >= (int)pkgs.size()) pkg_sel = std::max(0, (int)pkgs.size() - 1);
    version = "—";
    for (auto& p : pkgs) if (p.name == "mr-console" && p.active) version = p.version;
    if (version == "—") for (auto& p : pkgs) if (p.active) version = p.version;
}

void AppState::installSelected() {
    std::string file, label;
    {
        std::lock_guard<std::mutex> lk(mtx);
        if (installing || pkgs.empty()) return;
        Pkg& p = pkgs[std::min(pkg_sel, (int)pkgs.size() - 1)];
        file = p.file; label = p.name + " " + p.version;
        installing = true; lw_pct = 0; lw_phase = "校验"; last_result.clear();
        log("开始安装 " + label);
    }
    std::thread([this, file, label]() {
        std::string err;
        bool ok = loadware_.install(file, &err);
        {
            std::lock_guard<std::mutex> lk(mtx);
            installing = false; lw_pct = 100; lw_phase = "完成";
            last_result = ok ? ("已激活 " + label) : ("安装失败: " + err);
            log(ok ? ("安装成功 " + label) : ("安装失败 " + label));
        }
        refreshPackages();
    }).detach();
}

void AppState::rollbackSelected() {
    std::string name;
    {
        std::lock_guard<std::mutex> lk(mtx);
        if (installing || pkgs.empty()) return;
        name = pkgs[std::min(pkg_sel, (int)pkgs.size() - 1)].name;
        installing = true; lw_pct = 0; lw_phase = "回滚";
        log("请求回滚 " + name);
    }
    std::thread([this, name]() {
        std::string err;
        bool ok = loadware_.rollback(name, &err);
        {
            std::lock_guard<std::mutex> lk(mtx);
            installing = false; lw_pct = 100; lw_phase = "完成";
            last_result = ok ? ("已回滚 " + name) : ("回滚失败: " + err);
            log(ok ? ("回滚成功 " + name) : ("回滚失败 " + name));
        }
        refreshPackages();
    }).detach();
}

void AppState::onKey(int code) {
    static const char* order[] = {"worklist", "scan", "service", "loadware"};
    if (code == 59) { std::lock_guard<std::mutex> lk(mtx); screen = "worklist"; return; }
    if (code == 60) { std::lock_guard<std::mutex> lk(mtx); screen = "scan"; return; }
    if (code == 61) { std::lock_guard<std::mutex> lk(mtx); screen = "service"; return; }
    if (code == 62) { std::lock_guard<std::mutex> lk(mtx); screen = "loadware"; return; }
    if (code == 1)  { std::lock_guard<std::mutex> lk(mtx); screen = "scan"; return; }
    if (code == 15) {
        std::lock_guard<std::mutex> lk(mtx);
        int idx = 0;
        for (int i = 0; i < 4; ++i) if (screen == order[i]) idx = i;
        screen = order[(idx + 1) % 4];
        return;
    }
    if (code == 103 || code == 108) {
        std::lock_guard<std::mutex> lk(mtx);
        int delta = (code == 103) ? -1 : 1;
        if (screen == "worklist") worklist_sel = std::max(0, std::min((int)patients.size() - 1, worklist_sel + delta));
        else if (screen == "scan") proto = std::max(0, std::min(3, proto + delta));
        else if (screen == "loadware") pkg_sel = std::max(0, std::min((int)pkgs.size() - 1, pkg_sel + delta));
        return;
    }
    if (code == 28) {
        std::string s;
        { std::lock_guard<std::mutex> lk(mtx); s = screen; }
        if (s == "worklist") startExam();
        else if (s == "scan") { std::lock_guard<std::mutex> lk(mtx); scanning = !scanning; }
        else if (s == "service") { std::lock_guard<std::mutex> lk(mtx); screen = "loadware"; }
        else if (s == "loadware") installSelected();
    }
}
