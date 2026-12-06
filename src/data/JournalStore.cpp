#include "JournalStore.h"
#include <QDir>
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
bool valid(const JournalRecord& r) {
    if (r.title.trimmed().isEmpty() || !r.date.isValid() || r.layers.isEmpty()) return false;
    for (const auto& l : r.layers)
        if (l.garmentId.isEmpty() || !std::isfinite(l.pos.x()) || !std::isfinite(l.pos.y()) || !std::isfinite(l.scale) || l.scale <= 0 || !std::isfinite(l.rotation) || !std::isfinite(l.z)) return false;
    return true;
}
}
JournalStore::JournalStore(const QString& directory) {
    path_ = QDir(directory.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) : directory).filePath("calendar-journal.json");
    QFile file(path_);
    existed_ = file.exists();
    if (!existed_) { valid_ = true; return; }
    if (!file.open(QIODevice::ReadOnly)) { error_ = file.errorString(); return; }
    snapshot_ = file.readAll();
    auto root = QJsonDocument::fromJson(snapshot_).object();
    error_ = QStringLiteral("个人存档格式异常，已禁止覆盖原文件。");
    if (root["version"].toInt() != 1 || !root["records"].isArray()) return;
    QList<JournalRecord> loaded;
    QSet<QString> ids;
    for (const auto& entry : root["records"].toArray()) {
        const auto o = entry.toObject();
        JournalRecord r{o["id"].toString(), o["title"].toString(), QDate::fromString(o["date"].toString(), Qt::ISODate), {}};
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
bool JournalStore::save(JournalRecord& record) {
    if (!valid_) return false;
    if (!valid(record)) { error_ = "日期、名称或图层无效。"; return false; }
    auto next = records_; auto r = record;
    if (r.id.isEmpty()) { r.id = QUuid::createUuid().toString(QUuid::WithoutBraces); next.append(r); }
    else {
        auto it = std::find_if(next.begin(), next.end(), [&](const auto& x){ return x.id == r.id; });
        if (it == next.end()) { error_ = "记录已不存在。"; return false; }
        *it = r;
    }
    if (!commit(next)) return false;
    record = r; return true;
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
    previous.close(); QJsonArray entries;
    for (const auto& r : next) {
        QJsonArray layers;
        for (const auto& l : r.layers) layers.append(QJsonObject{{"garmentId", l.garmentId}, {"x", l.pos.x()}, {"y", l.pos.y()}, {"scale", l.scale}, {"rotation", l.rotation}, {"z", l.z}});
        entries.append(QJsonObject{{"id", r.id}, {"title", r.title}, {"date", r.date.toString(Qt::ISODate)}, {"layers", layers}});
    }
    const auto bytes = QJsonDocument(QJsonObject{{"version", 1}, {"records", entries}}).toJson();
    QSaveFile file(path_);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit()) { error_ = file.errorString(); return false; }
    snapshot_ = bytes; existed_ = true; records_ = next; error_.clear(); return true;
}
