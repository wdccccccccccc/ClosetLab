#include "MainWindow.h"
#include "data/Catalog.h"
#include "widgets/EditorialFlatLay.h"
#include <QApplication>
#include <QTextStream>
#include <QUuid>
#include <algorithm>
#include <QFile>
#include <QDir>
#include <QSettings>

namespace {
int fail(const QString& message) {
    QTextStream(stderr) << message << Qt::endl;
    return 1;
}

int importCatalogPortfolio(const Catalog& catalog, const QString& dataRoot) {
    JournalStore store(dataRoot);
    if (!store.error().isEmpty()) return fail(store.error());
    const QStringList titles{"格纹通勤", "周末散步", "午后茶座", "夏日街角"};
    const QUuid importNamespace("c67db09e-e3c8-4889-b91f-74f2303eac23");
    EditorialFlatLay sheet(catalog);
    QList<JournalRecord> pending;
    for (const auto& title : titles) {
        JournalRecord work;
        work.id = QUuid::createUuidV5(importNamespace, title.toUtf8()).toString(QUuid::WithoutBraces);
        if (store.find(work.id)) continue;
        const auto it = std::find_if(catalog.outfits.cbegin(), catalog.outfits.cend(), [&](const Outfit& o){ return o.name == title; });
        if (it == catalog.outfits.cend()) return fail("未导入：目录搭配不存在或库存单品不可用：" + title);
        sheet.setOutfit(it->items, it->tags, it->scene);
        work.layers = sheet.layers();
        QStringList actual, expected = it->items;
        for (const auto& layer : work.layers) actual << layer.garmentId;
        actual.sort(); expected.sort();
        if (actual != expected) return fail("未导入：搭配图层不完整：" + title);
        work.title = title; work.styleTags = it->tags; work.scene = it->scene; work.notes = it->reason;
        work.portfolio = true;
        pending.append(work);
    }
    if (!store.importPortfolio(pending)) return fail("未导入：" + store.error());
    QTextStream(stdout) << "新增作品：" << pending.size() << "，已存在并跳过：" << titles.size() - pending.size() << Qt::endl;
    return 0;
}
}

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
        if (!QDir::isAbsolutePath(dataRoot) || !QDir().mkpath(dataRoot)) return fail("CLOSETLAB_DATA_DIR 须为可创建的绝对目录：" + dataRoot);
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, dataRoot);
        QSettings::setPath(QSettings::IniFormat, QSettings::SystemScope, dataRoot);
    }
    Catalog catalog(dataRoot);
    if (app.arguments().contains("--import-catalog-portfolio")) return importCatalogPortfolio(catalog, dataRoot);
    MainWindow window(catalog);
    window.show();
    return app.exec();
}
