#include "pages/CalendarPage.h"
#include <QApplication>
#include <QDateEdit>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QLabel>
#include <QPushButton>
#include <QTemporaryDir>

#define REQUIRE(e) do { if (!(e)) { qCritical("line %d: %s", __LINE__, #e); return 1; } } while(false)
static QByteArray bytes(QString path) { QFile f(path); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); }
static bool write(QString path, QByteArray data) { QFile f(path); return f.open(QIODevice::WriteOnly) && f.write(data)==data.size(); }
int main(int argc, char** argv) {
    QApplication app(argc,argv); QTemporaryDir dir; REQUIRE(dir.isValid());
    const QString json=dir.filePath("calendar-journal.json"), img=dir.filePath("original.png"), bad=dir.filePath("broken.png");
    QByteArray legacy=R"({"version":1,"records":[{"id":"old","title":"Studio","date":"2032-02-29","layers":[{"garmentId":"gone","x":1,"y":2,"scale":0.9,"rotation":45,"z":3}]}]})";
    REQUIRE(write(json,legacy) && write(bad,"not a photo"));
    QImage input(80,120,QImage::Format_RGB32); input.fill(Qt::red); REQUIRE(input.save(img)); auto original=bytes(img);
    JournalStore store(dir.path()); REQUIRE(store.find("old")); auto layers=store.find("old")->layers;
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
    qInfo("calendar_round3 PASS"); return 0;
}
