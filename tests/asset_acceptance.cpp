#include "MainWindow.h"
#include "data/Catalog.h"
#include "pages/TodayPage.h"
#include "pages/WardrobePage.h"
#include "widgets/Sidebar.h"

#include "pages/StudioPage.h"
#include "pages/CalendarPage.h"
#include "pages/StylePage.h"
#include "widgets/GarmentItem.h"

#include <QComboBox>
#include <QGraphicsView>
#include <QLineEdit>
#include <QListWidget>
#include <QScrollArea>
#include <QSlider>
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

bool check(bool ok, const QString& message) {
    if (!ok) qCritical().noquote() << "FAIL:" << message;
    return ok;
}

QAbstractButton* action(QWidget* page, const QString& text) {
    for (auto* button : page->findChildren<QAbstractButton*>())
        if (button->isVisible() && button->isEnabled() && button->text().contains(text)) return button;
    return nullptr;
}

bool navigate(QStackedWidget& pages, QButtonGroup& buttons, QWidget* page) {
    auto* button = page ? buttons.button(pages.indexOf(page)) : nullptr;
    if (!check(button && button->isVisible() && button->isEnabled(), "missing navigation target")) return false;
    QTest::mouseClick(button, Qt::LeftButton);
    return check(QTest::qWaitFor([&] { return pages.currentWidget() == page && button->isChecked()
        && page->isVisible(); }), "sidebar selection does not match page");
}

bool save(MainWindow& window, const QDir& out, const QString& name) {
    QApplication::processEvents();
    const auto path = out.absoluteFilePath(name + ".png");
    if (!check(window.grab().save(path, "PNG"), "cannot save " + path)) return false;
    qInfo().noquote() << "saved" << path;
    return true;
}

QList<QImage> flatLay(QWidget* today) {
    QList<QImage> images;
    if (auto* canvas = today->findChild<QWidget*>("editorialFlatLay")) {
        if (canvas->isVisible() && !canvas->visibleRegion().isEmpty()) images << canvas->grab().toImage();
    } else {
        for (auto* label : today->findChildren<QLabel*>())
            if (label->isVisible() && !label->visibleRegion().isEmpty() && !label->pixmap().isNull())
                images << label->pixmap().toImage();
    }
    return images;
}

bool outfits(MainWindow& window, QWidget* today, const QDir& out) {
    QList<QList<QImage>> seen;
    for (int i = 0; i < 3; ++i) {
        if (i) {
            auto* next = action(today, "换一套");
            if (!check(next, "missing next outfit action")) return false;
            QTest::mouseClick(next, Qt::LeftButton);
        }
        QList<QImage> images;
        if (!check(QTest::qWaitFor([&] { images = flatLay(today); return !images.isEmpty() && !seen.contains(images); }),
                   "outfit action did not produce a distinct flat lay")) return false;
        seen << images;
        if (!save(window, out, QString("Today-outfit-%1").arg(i + 1))) return false;
    }
    return true;
}

bool filters(QWidget* wardrobe, const Catalog& catalog) {
    auto* search = wardrobe->findChild<QLineEdit*>();
    auto* scroll = wardrobe->findChild<QScrollArea*>();
    const auto& garment = catalog.garments.first();
    QComboBox* category = nullptr;
    for (auto* box : wardrobe->findChildren<QComboBox*>())
        if (box->findText(garment.filterCategory()) > 0) category = box;
    if (!check(search && category && category->count() > 2 && scroll, "missing wardrobe filters or grid")) return false;
    auto matches = [&](int expected) {
        return QTest::qWaitFor([&] {
            int images = 0; bool found = false;
            for (auto* label : scroll->widget()->findChildren<QLabel*>()) {
                if (!label->isVisible()) continue;
                if (!label->pixmap().isNull()) ++images;
                if (label->text() == garment.name) found = true;
            }
            return images == expected && (expected == 0 || found);
        });
    };
    const int group = category->findText(garment.filterCategory());
    category->setCurrentIndex(group);
    search->setText(garment.id + " " + garment.name);
    if (!check(matches(1), "search and category did not isolate intended garment")) return false;
    search->setText(garment.id + " _not_a_garment_");
    if (!check(matches(0), "search ignored its second term")) return false;
    search->setText(garment.id);
    category->setCurrentIndex(group == 1 ? 2 : 1);
    if (!check(matches(0), "category did not exclude search hit")) return false;
    category->setCurrentIndex(0);
    if (!check(matches(1), "clearing category did not restore search hit")) return false;
    search->clear();
    return check(matches(int(catalog.garments.size())), "clearing filters did not restore catalog");
}

