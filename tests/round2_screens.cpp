#include "MainWindow.h"
#include "data/Catalog.h"
#include "data/JournalStore.h"
#include "pages/InspirationPage.h"
#include <QtTest>
#include <QApplication>
#include <QComboBox>
#include <QInputDialog>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSettings>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTimer>

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    if (app.arguments().size()!=3) return 1;
    QTemporaryDir profile;
    if (!profile.isValid()) return 2;
    QStandardPaths::setTestModeEnabled(true);
    app.setApplicationName(QFileInfo(profile.path()).fileName());
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,profile.path());
    app.setStyle("Fusion");
    QFile style(":/styles/main.qss"); if (!style.open(QIODevice::ReadOnly)) return 3;
    app.setStyleSheet(QString::fromUtf8(style.readAll()));
    Catalog catalog(profile.path()); QStringList ids;
    for (const auto id : {"top-450510", "pants-456106", "shoes-11629710800", "bag-479281", "cap-478306"}) {
        const auto* original=catalog.find(id); if (!original) return 4;
        auto g=*original; g.season="四季"; g.styleTags={"日常","简约"};
        auto path=QCoreApplication::applicationDirPath()+"/resources/catalog/images/products/cutouts/"+id+".png";
        if (!QFileInfo::exists(path)) path=catalog.imagePath(g);
        QString personal; if (!catalog.addGarment(g,path,&personal)) return 5; ids.append(personal);
    }
    QDir journalRoot(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation));
    if (journalRoot.exists()) return 6;
    struct Cleanup { QDir dir; ~Cleanup(){dir.removeRecursively();} } cleanup{journalRoot};
    JournalStore store; JournalRecord record{{},"橄榄绿肩包 · 日常出行",QDate::currentDate(),journalLayout(ids)};
    if (!store.save(record)) return 7;
    MainWindow window(catalog); window.show();
    auto* insp=window.findChild<InspirationPage*>();
    if (!insp || !insp->firstReference() || insp->findChildren<QWidget*>(QRegularExpression("^inspirationCard_")).size()!=4) return 8;
    auto* button=window.findChild<QPushButton*>("todayManualWeather");
    if (!button) return 9;
    QTimer::singleShot(0,[]{auto* dialog=qobject_cast<QInputDialog*>(QApplication::activeModalWidget()); if(!dialog) qFatal("temperature dialog missing"); dialog->setDoubleValue(21); dialog->accept(); QTimer::singleShot(0,[]{auto* rain=qobject_cast<QInputDialog*>(QApplication::activeModalWidget()); if(!rain) qFatal("rain dialog missing"); rain->accept();});});
    button->click();
    auto* pages=window.centralWidget()->findChild<QStackedWidget*>(QString(),Qt::FindDirectChildrenOnly);
    if (!pages) return 10;
    const QList<QPair<int,QString>> names={{0,"Today"},{1,"Wardrobe"},{3,"Calendar"},{5,"Inspiration"}};
    for (const auto size : {QSize(1100,720),QSize(1440,900)}) {
        window.resize(size); QDir out(app.arguments().at(size.width()==1440?1:2)); if(!out.mkpath(".")) return 11;
        for (const auto& page : names) {
            auto* nav=window.findChild<QWidget*>("rail")->findChildren<QPushButton*>()[page.first];
            nav->setFocus(); nav->click(); QTest::qWait(100);
            for(auto* scroll:pages->currentWidget()->findChildren<QScrollArea*>()) if(scroll->isVisible()) qInfo()<<page.second<<size<<"scroll ranges"<<scroll->horizontalScrollBar()->maximum()<<scroll->verticalScrollBar()->maximum();
            const auto capture=window.grab(); if(window.size()!=size || !capture.save(out.filePath(page.second+".png"))) return 12;
        }
    }
}
