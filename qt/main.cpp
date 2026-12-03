#include <QApplication>
#include <QFontDatabase>
#include <QStringList>
#include <QTimer>

#include <string>

#include "ui/hmiwindow.h"

int main(int argc, char** argv) {
    std::string screen = "scan", shot;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--screen" && i + 1 < argc) screen = argv[++i];
        else if (a == "--shot" && i + 1 < argc) shot = argv[++i];
    }

    QApplication app(argc, argv);
    app.setApplicationName("mr-hmi-qt");

    int fid = QFontDatabase::addApplicationFont("/usr/share/fonts/truetype/wqy-zenhei.ttc");
    const QStringList fams = QFontDatabase::applicationFontFamilies(fid);
    const QString family = fams.isEmpty() ? QStringLiteral("WenQuanYi Zen Hei") : fams.first();

    // Do not claim the control socket in screenshot/offscreen mode.
    HmiWindow w(family, shot.empty());
    w.setScreen(screen);

    if (!shot.empty()) {
        w.show();
        QTimer::singleShot(1200, [&]() {
            w.grab().save(QString::fromStdString(shot));
            app.quit();
        });
        return app.exec();
    }

    w.showFullScreen();
    return app.exec();
}
