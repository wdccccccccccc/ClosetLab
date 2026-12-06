#include "MainWindow.h"
#include "data/Catalog.h"
#include <QApplication>
#include <QFile>

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    app.setApplicationName("ClosetLab");
    app.setStyle("Fusion");
    QFile style(":/styles/main.qss");
    if (style.open(QIODevice::ReadOnly)) {
        app.setStyleSheet(QString::fromUtf8(style.readAll()));
    }
    Catalog catalog;
    MainWindow window(catalog);
    window.show();
    return app.exec();
}
