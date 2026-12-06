#include "MainWindow.h"
#include "data/Catalog.h"
#include "pages/TodayPage.h"
#include "pages/WardrobePage.h"
#include "widgets/Sidebar.h"

#include <QAbstractButton>
#include <QApplication>
#include <QBuffer>
#include <QButtonGroup>
#include <QDebug>
#include <QDirIterator>
#include <QFile>
#include <QImageReader>
#include <QLabel>
#include <QMap>
#include <QStackedWidget>
#include <QTest>
#include <QTimer>

namespace {
void probeFormats() {
    // Independent 2x2 red Pillow-encoded fixtures; no Qt writer or file extension involved.
    const struct { const char* format; const char* base64; } samples[] = {
        {"png", "iVBORw0KGgoAAAANSUhEUgAAAAIAAAACCAIAAAD91JpzAAAAFklEQVR42mP8z8DAwMDAxMDAwMDAAAANHQEDaB7T3gAAAABJRU5ErkJggg=="},
        {"jpeg", "/9j/4AAQSkZJRgABAQAAAQABAAD/2wBDAAgGBgcGBQgHBwcJCQgKDBQNDAsLDBkSEw8UHRofHh0aHBwgJC4nICIsIxwcKDcpLDAxNDQ0Hyc5PTgyPC4zNDL/2wBDAQkJCQwLDBgNDRgyIRwhMjIyMjIyMjIyMjIyMjIyMjIyMjIyMjIyMjIyMjIyMjIyMjIyMjIyMjIyMjIyMjIyMjL/wAARCAACAAIDASIAAhEBAxEB/8QAFQABAQAAAAAAAAAAAAAAAAAAAAb/xAAUEAEAAAAAAAAAAAAAAAAAAAAA/8QAFQEBAQAAAAAAAAAAAAAAAAAABgf/xAAUEQEAAAAAAAAAAAAAAAAAAAAA/9oADAMBAAIRAxEAPwCLAGVxf//Z"},
        {"webp", "UklGRjwAAABXRUJQVlA4IDAAAADQAQCdASoCAAIAAUAmJaACdLoB+AADsAD+8ut//NgVzXPv9//S4P0uD9Lg/9KQAAA="},
        {"avif", "AAAAIGZ0eXBhdmlmAAAAAGF2aWZtaWYxbWlhZk1BMUIAAADrbWV0YQAAAAAAAAAhaGRscgAAAAAAAAAAcGljdAAAAAAAAAAAAAAAAAAAAAAOcGl0bQAAAAAAAQAAAB5pbG9jAAAAAEQAAAEAAQAAAAEAAAETAAAAKgAAAChpaW5mAAAAAAABAAAAGmluZmUCAAAAAAEAAGF2MDFDb2xvcgAAAABqaXBycAAAAEtpcGNvAAAAFGlzcGUAAAAAAAAAAgAAAAIAAAAQcGl4aQAAAAADCAgIAAAADGF2MUOBAAwAAAAAE2NvbHJuY2x4AAEADQAGgAAAABdpcG1hAAAAAAAAAAEAAQQBAoMEAAAAMm1kYXQSAAoIGAA2iAhoNCAyHBTHh4ZlAgggnlAAAABIWtlc1jIgMQsbXgqRN4A="}
    };
    for (const auto& sample : samples) {
        QBuffer bytes;
        bytes.setData(QByteArray::fromBase64(sample.base64));
        bytes.open(QIODevice::ReadOnly);
        QImageReader reader(&bytes);
        reader.setDecideFormatFromContent(true);
        const auto image = reader.read();
        const bool ok = image.size() == QSize(2, 2) && image.pixelColor(0, 0).red() > 200;
        qInfo().noquote() << "probe" << sample.format << (ok ? "decoded" : "not decoded")
                          << (ok ? QString() : reader.errorString());
    }
}

void scanSources(const QString& dir) {
    QMap<QString, int> totals;
    QDirIterator files(dir, QDir::Files, QDirIterator::Subdirectories);
    while (files.hasNext()) {
        QFile file(files.next());
        if (!file.open(QIODevice::ReadOnly)) { qWarning() << file.fileName() << file.errorString(); continue; }
        QImageReader reader(&file);
        reader.setDecideFormatFromContent(true);
        const auto header = file.peek(32);
        QString format = QString::fromLatin1(reader.format());
        if (format.isEmpty()) format = header.mid(4, 8) == "ftypavif" ? "avif" : "unknown";
        const bool decoded = !reader.read().isNull();
        ++totals[format + (decoded ? "/decoded" : "/failed")];
        if (!decoded || QFileInfo(file).suffix().compare(format, Qt::CaseInsensitive) != 0)
            qInfo().noquote() << "source" << file.fileName() << format << (decoded ? "decoded" : reader.errorString());
    }
    qInfo() << "source format counts:" << totals;
}

bool capture(MainWindow& window, QStackedWidget& pages, QButtonGroup& buttons,
             QWidget* page, const QDir& out, const QString& name) {
    auto* button = buttons.button(pages.indexOf(page));
    if (!page || !button || !button->isVisible() || !button->isEnabled()) {
        qCritical() << name << "missing page or sidebar button"; return false;
    }
    QTest::mouseClick(button, Qt::LeftButton);
    int visibleImages = 0;
    const bool ready = QTest::qWaitFor([&] {
        if (pages.currentWidget() != page || !button->isChecked() || !page->isVisible()) return false;
        visibleImages = 0;
        for (auto* label : page->findChildren<QLabel*>())
            if (label->isVisible() && !label->visibleRegion().isEmpty() && !label->pixmap().isNull()) ++visibleImages;
        return visibleImages > 0;
    }, 5000);
    if (!ready) { qCritical() << name << "page not selected or no visible pixmap"; return false; }
    const auto path = out.absoluteFilePath(name + ".png");
    if (!window.grab().save(path, "PNG")) { qCritical() << "cannot save" << path; return false; }
    qInfo().noquote() << name << visibleImages << "visible pixmaps; saved" << path;
    return true;
}
}

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    app.setApplicationName("ClosetLab");
    const auto args = app.arguments();
    if (args.size() < 2 || args.size() > 3) {
        qCritical() << "usage: asset_acceptance <screenshot-directory>|--probe-only [source-directory]"; return 2;
    }
    qInfo() << "Qt" << qVersion();
    probeFormats();
    if (args.size() == 3) {
        if (!QDir(args.at(2)).exists()) { qCritical() << "missing source directory" << args.at(2); return 2; }
        scanSources(args.at(2));
    }
    if (args.at(1) == "--probe-only") return 0;
    QDir out(args.at(1));
    if (!out.mkpath(".")) { qCritical() << "cannot create" << out.absolutePath(); return 2; }
    app.setStyle("Fusion");
    QFile qss(":/styles/main.qss");
    if (!qss.open(QIODevice::ReadOnly)) { qCritical() << qss.errorString(); return 1; }
    app.setStyleSheet(QString::fromUtf8(qss.readAll()));
    Catalog catalog;
    if (catalog.garments.isEmpty()) { qCritical() << "empty runtime catalog"; return 1; }
    const QDir root(app.applicationDirPath() + "/resources/catalog");
    bool valid = true;
    for (const auto& g : catalog.garments) {
        QImageReader reader(root.filePath(g.image));
        if (!QDir::cleanPath(g.image).startsWith("images/") || reader.read().isNull()) {
            qCritical() << "invalid catalog image" << g.id << g.image << reader.errorString(); valid = false;
        }
    }
    if (!valid) return 1;
    qInfo() << "decoded all" << catalog.garments.size() << "catalog images";
    MainWindow window(catalog);
    window.show();
    QTimer::singleShot(0, &window, [&] {
        auto* pages = window.findChild<QStackedWidget*>();
        auto* sidebar = window.findChild<Sidebar*>();
        auto* buttons = sidebar ? sidebar->findChild<QButtonGroup*>() : nullptr;
        auto* today = window.findChild<TodayPage*>();
        auto* wardrobe = window.findChild<WardrobePage*>();
        if (!pages || !today || !buttons || pages->currentWidget() != today || !QTest::qWaitForWindowExposed(&window)) {
            qCritical() << "main window did not expose the initial Today page"; app.exit(1); return;
        }
        // Start on Today, leave it, then return so both captures prove navigation.
        bool ok = capture(window, *pages, *buttons, wardrobe, out, "Wardrobe");
        if (ok) ok = capture(window, *pages, *buttons, today, out, "Today");
        app.exit(ok ? 0 : 1);
    });
    return app.exec();
}
