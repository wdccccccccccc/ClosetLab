#include "JournalStore.h"
#include <QDir>
#include <QImageReader>
#include <QRegularExpression>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>
#include <QUuid>
#include <algorithm>
#include <cmath>

QList<JournalLayer> journalLayout(const QStringList& ids) {
    QList<JournalLayer> layers;
    if (ids.isEmpty()) return layers;
    const int cols = int(std::ceil(std::sqrt(double(ids.size()))));
    const double w = 480.0 / cols, h = 600.0 / ((ids.size() + cols - 1) / cols);
    for (int i = 0; i < ids.size(); ++i)
        layers.append({ids[i], {(i % cols + .5) * w, (i / cols + .5) * h}, std::clamp(std::min(w / 168, h / 198), .25, 1.), 0, double(i)});
    return layers;
}
namespace {
bool validDates(const QList<QDate>& dates) {
    QSet<QDate> seen;
    for (const auto date : dates) {
        if (date.toString(Qt::ISODate).isEmpty() || seen.contains(date)) return false;
        seen.insert(date);
    }
    return true;
}
QDate parseDate(const QString& text) {
    const auto date = QDate::fromString(text, Qt::ISODate);
    return date.toString(Qt::ISODate) == text ? date : QDate();
}
QJsonArray encodeDates(const QList<QDate>& dates) {
    QJsonArray list;
    for (const auto date : dates) list.append(date.toString(Qt::ISODate));
    return list;
}
bool valid(const JournalRecord& r) {
    if (r.title.trimmed().isEmpty() || (r.diary && !r.date.isValid()) || (!r.diary && r.layers.isEmpty()) || r.rating < 0 || r.rating > 5) return false;
    if (r.date.isValid() && r.date.toString(Qt::ISODate).isEmpty()) return false;
    if (r.diary && (r.portfolio || !r.calendarDates.isEmpty() || !r.todayDates.isEmpty())) return false;
    if (!validDates(r.calendarDates) || !validDates(r.todayDates)) return false;
    for (const auto& tag : r.styleTags) if (tag.trimmed().isEmpty()) return false;
    static const QRegularExpression key("^[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}$");
    for (const auto& s : r.photos) if (!key.match(s).hasMatch()) return false;
    for (const auto& s : r.wornIds) if (s.trimmed().isEmpty()) return false;
    for (const auto& l : r.layers)
        if (l.garmentId.isEmpty() || !std::isfinite(l.pos.x()) || !std::isfinite(l.pos.y()) || !std::isfinite(l.scale) || l.scale <= 0 || !std::isfinite(l.rotation) || !std::isfinite(l.z)) return false;
    return true;
}
}
JournalStore::JournalStore(const QString& directory) {
    const QString dataRoot = directory.isEmpty() ? qEnvironmentVariable("CLOSETLAB_DATA_DIR") : directory;
    path_ = QDir(dataRoot.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) : dataRoot).filePath("calendar-journal.json");
    QFile file(path_);
    existed_ = file.exists();
    if (!existed_) { valid_ = true; return; }
    if (!file.open(QIODevice::ReadOnly)) { error_ = file.errorString(); return; }
    snapshot_ = file.readAll();
    auto root = QJsonDocument::fromJson(snapshot_).object();
    error_ = QStringLiteral("个人存档格式异常，已禁止覆盖原文件。");
    version_ = root["version"].toInt();
    if (version_ < 1 || version_ > 3 || !root["records"].isArray()) return;
    const auto legacyTime = QFileInfo(file).lastModified().toUTC();
    QList<JournalRecord> loaded;
    QSet<QString> ids;
    QSet<QDate> occupied;
    for (const auto& entry : root["records"].toArray()) {
        const auto o = entry.toObject();
        const auto text = o["date"].toString();
        JournalRecord r{o["id"].toString(), o["title"].toString(), parseDate(text), {}};
        if (!o["date"].isString() || ((!text.isEmpty() || version_ < 3) && !r.date.isValid()) || !o["layers"].isArray()) return;
        if (version_ >= 2) {
            if (!o["diary"].isBool() || !o["photos"].isArray() || !o["wornIds"].isArray() || !o["scene"].isString() || !o["weather"].isString() || !o["notes"].isString()) return;
            r.diary = o["diary"].toBool(); r.rating = o["rating"].toInt(-1);
            r.scene = o["scene"].toString(); r.weather = o["weather"].toString(); r.notes = o["notes"].toString();
            for (const auto& p : o["photos"].toArray()) r.photos << p.toString();
            for (const auto& g : o["wornIds"].toArray()) r.wornIds << g.toString();
        }
        if (version_ < 3) {
            if (!r.diary) r.calendarDates.append(r.date);
            r.createdAt = r.updatedAt = legacyTime;
        } else {
            if (!o["portfolio"].isBool() || !o["calendarDates"].isArray() || !o["todayDates"].isArray() || !o["styleTags"].isArray()) return;
            r.portfolio = o["portfolio"].toBool();
            for (const auto& d : o["calendarDates"].toArray()) r.calendarDates << parseDate(d.toString());
            for (const auto& d : o["todayDates"].toArray()) {
                const auto date = parseDate(d.toString());
                if (occupied.contains(date)) return;
                occupied.insert(date); r.todayDates << date;
            }
            for (const auto& tag : o["styleTags"].toArray()) r.styleTags << tag.toString();
            r.createdAt = QDateTime::fromString(o["createdAt"].toString(), Qt::ISODateWithMs);
            r.updatedAt = QDateTime::fromString(o["updatedAt"].toString(), Qt::ISODateWithMs);
        }
        if (!r.createdAt.isValid() || !r.updatedAt.isValid() || r.updatedAt < r.createdAt) return;
        for (const auto& v : o["layers"].toArray()) {
            const auto l = v.toObject();
            for (const auto key : {"x", "y", "scale", "rotation", "z"}) if (!l[key].isDouble()) return;
            r.layers.append({l["garmentId"].toString(), {l["x"].toDouble(), l["y"].toDouble()}, l["scale"].toDouble(), l["rotation"].toDouble(), l["z"].toDouble()});
        }
        if (!valid(r) || r.id.isEmpty() || ids.contains(r.id)) return;
        ids.insert(r.id); loaded.append(r);
    }
    records_ = loaded; error_.clear(); valid_ = true;
}
const JournalRecord* JournalStore::find(const QString& id) const {
    for (const auto& r : records_) if (r.id == id) return &r;
    return nullptr;
}
QString JournalStore::photoPath(const QString& key) const {
    if (QUuid(key).isNull() || QUuid(key).toString(QUuid::WithoutBraces) != key) return {};
    return QDir(QFileInfo(path_).absolutePath()).filePath("journal-photos/" + key);
}
bool JournalStore::save(JournalRecord& record, const QStringList& importFiles) {
    if (!valid_) return false;
    if (!valid(record)) { error_ = "日期、名称或图层无效。"; return false; }
    auto next = records_; auto r = record;
    const auto* original = find(r.id);
    if (r.id.isEmpty()) r.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    else if (!original) { error_ = "记录已不存在。"; return false; }
    const auto now = QDateTime::currentDateTimeUtc();
    r.createdAt = original ? original->createdAt : now;
    r.updatedAt = original ? std::max(original->updatedAt, now) : now;
    for (const auto& p : r.photos) if (!original || !original->photos.contains(p)) { error_ = "照片引用无效。"; return false; }
    QStringList created;
    for (const auto& source : importFiles) {
        const auto key = QUuid::createUuid().toString(QUuid::WithoutBraces);
        const auto dest = photoPath(key);
        if (!QDir().mkpath(QFileInfo(dest).absolutePath()) || !QFile::copy(source, dest)) { error_ = "无法复制原图。"; for (const auto& p : created) QFile::remove(p); return false; }
        created << dest;
        QFile::setPermissions(dest, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
        if (QImageReader(dest).read().isNull()) { error_ = "照片不能解码，未保存本次修改。"; for (const auto& p : created) QFile::remove(p); return false; }
        r.photos << key;
    }
    for (auto& entry : next) {
        if (entry.id == r.id) entry = r;
        else if (entry.todayDates.removeIf([&](QDate d){ return r.todayDates.contains(d); }))
            entry.updatedAt = std::max(entry.updatedAt, now);
    }
    if (!original) next.append(r);
    if (!commit(next)) { for (const auto& p : created) QFile::remove(p); return false; }
    record = r; return true;
}
bool JournalStore::importPortfolio(const QList<JournalRecord>& works) {
    if (!valid_) return false;
    auto next = records_;
    QSet<QString> ids;
    const auto now = QDateTime::currentDateTimeUtc();
    for (auto work : works) {
        if (find(work.id)) continue;
        if (QUuid(work.id).isNull() || ids.contains(work.id) || !valid(work) || !work.portfolio || work.diary || work.date.isValid() || !work.wornIds.isEmpty() || !work.photos.isEmpty() || !work.todayDates.isEmpty() || !work.calendarDates.isEmpty()) {
            error_ = "导入作品的标识、图层或关联信息无效。"; return false;
        }
        ids.insert(work.id);
        work.createdAt = work.updatedAt = now;
        next.append(work);
    }
    return ids.isEmpty() || commit(next);
}
const JournalRecord* JournalStore::todayWork(QDate date) const {
    for (const auto& r : records_) if (r.todayDates.contains(date)) return &r;
    return nullptr;
}
bool JournalStore::unlinkToday(QDate date) {
    if (!valid_) return false;
    const auto* work = todayWork(date);
    if (!work) { error_ = "当日没有关联作品。"; return false; }
    auto r = *work; r.todayDates.removeAll(date);
    return save(r);
}
bool JournalStore::unlinkCalendar(const QString& id, QDate date) {
    if (!valid_) return false;
    const auto* work = find(id);
    if (!work || !work->calendarDates.contains(date)) { error_ = "作品未关联此日历日期。"; return false; }
    auto r = *work; r.calendarDates.removeAll(date);
    return save(r);
}
bool JournalStore::unlinkPortfolio(const QString& id) {
    if (!valid_) return false;
    const auto* work = find(id);
    if (!work || !work->portfolio) { error_ = "作品不在个人作品集中。"; return false; }
    auto r = *work; r.portfolio = false;
    return save(r);
}
bool JournalStore::remove(const QString& id) {
    if (!valid_) return false;
    auto next = records_;
    if (!next.removeIf([&](const auto& r){ return r.id == id; })) { error_ = "记录已不存在。"; return false; }
    return commit(next);
}
bool JournalStore::commit(const QList<JournalRecord>& next) {
    if (!QDir().mkpath(QFileInfo(path_).absolutePath())) { error_ = "无法创建个人存档目录。"; return false; }
    QLockFile lock(path_ + ".lock");
    if (!lock.tryLock()) { error_ = "个人存档正被使用，请稍后重试。"; return false; }
    QFile previous(path_);
    if (previous.exists() != existed_ || (existed_ && (!previous.open(QIODevice::ReadOnly) || previous.readAll() != snapshot_))) {
        error_ = "个人存档已在其他位置修改，请重新打开后再编辑。"; return false;
    }
    previous.close();
    if (version_ < 3) {
        QString backup = path_ + QString(".v%1.bak").arg(version_);
        if (QFileInfo::exists(backup)) backup += "." + QUuid::createUuid().toString(QUuid::WithoutBraces);
        QSaveFile copy(backup);
        if (!copy.open(QIODevice::WriteOnly) || copy.write(snapshot_) != snapshot_.size() || !copy.commit()) { error_ = "无法备份旧存档，未执行迁移。"; return false; }
    }
    QJsonArray entries;
    for (const auto& r : next) {
        QJsonArray layers;
        for (const auto& l : r.layers) layers.append(QJsonObject{{"garmentId", l.garmentId}, {"x", l.pos.x()}, {"y", l.pos.y()}, {"scale", l.scale}, {"rotation", l.rotation}, {"z", l.z}});
        entries.append(QJsonObject{{"id", r.id}, {"title", r.title}, {"date", r.date.toString(Qt::ISODate)}, {"layers", layers}, {"diary", r.diary}, {"photos", QJsonArray::fromStringList(r.photos)}, {"wornIds", QJsonArray::fromStringList(r.wornIds)}, {"rating", r.rating}, {"scene", r.scene}, {"weather", r.weather}, {"notes", r.notes},
                                   {"portfolio", r.portfolio}, {"calendarDates", encodeDates(r.calendarDates)}, {"todayDates", encodeDates(r.todayDates)},
                                   {"styleTags", QJsonArray::fromStringList(r.styleTags)}, {"createdAt", r.createdAt.toUTC().toString(Qt::ISODateWithMs)}, {"updatedAt", r.updatedAt.toUTC().toString(Qt::ISODateWithMs)}});
    }
    const auto bytes = QJsonDocument(QJsonObject{{"version", 3}, {"records", entries}}).toJson();
    QSaveFile file(path_);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit()) { error_ = file.errorString(); return false; }
    QSet<QString> retained;
    for (const auto& r : next) for (const auto& p : r.photos) retained.insert(p);
    for (const auto& r : records_) for (const auto& p : r.photos) if (!retained.contains(p)) QFile::remove(photoPath(p));
    version_ = 3; snapshot_ = bytes; existed_ = true; records_ = next; error_.clear(); return true;
}
