#include "Catalog.h"

#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QImageReader>
#include <QPixmapCache>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QSet>
#include <QLockFile>
#include <QSaveFile>
#include <QStandardPaths>
#include <QRegularExpression>
#include <QUuid>

namespace {
QDir catalogDir() {
    return QDir(QCoreApplication::applicationDirPath() + QStringLiteral("/resources/catalog"));
}

Garment decode(const QJsonObject& o) {
    Garment g{o["id"].toString(), o["name"].toString(), o["category"].toString(), o["color"].toString(),
              o["brand"].toString(), o["image"].toString(), o["subcategory"].toString(), o["season"].toString(), o["material"].toString()};
    auto list = [](const QJsonValue& value) {
        if (value.isString()) return Catalog::values(value.toString());
        QStringList result;
        for (const auto item : value.toArray()) {
            const auto text = item.toString().trimmed();
            if (!text.isEmpty() && !result.contains(text)) result.append(text);
        }
        return result;
    };
    g.season = list(o.contains("seasons") ? o["seasons"] : o["season"]).join("、");
    g.material = list(o.contains("materials") ? o["materials"] : o["material"]).join("、");
    g.styleTags = list(o["styleTags"]);
    if (g.category == "包包及配饰") {
        const auto path = QDir::fromNativeSeparators(o["sourcePath"].toString());
        g.category = path.contains("/bags/") ? "包袋" : "配饰";
    } else if (g.category == "包" || g.category == "包包") g.category = "包袋";
    return g;
}

bool readUser(const QString& path, QJsonArray& entries) {
    QFile file(path);
    if (!file.exists()) return true;
    if (!file.open(QIODevice::ReadOnly)) return false;
    const auto doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isArray() || file.error() != QFileDevice::NoError) return false;
    QSet<QString> ids;
    for (const auto entry : doc.array()) {
        const auto g = decode(entry.toObject());
        if (g.id.isEmpty() || g.name.isEmpty() || ids.contains(g.id) || QUuid(g.id).isNull() ||
            (!g.image.isEmpty() && g.image != "imports/" + g.id + ".png")) return false;
        ids.insert(g.id);
    }
    entries = doc.array();
    return true;
}
}

Catalog::Catalog(const QString& userDataRoot)
    : userRoot_(userDataRoot.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) : userDataRoot) {
    QJsonArray entries;
    if (readUser(QDir(userRoot_).filePath("wardrobe.json"), entries)) {
        for (const auto entry : entries) {
            const auto garment = decode(entry.toObject());
            personalIds_.insert(garment.id);
            garments.append(garment);
        }
    } else qWarning() << "Invalid user wardrobe; changes will be blocked.";
    QFile file(catalogDir().filePath(QStringLiteral("catalog.json")));
    if (!file.open(QIODevice::ReadOnly)) {
        qWarning() << "Cannot open catalog:" << file.fileName();
        return;
    }
    QJsonParseError error;
    const auto doc = QJsonDocument::fromJson(file.readAll(), &error);
    if (error.error != QJsonParseError::NoError || !doc.isObject()) {
        qWarning() << "Invalid catalog JSON:" << error.errorString();
        return;
    }
    const auto root = doc.object();
    QSet<QString> ids;
    for (const auto value : root.value("garments").toArray()) {
        const auto o = value.toObject();
        auto g = decode(o);
        if (g.id.isEmpty() || ids.contains(g.id) || isPersonal(g.id)) {
            qWarning() << "Empty or duplicate garment ID:" << g.id;
            continue;
        }
        ids.insert(g.id);
        garments.append(g);
    }
    for (const auto value : root.value("outfits").toArray()) {
        const auto o = value.toObject();
        Outfit outfit{o.value("name").toString(), o.value("reason").toString(), {},
                      QDate::fromString(o.value("date").toString(), Qt::ISODate)};
        outfit.scene = o.value("scene").toString();
        for (const auto tag : o.value("tags").toArray()) outfit.tags.append(tag.toString());
        for (const auto item : o.value("items").toArray()) {
            const auto id = item.toString();
            if (!ids.contains(id)) {
                qWarning() << "Unknown garment in outfit:" << outfit.name << id;
                continue;
            }
            outfit.items.append(id);
        }
        if (!outfit.items.isEmpty()) outfits.append(outfit);
    }
}

const Garment* Catalog::find(const QString& id) const {
    for (const auto& g : garments) if (g.id == id) return &g;
    return nullptr;
}

bool Catalog::isPersonal(const QString& id) const { return personalIds_.contains(id); }

QStringList Catalog::values(const QString& text) {
    QStringList result;
    for (const auto& part : text.split(QRegularExpression("[,，、;；]+"), Qt::SkipEmptyParts)) {
        const auto value = part.trimmed();
        if (!value.isEmpty() && !result.contains(value)) result.append(value);
    }
    return result;
}

QStringList Catalog::categories() { return {"上衣", "下装", "外套", "连衣裙", "鞋履", "包袋", "配饰"}; }

QStringList Catalog::subcategories(const QString& category) {
    if (category == "包袋") return {"双肩包", "单肩包", "手提包", "斜挎包", "托特包"};
    if (category == "配饰") return {"帽子", "围巾", "腰带", "首饰", "眼镜"};
    return {};
}

