#include "MainWindow.h"
#include "data/Catalog.h"
#include <QApplication>
#include <QFile>
#include <QDir>
#include <QSettings>

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    app.setApplicationName("ClosetLab");
    app.setStyle("Fusion");
    QFile style(":/styles/main.qss");
    if (style.open(QIODevice::ReadOnly)) {
        app.setStyleSheet(QString::fromUtf8(style.readAll()));
    }
    const QString dataRoot = qEnvironmentVariable("CLOSETLAB_DATA_DIR");
    if (!dataRoot.isEmpty()) {
        if (!QDir::isAbsolutePath(dataRoot) || !QDir().mkpath(dataRoot)) return 1;
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, dataRoot);
        QSettings::setPath(QSettings::IniFormat, QSettings::SystemScope, dataRoot);
    }
    Catalog catalog(dataRoot);
    MainWindow window(catalog);
    window.show();
    return app.exec();
}
