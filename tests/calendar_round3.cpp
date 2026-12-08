#include "pages/CalendarPage.h"
#include <QApplication>
#include <QDateEdit>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QPushButton>
#include <QTemporaryDir>

#define REQUIRE(e) do { if (!(e)) { qCritical("line %d: %s", __LINE__, #e); return 1; } } while(false)
static QByteArray bytes(QString path) { QFile f(path); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); }
static bool write(QString path, QByteArray data) { QFile f(path); return f.open(QIODevice::WriteOnly) && f.write(data)==data.size(); }
int main(int argc, char** argv) {
    QApplication app(argc,argv); QTemporaryDir dir; REQUIRE(dir.isValid());
    qputenv("CLOSETLAB_DATA_DIR",dir.path().toUtf8());
    const QString json=dir.filePath("calendar-journal.json"), img=dir.filePath("original.png"), bad=dir.filePath("broken.png");
    QByteArray legacy=R"({"version":1,"records":[{"id":"old","title":"Studio","date":"2032-02-29","layers":[{"garmentId":"gone","x":1,"y":2,"scale":0.9,"rotation":45,"z":3}]}]})";
    REQUIRE(write(json,legacy) && write(bad,"not a photo"));
    QImage input(80,120,QImage::Format_RGB32); input.fill(Qt::red); REQUIRE(input.save(img)); auto original=bytes(img);
    JournalStore store(dir.path()); REQUIRE(store.find("old")); auto layers=store.find("old")->layers;
    const QDate day(2032,2,29), tomorrow=day.addDays(1);
    REQUIRE(store.find("old")->calendarDates==QList<QDate>{day} && !store.find("old")->portfolio && !store.todayWork(day));
    JournalRecord entry{{},"雨天",QDate(2032,2,29),{}}; entry.diary=true; entry.wornIds={"missing-personal-id"}; entry.scene="通勤"; entry.weather="小雨"; entry.notes="备伞"; entry.rating=4;
    REQUIRE(!store.save(entry,{img,bad}) && entry.id.isEmpty() && store.records().size()==1 && bytes(json)==legacy);
    QDir media(dir.filePath("journal-photos")); REQUIRE(media.entryList(QDir::Files).isEmpty());
    REQUIRE(store.save(entry,{img,img}) && entry.photos.size()==2 && entry.photos[0]!=entry.photos[1]);
    REQUIRE(bytes(json+".v1.bak")==legacy && QFile::remove(img));
    for (auto key:entry.photos) REQUIRE(bytes(store.photoPath(key))==original);
    JournalRecord second{{},"第二篇",entry.date,{}}; second.diary=true; REQUIRE(store.save(second));
    JournalStore restart(dir.path()); REQUIRE(restart.records().size()==3); auto loaded=*restart.find(entry.id);
    REQUIRE(loaded.photos==entry.photos && loaded.wornIds==entry.wornIds && loaded.notes==entry.notes && loaded.rating==4 && loaded.scene==entry.scene && loaded.weather==entry.weather && restart.find("old")->layers==layers);
    REQUIRE(QFile::remove(store.photoPath(loaded.photos[1])));
    Catalog catalog(dir.path()); CalendarPage calendar(catalog,nullptr,dir.path()); calendar.show();
    auto jump=calendar.findChild<QDateEdit*>("journalMonth"); REQUIRE(jump); jump->setDate(entry.date); calendar.refreshCatalog();
    auto label=[&](QString part){ for (auto* l:calendar.findChildren<QLabel*>()) if(l->isVisibleTo(&calendar)&&l->text().contains(part)) return true; return false; };
    REQUIRE(label("手记 2 篇"));
    for (auto* day : calendar.findChildren<QPushButton*>()) if(day->isVisibleTo(&calendar) && day->accessibleName()==entry.date.toString(Qt::ISODate)) { day->click(); break; }
    QApplication::processEvents(); REQUIRE(label("缺件 · missing-personal-id")); REQUIRE(label("照片缺失"));
    jump->setDate(QDate(2027,12,31)); REQUIRE(label("2027.12") && label("手记 0 篇")); jump->setDate(entry.date); REQUIRE(label("手记 2 篇"));
    auto removed=restart.photoPath(loaded.photos.takeFirst()); loaded.date=QDate(2033,1,1); loaded.title="更新"; REQUIRE(restart.save(loaded) && !QFile::exists(removed));
    REQUIRE(write(img,original)); auto before=media.entryList(QDir::Files); auto unchanged=bytes(json);
    REQUIRE(!store.save(entry,{img}) && media.entryList(QDir::Files)==before && bytes(json)==unchanged);
    REQUIRE(!store.remove(second.id)); REQUIRE(restart.remove(loaded.id)); JournalStore check(dir.path()); REQUIRE(check.records().size()==2 && check.find(second.id) && check.find("old")->layers==layers);
    REQUIRE(write(json,"broken")); JournalStore corrupt(dir.path()); REQUIRE(!corrupt.error().isEmpty() && !corrupt.remove(second.id) && !corrupt.save(second) && bytes(json)=="broken");
    QTemporaryDir works; REQUIRE(works.isValid());
    const auto path=works.filePath("calendar-journal.json");
    const QByteArray v2=R"({"version":2,"records":[{"id":"work","title":"套装","date":"2032-02-29","layers":[{"garmentId":"g","x":1,"y":2,"scale":1,"rotation":0,"z":0}],"diary":false,"photos":[],"wornIds":[],"rating":0,"scene":"","weather":"","notes":""},{"id":"diary","title":"手记","date":"2032-02-29","layers":[],"diary":true,"photos":[],"wornIds":[],"rating":0,"scene":"","weather":"","notes":""}]})";
    REQUIRE(write(path,v2)); JournalStore worksStore(works.path());
    REQUIRE(worksStore.find("work") && worksStore.find("diary") && !QFile::exists(path+".v2.bak"));
    auto a=*worksStore.find("work"), diary=*worksStore.find("diary");
    REQUIRE(a.calendarDates==QList<QDate>{day} && diary.calendarDates.isEmpty());
    diary.todayDates={day}; REQUIRE(!worksStore.save(diary) && bytes(path)==v2);
    a.portfolio=true; a.todayDates={day,tomorrow}; a.styleTags={"通勤"}; const auto created=a.createdAt;
    REQUIRE(worksStore.save(a) && a.createdAt==created && bytes(path+".v2.bak")==v2);
    JournalStore stale(works.path()); JournalRecord b{{},"未归档作品",day,layers};
    REQUIRE(worksStore.save(b) && b.calendarDates.isEmpty() && b.todayDates.isEmpty());
    JournalRecord challenger{{},"并发修改",{},layers}; challenger.todayDates={day}; auto saved=bytes(path);
    REQUIRE(!stale.save(challenger) && challenger.id.isEmpty() && stale.todayWork(day)->id==a.id && bytes(path)==saved);
    b.date={}; b.todayDates={day}; REQUIRE(!worksStore.save(b,{bad}) && worksStore.todayWork(day)->id==a.id && bytes(path)==saved);
    REQUIRE(worksStore.save(b) && worksStore.todayWork(day)->id==b.id && worksStore.todayWork(tomorrow)->id==a.id);
    JournalStore links(works.path()); REQUIRE(links.find(a.id) && links.find(b.id) && links.find(a.id)->styleTags==a.styleTags && links.find(a.id)->createdAt==created);
    REQUIRE(links.find(a.id)->portfolio && links.find(a.id)->calendarDates.contains(day) && !links.find(b.id)->date.isValid());
    REQUIRE(links.unlinkPortfolio(a.id) && links.find(a.id)->calendarDates.contains(day) && links.todayWork(tomorrow)->id==a.id);
    REQUIRE(links.unlinkCalendar(a.id,day) && links.todayWork(tomorrow)->id==a.id && links.find(a.id)->calendarDates.isEmpty());
    REQUIRE(links.unlinkToday(tomorrow) && !links.todayWork(tomorrow) && links.find(a.id)->layers==a.layers);
    REQUIRE(links.remove(a.id) && !links.find(a.id) && links.todayWork(day)->id==b.id);
    auto root=QJsonDocument::fromJson(bytes(path)).object(); REQUIRE(root["version"].toInt()==3);
    auto entries=root["records"].toArray(), duplicate=entries;
    auto conflicting=entries.last().toObject(); conflicting["id"]="other-work"; duplicate.append(conflicting); root["records"]=duplicate;
    auto invalid=QJsonDocument(root).toJson(); REQUIRE(write(path,invalid)); JournalStore rejected(works.path());
    REQUIRE(!rejected.error().isEmpty() && rejected.records().isEmpty() && !rejected.unlinkToday(day) && bytes(path)==invalid);
    qInfo("calendar_round3 PASS"); return 0;
}
