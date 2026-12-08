#include "pages/CalendarPage.h"
#include "pages/StudioPage.h"
#include "widgets/GarmentItem.h"
#include <QApplication>
#include <QDateEdit>
#include <QDialogButtonBox>
#include <QGraphicsScene>
#include <QGraphicsView>
#include <QTabBar>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTimer>
#include <QFile>

#define REQUIRE(expr) do { if (!(expr)) { qCritical("line %d: %s", __LINE__, #expr); return 1; } } while (false)
namespace {
void form(const QString& title, QDate date) {
    QTimer::singleShot(0, [=] {
        auto* w = QApplication::activeModalWidget();
        if (!w || !w->findChild<QDateEdit*>()) qFatal("expected date dialog");
        w->findChild<QLineEdit*>()->setText(title);
        w->findChild<QDateEdit*>()->setDate(date);
        w->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Save)->click();
    });
}
void answer(QMessageBox::StandardButton answer) {
    QTimer::singleShot(0, [answer] {
        auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        if (!box || !box->button(answer)) qFatal("expected confirmation");
        box->button(answer)->click();
    });
}
QPushButton* action(QWidget& parent, QString title) {
    QApplication::processEvents();
    for (auto* b : parent.findChildren<QPushButton*>()) if (b->isVisibleTo(&parent) && b->text() == title) return b;
    return nullptr;
}
}
int main(int argc, char** argv) {
    QApplication app(argc, argv);
    QTemporaryDir dir; REQUIRE(dir.isValid());
    Catalog catalog(dir.path()); catalog.garments.clear();
    Garment g; g.id = "stable-shirt"; g.name = "衬衣"; catalog.garments.append(g);
    const QDate day(2031,4,8), moved(2031,5,1);
    QString id;
    {
        CalendarPage calendar(catalog, nullptr, dir.path()); StudioPage studio(catalog); calendar.bindStudio(&studio);
        calendar.show();
        form("首套",day); calendar.saveFromToday("推荐", {g.id,g.id,"missing"});
        form("同日第二套",day); calendar.saveFromToday("推荐", {g.id});
        JournalStore restart(dir.path()); REQUIRE(restart.error().isEmpty() && restart.records().size()==2);
        id = restart.records().first().id;
        REQUIRE(restart.records().first().date == day);
        int opened=0, saved=0;
        QObject::connect(&calendar,&CalendarPage::openStudioRequested,[&]{++opened;});
        QObject::connect(&studio,&StudioPage::openCalendarRequested,[&]{++saved;});
        studio.loadOutfit({g.id});
        REQUIRE(action(studio,"查看日历") && !action(studio,"返回日历"));
        auto* edit=action(calendar,"工作室编辑"); REQUIRE(edit); edit->click();
        REQUIRE(opened==1 && studio.editingId()==id && studio.composition()==restart.records().first().layers);
        auto items=studio.findChild<QGraphicsView*>("studioCanvas")->scene()->items(Qt::AscendingOrder);
        REQUIRE(items.size()==3 && items[2]->toolTip().contains("缺件"));
        auto* back=action(studio,"返回日历"); REQUIRE(back && !action(studio,"查看日历"));
        QFile journal(dir.filePath("calendar-journal.json")); REQUIRE(journal.open(QIODevice::ReadOnly));
        const auto before=journal.readAll(); journal.close();
        items[0]->moveBy(10,10); const auto draft=studio.composition();
        answer(QMessageBox::No); back->click(); REQUIRE(saved==0 && studio.composition()==draft);
        answer(QMessageBox::Yes); back->click();
        REQUIRE(saved==1 && studio.editingId()==id && studio.composition()==restart.find(id)->layers);
        REQUIRE(calendar.findChild<QDateEdit*>("journalMonth")->date()==day && action(calendar,"工作室编辑")==edit);
        REQUIRE(journal.open(QIODevice::ReadOnly) && journal.readAll()==before); journal.close();
        edit->click(); REQUIRE(opened==2 && studio.editingId()==id && studio.composition()==restart.find(id)->layers);
        REQUIRE(action(studio,"返回日历") && !action(studio,"查看日历"));
        items=studio.findChild<QGraphicsView*>("studioCanvas")->scene()->items(Qt::AscendingOrder);
        items[0]->setPos(72.5,109.25); items[0]->setScale(.83); items[0]->setRotation(-31.5); items[0]->setZValue(5);
        auto transformed=studio.composition();
        auto* tabs=studio.findChild<QTabBar*>("studioTabs"); REQUIRE(tabs && tabs->count()==2);
        REQUIRE(studio.restoreRecord(restart.records()[1]) && tabs->count()==3 && studio.composition()==restart.records()[1].layers);
        REQUIRE(studio.restoreRecord(*restart.find(id)) && tabs->count()==3 && studio.composition()==transformed);
        form("改名",moved); studio.saveJournalRequested(false);
        JournalStore check(dir.path()); REQUIRE(saved==2 && check.records().size()==2 && check.find(id));
        REQUIRE(check.find(id)->title=="改名" && check.find(id)->date==moved && check.find(id)->layers==transformed);
        REQUIRE(studio.restoreRecord(*check.find(id)) && studio.composition()==transformed);
        auto linked = *calendar.workStore()->find(id);
        const QDate other = moved.addDays(3);
        linked.portfolio = true; linked.calendarDates.append(other); linked.todayDates.append(day);
        REQUIRE(calendar.workStore()->save(linked)); calendar.refreshWorks();
        REQUIRE(calendar.findChild<QDateEdit*>("journalMonth")->date()==moved);
        auto* del=action(calendar,"移出此日期"); REQUIRE(del); answer(QMessageBox::No); del->click();
        REQUIRE(JournalStore(dir.path()).find(id)->calendarDates.contains(moved)); answer(QMessageBox::Yes); del->click();
        JournalStore unlinked(dir.path()); const auto* retained = unlinked.find(id);
        REQUIRE(retained && !retained->calendarDates.contains(moved) && retained->calendarDates.contains(other));
        REQUIRE(retained->portfolio && retained->todayDates.contains(day) && retained->layers==transformed);
        REQUIRE(!action(calendar,"工作室编辑"));
        REQUIRE(!restart.remove(id));
    }
    JournalStore restarted(dir.path()); REQUIRE(restarted.records().size()==2 && restarted.find(id) && restarted.records()[1].title=="同日第二套");
    QFile file(dir.filePath("calendar-journal.json")); REQUIRE(file.open(QIODevice::WriteOnly|QIODevice::Truncate)); file.write("broken"); file.close();
    JournalStore bad(dir.path()); auto record=restarted.records()[0]; REQUIRE(!bad.error().isEmpty() && !bad.save(record));
    REQUIRE(file.open(QIODevice::ReadOnly) && file.readAll()=="broken");
    qInfo("calendar_round2 PASS"); return 0;
}
