#pragma once
#include <QDateTime>
#include <QPointF>
#include <QStringList>
#include <QByteArray>

struct JournalLayer {
    QString garmentId;
    QPointF pos;
    double scale = 1, rotation = 0, z = 0;
    bool operator==(const JournalLayer& b) const {
        return garmentId == b.garmentId && pos == b.pos && scale == b.scale && rotation == b.rotation && z == b.z;
    }
};
struct JournalRecord {
    QString id, title;
    QDate date;
    QList<JournalLayer> layers;
    bool diary = false;
    QStringList photos, wornIds;
    QString scene, weather, notes;
    int rating = 0;
    bool portfolio = false;
    QList<QDate> calendarDates, todayDates;
    QStringList styleTags;
    QDateTime createdAt, updatedAt;
};
QList<JournalLayer> journalLayout(const QStringList& ids);
class JournalStore {
public:
    explicit JournalStore(const QString& directory = {});
    const QList<JournalRecord>& records() const { return records_; }
    QString error() const { return error_; }
    const JournalRecord* find(const QString& id) const;
    QString photoPath(const QString& key) const;
    bool save(JournalRecord& record, const QStringList& importFiles = {});
    bool importPortfolio(const QList<JournalRecord>& works);
    const JournalRecord* todayWork(QDate date) const;
    bool unlinkToday(QDate date);
    bool unlinkCalendar(const QString& id, QDate date);
    bool unlinkPortfolio(const QString& id);
    bool remove(const QString& id);
private:
    bool commit(const QList<JournalRecord>& next);
    QList<JournalRecord> records_;
    QString path_, error_;
    QByteArray snapshot_;
    bool valid_ = false, existed_ = false;
    int version_ = 3;
};
