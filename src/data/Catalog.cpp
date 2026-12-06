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

namespace {
QDir catalogDir() {
    return QDir(QCoreApplication::applicationDirPath() + QStringLiteral("/resources/catalog"));
}
}

Catalog::Catalog() {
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
        Garment g{o.value("id").toString(), o.value("name").toString(),
                  o.value("category").toString(), o.value("color").toString(),
                  o.value("brand").toString(), o.value("image").toString()};
        if (g.id.isEmpty() || ids.contains(g.id)) {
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

QPixmap Catalog::pixmap(const Garment& g, QSize size) const {
    if (size.isEmpty()) return {};
    const auto path = QDir::cleanPath(g.image);
    QPixmap source;
    const auto key = QStringLiteral("catalog:%1:%2:%3x%4").arg(g.id, path).arg(size.width()).arg(size.height());
    if (QPixmapCache::find(key, &source)) return source;
    auto read = [&](const QString& relative, QSize limit) {
        QImageReader reader(catalogDir().filePath(relative));
        const QSize native = reader.size();
        if (!native.isValid()) return QPixmap();
        reader.setScaledSize(native.scaled(limit, Qt::KeepAspectRatio));
        return QPixmap::fromImage(reader.read());
    };
    if (!g.id.contains('/') && !g.id.contains('\\'))
        source = read(QStringLiteral("images/products/cutouts/%1.png").arg(g.id), size);
    if (source.isNull() && path.startsWith(QStringLiteral("images/"))) {
        const int margin = qMax(1, qMin(size.width(), size.height()) / 24);
        const QSize content(qMax(1, size.width() - 2 * margin), qMax(1, size.height() - 2 * margin));
        const auto photo = read(path, content.boundedTo(QSize(720,720)));
        if (!photo.isNull()) {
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
