#include "core/loadware_service.h"
#include <QProcess>
#include <QByteArray>
#include <QList>
#include <QStringList>
#include <QString>
#include <utility>

PythonLoadwareService::PythonLoadwareService(std::string script, std::string repo)
    : script_(std::move(script)), repo_(std::move(repo)) {}

std::vector<Pkg> PythonLoadwareService::list() {
    std::vector<Pkg> out;
    QProcess p;
    p.start(QStringLiteral("python3"),
            {QString::fromStdString(script_), QStringLiteral("export")});
    if (!p.waitForFinished(5000)) return out;
    const QByteArray data = p.readAllStandardOutput();
    for (QByteArray line : data.split('\n')) {
        line = line.trimmed();
        if (line.isEmpty()) continue;
        const QList<QByteArray> f = line.split('\t');
        if (f.size() < 9) continue;
        Pkg pkg;
        pkg.name = f[0].toStdString();
        pkg.version = f[1].toStdString();
        pkg.kind = f[2].toStdString();
        pkg.size = f[3].toStdString();
        pkg.status = f[4].toStdString();
        pkg.file = f[5].toStdString();
        pkg.active = f[6] == "1";
        pkg.installed = f[7] == "1";
        pkg.valid = f[8] == "1";
        if (f.size() > 9) pkg.desc = f[9].toStdString();
        if (f.size() > 10) pkg.notes = f[10].toStdString();
        out.push_back(std::move(pkg));
    }
    return out;
}

bool PythonLoadwareService::install(const std::string& file, std::string* error) {
    QProcess p;
    p.setProcessChannelMode(QProcess::MergedChannels);
    p.start(QStringLiteral("python3"),
            {QString::fromStdString(script_), QStringLiteral("install"),
             QString::fromStdString(repo_ + "/" + file)});
    if (!p.waitForFinished(120000)) {
        if (error) *error = "安装超时";
        return false;
    }
    if (p.exitStatus() != QProcess::NormalExit || p.exitCode() != 0) {
        if (error) *error = p.readAll().toStdString();
        return false;
    }
    return true;
}

bool PythonLoadwareService::rollback(const std::string& name, std::string* error) {
    QProcess p;
    p.setProcessChannelMode(QProcess::MergedChannels);
    p.start(QStringLiteral("python3"),
            {QString::fromStdString(script_), QStringLiteral("rollback"),
             QString::fromStdString(name)});
    if (!p.waitForFinished(60000)) {
        if (error) *error = "回滚超时";
        return false;
    }
    if (p.exitStatus() != QProcess::NormalExit || p.exitCode() != 0) {
        if (error) *error = p.readAll().toStdString();
        return false;
    }
    return true;
}