bool studioActions(QWidget* studio) {
    auto* view = studio->findChild<QGraphicsView*>();
    auto* list = studio->findChild<QListWidget*>();
    auto* add = action(studio, "添加到画布");
    if (!check(view && view->scene() && list && list->count() && add, "missing studio controls")) return false;
    auto* scene = view->scene();
    auto* row = list->item(0);
    list->scrollToItem(row);
    QTest::mouseClick(list->viewport(), Qt::LeftButton, {}, list->visualItemRect(row).center());
    const auto before = scene->items();
    QTest::mouseClick(add, Qt::LeftButton);
    const auto selected = scene->selectedItems();
    if (!check(scene->items().size() == before.size() + 1 && selected.size() == 1 && !before.contains(selected.first()),
               "add did not select a new scene item")) return false;
    auto* item = qgraphicsitem_cast<GarmentItem*>(selected.first());
    if (!check(item && item->garmentId() == row->data(Qt::UserRole).toString(), "wrong library item added")) return false;
    auto* viewport = view->viewport();
    QPoint empty;
    for (int y = 5; y < viewport->height() && empty.isNull(); y += 12)
        for (int x = 5; x < viewport->width(); x += 12)
            if (!view->itemAt(x,y)) { empty = QPoint(x,y); break; }
    if (!check(!empty.isNull(), "no empty canvas position")) return false;
    QTest::mouseClick(viewport, Qt::LeftButton, {}, empty);
    if (!check(scene->selectedItems().isEmpty(), "blank canvas click did not clear selection")) return false;
    const QPoint start = view->mapFromScene(item->sceneBoundingRect().center());
    QTest::mouseClick(viewport, Qt::LeftButton, {}, start);
    if (!check(item->isSelected(), "canvas click did not reselect added item")) return false;
    const QPoint end = start + QPoint(44, 32);
    const auto expected = item->pos() + view->mapToScene(end) - view->mapToScene(start);
    QTest::mousePress(viewport, Qt::LeftButton, {}, start);
    QTest::mouseMove(viewport, (start + end) / 2);
    QTest::mouseMove(viewport, end);
    QTest::mouseRelease(viewport, Qt::LeftButton, {}, end);
    if (!check(QLineF(item->pos(), expected).length() < 3, "mouse drag did not translate the scene item")) return false;
    bool scaled = false, rotated = false;
    for (auto* slider : studio->findChildren<QSlider*>()) {
        if (!slider->isEnabled()) continue;
        const auto old = slider->value();
        QTest::keyClick(slider, Qt::Key_Right);
        if (slider->value() == old) continue;
        if (slider->minimum() < 0) rotated = qFuzzyCompare(item->rotation(), qreal(slider->value()));
        else scaled = qFuzzyCompare(item->scale(), slider->value() / 100.0);
    }
    return check(scaled && rotated, "inspector edits did not change selected item scale and rotation");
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
        StudioPage* studio = nullptr;
        CalendarPage* calendar = nullptr;
        StylePage* style = nullptr;
        for (int i = 0; i < pages->count(); ++i) {
            auto* page = pages->widget(i);
            if (auto* p = dynamic_cast<StudioPage*>(page)) studio = p;
            if (auto* p = dynamic_cast<CalendarPage*>(page)) calendar = p;
            if (auto* p = dynamic_cast<StylePage*>(page)) style = p;
        }
        const QList<QPair<QString,QWidget*>> targets = {{"Wardrobe", wardrobe}, {"Studio", studio},
            {"Calendar", calendar}, {"Style", style}, {"Today", today}};
        bool ok = true;
        for (const auto size : {QSize(1100,720), QSize(1440,900)}) {
            window.resize(size);
            QDir sized(out.filePath(QString("%1x%2").arg(size.width()).arg(size.height())));
            ok = check(sized.mkpath(".") && QTest::qWaitFor([&] { return window.size() == size; }), "requested window size unavailable");
            for (const auto& target : targets) {
                if (!ok) break;
                ok = navigate(*pages, *buttons, target.second) && save(window, sized, target.first);
            }
            if (!ok) break;
        }
        if (ok) ok = outfits(window, today, out) && navigate(*pages, *buttons, wardrobe) && filters(wardrobe, catalog)
            && navigate(*pages, *buttons, studio) && studioActions(studio);
        if (ok) qInfo() << "PASS: navigation, outfits, combined search/category, canvas add/select/drag/transform";
        app.exit(ok ? 0 : 1);
    });
    return app.exec();
}
