#include "MainWindow.h"
#include "data/Catalog.h"
#include "data/JournalStore.h"
#include "pages/InspirationPage.h"
#include <QtTest>
#include <QInputDialog>
#include <QLabel>
#include <QMenu>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSettings>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolButton>

#define CHECK(condition) do { if (!(condition)) { qCritical() << "Failed at" << __LINE__ << #condition; return 1; } } while (false)

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    CHECK(app.arguments().size() == 3);
    QTemporaryDir profile;
    CHECK(profile.isValid());
    QStandardPaths::setTestModeEnabled(true);
    app.setApplicationName(QFileInfo(profile.path()).fileName());
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, profile.path());
    QDir journalRoot(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation));
    CHECK(!journalRoot.exists());
    struct Cleanup { QDir dir; ~Cleanup() { dir.removeRecursively(); } } cleanup{journalRoot};
    app.setStyle("Fusion");
    QFile style(":/styles/main.qss"); CHECK(style.open(QIODevice::ReadOnly));
    app.setStyleSheet(QString::fromUtf8(style.readAll()));
    Catalog catalog(profile.path()); QStringList ids;
    for (const auto id : {"top-450510", "pants-456106", "shoes-11629710800", "bag-479281", "cap-478306"}) {
        const auto* original = catalog.find(id); CHECK(original);
        auto g = *original; g.season = "四季"; g.styleTags = {"日常", "简约"}; g.warmth = "适中";
        auto path = app.applicationDirPath()+"/resources/catalog/images/products/cutouts/"+id+".png";
        if (!QFileInfo::exists(path)) path = catalog.imagePath(g);
        QString personal; CHECK(catalog.addGarment(g, path, &personal)); CHECK(catalog.isPersonal(personal)); ids << personal;
    }
    QImage image(480, 320, QImage::Format_RGB32); image.fill(QColor("#ece4d6"));
    QPainter painter(&image);
    for (int i=0; i<3; ++i) painter.drawPixmap(i*150+15, 48, catalog.pixmap(*catalog.find(ids[i]), {145,195}));
    painter.setPen(QColor("#383629")); painter.setFont(QFont("Arial", 19));
    painter.drawText(image.rect().adjusted(0,0,0,-14), Qt::AlignHCenter|Qt::AlignBottom, "TEST LOOK  /  01"); painter.end();
    auto photo = profile.filePath("test-look.png"); CHECK(image.save(photo));
    JournalStore store; JournalRecord entry; entry.diary=true; entry.date=QDate::currentDate(); entry.title="今日配色 · 测试手记";
    entry.scene="日常"; entry.weather="手动 21°C · 无降水"; entry.wornIds=ids.mid(0,3); entry.rating=4; entry.notes="测试图仅展示单品，不含人物。";
    CHECK(store.save(entry, {photo})); CHECK(entry.photos.size()==1);
    MainWindow window(catalog); window.show();
    auto* button = window.findChild<QPushButton*>("todayManualWeather"); CHECK(button);
    QTimer::singleShot(0, []{
        auto* temp=qobject_cast<QInputDialog*>(QApplication::activeModalWidget()); if (!temp) qFatal("temperature dialog missing");
        temp->setDoubleValue(21); temp->accept();
        QTimer::singleShot(0, []{auto* rain=qobject_cast<QInputDialog*>(QApplication::activeModalWidget()); if (!rain) qFatal("rain dialog missing"); rain->setTextValue("无降水"); rain->accept();});
    });
    button->click();
    auto* pages = window.centralWidget()->findChild<QStackedWidget*>(QString(),Qt::FindDirectChildrenOnly); CHECK(pages);
    auto* rail = window.findChild<QWidget*>("rail"); CHECK(rail); auto buttons=rail->findChildren<QPushButton*>(); CHECK(buttons.size()>=6);
    auto hasText=[](QWidget* page,const QString& needle){for(auto* label:page->findChildren<QLabel*>()) if(label->isVisible() && label->text().contains(needle)) return true; return false;};
    for (const auto size : {QSize(1100,720), QSize(1440,900)}) {
        window.resize(size); QDir out(app.arguments().at(size.width()==1440?1:2)); CHECK(out.mkpath("."));
        for (const auto& page : QList<QPair<int,QString>>{{0,"Today"},{1,"Wardrobe"},{3,"Calendar"},{5,"Inspiration"}}) {
            buttons[page.first]->setFocus(); buttons[page.first]->click(); QTest::qWait(120); CHECK(pages->currentIndex()==page.first); auto* view=pages->currentWidget();
            if (page.first==0) {
                auto* area=view->findChild<QScrollArea*>("todayAnalysis"); auto* icon=view->findChild<QLabel*>("todayWeatherIcon");
                CHECK(area && area->isVisible() && icon && icon->isVisible() && !icon->pixmap().isNull()); CHECK(hasText(view,"用户输入（非实况）") && hasText(view,"21"));
                auto* bar=area->verticalScrollBar(); auto* rule=view->findChild<QLabel*>("todayRuleHint"); CHECK(rule); bar->setValue(bar->maximum());
                CHECK(area->viewport()->rect().contains(rule->mapTo(area->viewport(),rule->rect().center()))); qInfo()<<size<<"analysis range"<<bar->maximum()<<"weather icon"<<icon->pixmap().size(); bar->setValue(0);
            } else if (page.first==1) {
                auto* src=view->findChild<QToolButton*>("wardrobeSource"); CHECK(src && src->menu());
                auto* clear=view->findChild<QPushButton*>("wardrobeClear"); CHECK(clear); clear->click();
                for(auto* action:src->menu()->actions()) if(action->text()=="个人") action->trigger();
                QTest::qWait(50); CHECK(hasText(view,QString("5 / %1 件").arg(catalog.garments.size())));
            } else if (page.first==3) {
                CHECK(hasText(view,entry.title) && hasText(view,entry.notes) && hasText(view,"手记 1 篇"));
                bool dateIcon=false; for(auto* day:view->findChildren<QPushButton*>()) if(day->accessibleName()==entry.date.toString(Qt::ISODate)) dateIcon=!day->icon().isNull(); CHECK(dateIcon);
            } else {
                auto* insp=qobject_cast<InspirationPage*>(view); CHECK(insp && hasText(view,"灵感图鉴"));
                const auto cards=insp->findChildren<QWidget*>(QRegularExpression("^inspirationCard_"));
                CHECK((insp->firstReference() && !cards.isEmpty()) || (cards.isEmpty() && hasText(view,"暂无可展示的穿搭图鉴"))); qInfo()<<"packaged look cards"<<cards.size();
            }
            CHECK(window.size()==size); CHECK(window.grab().save(out.filePath(page.second+".png"))); qInfo()<<size<<page.second<<"OK";
        }
    }
}
