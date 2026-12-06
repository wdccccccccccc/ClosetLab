#include "LookCatalog.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDate>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSet>

namespace {
bool text(const QString& value) { return !value.trimmed().isEmpty(); }

bool list(const QJsonValue& value, QStringList& result) {
    if (!value.isArray()) return false;
    for (const auto entry : value.toArray()) {
        if (!entry.isString() || !text(entry.toString())) return false;
        result.append(entry.toString());
    }
    return true;
}

bool pathFor(const QString& root, const QString& relative, QString& result) {
    static const QRegularExpression part("\\A[A-Za-z0-9_-][A-Za-z0-9_.-]*\\z");
    static const QRegularExpression device("\\A(CON|PRN|AUX|NUL|COM[0-9]|LPT[0-9])(\\.|$)", QRegularExpression::CaseInsensitiveOption);
    result = root;
    for (const auto& name : relative.split('/')) {
        if (!part.match(name).hasMatch() || device.match(name).hasMatch() || name.endsWith('.')) return false;
        result = QDir(result).filePath(name);
        const QFileInfo info(result);
        if (info.isSymLink() || info.isJunction() || (info.exists() && info.canonicalFilePath() != result)) return false;
    }
    return true;
}

bool decode(const QJsonObject& o, const QString& root, bool testMode, Look& l) {
    l.review = o["review"].toString();
    const auto r = o["rights"].toObject();
    l.rights = {r["status"].toString(), r["display"].toString(), r["web"].toString(), r["online"].toString(), r["cache"].toString(), r["process"].toString(), r["distribute"].toString(), r["evidence"].toString(), r["territory"].toString(), r["expires"].toString(), r["portraitEvidence"].toString()};
    const auto& rights = l.rights;
    const bool fixture = testMode && l.review == "test" && rights.status == "test";
    if (!fixture && !(l.review == "approved" && rights.status == "verified")) return false;
    const QStringList permissions{"allow", "deny", "unknown"};
    if (rights.display != "allow" || rights.cache != "allow" || rights.process != "allow" || rights.distribute != "allow" || !permissions.contains(rights.web) || !permissions.contains(rights.online) || !text(rights.evidence) || !text(rights.territory) || !text(rights.portraitEvidence)) return false;
    const QDate expiry = QDate::fromString(rights.expires, Qt::ISODate);
    if (rights.expires != "perpetual" && (!expiry.isValid() || expiry.toString(Qt::ISODate) != rights.expires || expiry < QDate::currentDate())) return false;
    l.id = o["id"].toString(); l.title = o["title"].toString(); l.description = o["description"].toString(); l.wearing = o["wearing"].toString();
    l.photographer = o["photographer"].toString(); l.publisher = o["publisher"].toString(); l.source = o["source"].toString(); l.attribution = o["attribution"].toString();
    if (!text(l.title) || !text(l.photographer) || !text(l.publisher) || !text(l.source) || !text(l.attribution) || !list(o["styles"], l.styles) || !list(o["seasons"], l.seasons) || !list(o["scenes"], l.scenes) || !o["items"].isArray()) return false;
    if (o.contains("audit") && !o["audit"].isObject()) return false;
    l.audit = o["audit"].toObject();
    QSet<QString> ids;
    for (const auto value : o["items"].toArray()) {
        const auto i = value.toObject();
        LookItem item{i["id"].toString(), i["name"].toString(), i["category"].toString(), i["subcategory"].toString(), i["color"].toString(), i["material"].toString(), i["role"].toString(), i["wearing"].toString()};
        if (!text(item.id) || item.id != item.id.trimmed() || ids.contains(item.id) || !text(item.name) || !text(item.category)) return false;
        ids.insert(item.id); l.items.append(item);
    }
    const QString relative = o["image"].toString();
    l.sha256 = o["sha256"].toString().toLower();
    static const QRegularExpression hash("\\A[0-9a-f]{64}\\z");
    if (!o["image"].isString() || (!l.sha256.isEmpty() && !hash.match(l.sha256).hasMatch())) return false;
    if (relative.isEmpty()) return fixture && l.sha256.isEmpty();
    static const QStringList formats{"png", "jpg", "jpeg", "webp"};
    QString path;
    if (!formats.contains(QFileInfo(relative).suffix().toLower()) || !pathFor(root, relative, path)) return false;
    if (!QFileInfo::exists(path)) return fixture;
    QFile file(path);
    QCryptographicHash digest(QCryptographicHash::Sha256);
    if (!QFileInfo(path).isFile() || !file.open(QIODevice::ReadOnly) || !digest.addData(&file) || QString::fromLatin1(digest.result().toHex()) != l.sha256) return false;
    l.image = path;
    return true;
}
}