bool Catalog::addGarment(Garment g, const QString& sourceImage, QString* id, QString* error) {
    auto fail = [error](const QString& why) { if (error) *error = why; return false; };
    g.name = g.name.trimmed();
    if (g.name.isEmpty() || !categories().contains(g.category)) return fail("请输入名称并选择分类。");
    const auto subs = subcategories(g.category);
    if (!subs.isEmpty() && !subs.contains(g.subcategory)) return fail("请选择对应的子类别。");
    QDir dir(userRoot_);
    if (userRoot_.isEmpty() || !dir.mkpath(".")) return fail("无法创建衣橱目录。");
    QLockFile lock(dir.filePath("wardrobe.lock"));
    if (!lock.tryLock(0)) return fail("衣橱正被其他窗口写入，请稍后再试。");
    const auto path = dir.filePath("wardrobe.json");
    QJsonArray entries;
    if (!readUser(path, entries)) return fail("原衣橱文件无法读取，未覆盖原记录。");
    g.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    g.image.clear();
    if (!sourceImage.isEmpty()) {
        QImageReader reader(sourceImage);
        reader.setAutoTransform(true);
        const auto image = reader.read();
        if (image.isNull()) return fail("无法读取所选图片。");
        g.image = "imports/" + g.id + ".png";
        QSaveFile copy(dir.filePath(g.image));
        if (!dir.mkpath("imports") || !copy.open(QIODevice::WriteOnly) || !image.save(&copy, "PNG") || !copy.commit())
            return fail("无法保存图片副本。");
    }
    entries.append(QJsonObject{{"id",g.id},{"name",g.name},{"category",g.category},{"subcategory",g.subcategory},
                               {"color",g.color},{"brand",g.brand},{"image",g.image},{"seasons",QJsonArray::fromStringList(values(g.season))},
                               {"materials",QJsonArray::fromStringList(values(g.material))},{"styleTags",QJsonArray::fromStringList(g.styleTags)}});
    const auto data = QJsonDocument(entries).toJson();
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit()) {
        if (!g.image.isEmpty()) QFile::remove(dir.filePath(g.image));
        return fail("衣橱保存失败，原记录未改动。");
    }
    personalIds_.insert(g.id);
    garments.append(g);
    if (id) *id = g.id;
    return true;
}

QString Catalog::imagePath(const Garment& g) const {
    if (!QUuid(g.id).isNull() && g.image == "imports/" + g.id + ".png") return QDir(userRoot_).filePath(g.image);
    const auto path = QDir::cleanPath(g.image);
    return path.startsWith("images/") ? catalogDir().filePath(path) : QString();
}

QPixmap Catalog::pixmap(const Garment& g, QSize size) const {
    if (size.isEmpty()) return {};
    const auto path = imagePath(g);
    QPixmap source;
    const auto key = QStringLiteral("catalog:%1:%2:%3x%4").arg(g.id, path).arg(size.width()).arg(size.height());
    if (QPixmapCache::find(key, &source)) return source;
    auto read = [&](const QString& relative, QSize limit) {
        QImageReader reader(relative);
        const QSize native = reader.size();
        if (!native.isValid()) return QPixmap();
        reader.setScaledSize(native.scaled(limit, Qt::KeepAspectRatio));
        return QPixmap::fromImage(reader.read());
    };
    if (!g.id.contains('/') && !g.id.contains('\\'))
        source = read(catalogDir().filePath(QStringLiteral("images/products/cutouts/%1.png").arg(g.id)), size);
    if (source.isNull() && !path.isEmpty()) {
        const int margin = qMax(1, qMin(size.width(), size.height()) / 24);
        const QSize content(qMax(1, size.width() - 2 * margin), qMax(1, size.height() - 2 * margin));
        const auto photo = read(path, content.boundedTo(QSize(720,720)));
        if (g.image.startsWith("imports/")) source = photo;
        else if (!photo.isNull()) {
            source = QPixmap((photo.size() + QSize(2 * margin, 2 * margin)).boundedTo(size));
            source.fill(QColor("#faf5eb"));
            QPainter paper(&source);
            paper.drawPixmap((source.width()-photo.width())/2, (source.height()-photo.height())/2, photo);
        }
    }
    if (!source.isNull()) {
        QPixmapCache::insert(key, source);
        return source;
    }
    QPixmap placeholder(size);
    placeholder.fill(Qt::transparent);
    QPainter p(&placeholder);
    p.setRenderHint(QPainter::Antialiasing);
    const qreal scale = qMin(size.width(), size.height()) / 100.0;
    p.translate(size.width() / 2.0, size.height() / 2.0);
    p.scale(scale, scale);
    p.setPen(QPen(QColor("#a59e96"), 2.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawArc(QRectF(-5, -19, 10, 10), -90 * 16, 270 * 16);
    QPolygonF hanger;
    hanger << QPointF(0, -9) << QPointF(0, -5) << QPointF(-24, 10) << QPointF(24, 10) << QPointF(0, -5);
    p.drawPolyline(hanger);
    return placeholder;
}