LookCatalog::LookCatalog(const QString& directory, bool testMode) : testMode_(testMode) {
#ifdef CLOSETLAB_LOCAL_LOOK_ROOT
    if (directory.isEmpty() && !testMode) {
        const QFileInfo localBase(QString::fromUtf8(CLOSETLAB_LOCAL_LOOK_ROOT));
        const QString localRoot = localBase.canonicalFilePath();
        QString index;
        if (localBase.isDir() && !localBase.isSymLink() && !localBase.isJunction() && pathFor(localRoot, "research.json", index)) {
            QFile file(index);
            if (file.open(QIODevice::ReadOnly)) {
                const auto rows = QJsonDocument::fromJson(file.readAll()).array();
                for (const auto row : rows) {
                    const auto o = row.toObject();
                    Look look;
                    look.id = o["id"].toString(); look.title = o["title"].toString();
                    const QString image = o["image"].toString();
                    if (!look.id.startsWith("local-") || find(look.id) || look.title.isEmpty() || !image.endsWith(".png") || !pathFor(localRoot,image,look.image)) continue;
                    QFile preview(look.image); QCryptographicHash digest(QCryptographicHash::Sha256);
                    look.sha256 = o["previewHash"].toString();
                    if (!preview.open(QIODevice::ReadOnly) || !digest.addData(&preview) || QString::fromLatin1(digest.result().toHex()) != look.sha256) continue;
                    look.review = "local-research"; look.rights.status = "unverified";
                    look.source = QStringLiteral("本地参考文件：") + o["file"].toString();
                    look.description = o["reason"].toString(); look.wearing = o["wearing"].toString();
                    look.styles.append(o["style"].toString());
                    for (const auto item : o["items"].toArray()) {
                        const auto fields = item.toArray();
                        if (fields.size() == 3) look.items.append({look.id + "-" + QString::number(look.items.size()+1), fields[0].toString(), fields[1].toString(), {}, fields[2].toString(), {}, {}, {}});
                    }
                    looks_.append(look);
                }
            }
        }
        if (!looks_.isEmpty()) return;
    }
#endif
    const QFileInfo base(directory.isEmpty() ? QCoreApplication::applicationDirPath() + "/resources/looks" : directory);
    const QString root = base.canonicalFilePath();
    QString path;
    if (!base.isDir() || base.isSymLink() || base.isJunction() || !pathFor(root, "manifest.json", path)) { error_ = "Invalid look directory"; return; }
    QFile file(path);
    if (!QFileInfo(path).isFile() || !file.open(QIODevice::ReadOnly)) { error_ = "Cannot read look manifest"; return; }
    const auto doc = QJsonDocument::fromJson(file.readAll());
    const auto obj = doc.object();
    if (file.error() != QFileDevice::NoError || obj["schemaVersion"].toDouble(-1) != 1 || !obj["looks"].isArray()) { error_ = "Invalid look manifest schema"; return; }
    QSet<QString> ids;
    const auto rows = obj["looks"].toArray();
    for (const auto row : rows) {
        const QString id = row.toObject()["id"].toString();
        if (!text(id) || id != id.trimmed() || ids.contains(id)) { error_ = "Missing or ambiguous look ID"; return; }
        ids.insert(id);
    }
    for (const auto row : rows) {
        Look look;
        if (decode(row.toObject(), root, testMode_, look)) looks_.append(look);
        else if (row.toObject()["review"].toString() != "withdrawn" && (testMode_ || row.toObject()["review"].toString() != "test")) error_ = "One or more looks failed validation";
    }
}

const Look* LookCatalog::find(const QString& id) const {
    for (const auto& look : looks_) if (look.id == id) return &look;
    return nullptr;
}
