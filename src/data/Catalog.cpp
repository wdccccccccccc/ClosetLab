#include "Catalog.h"

#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFile>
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
        bool valid = true;
        for (const auto item : o.value("items").toArray()) {
            const auto id = item.toString();
            if (!ids.contains(id)) {
                qWarning() << "Unknown garment in outfit:" << outfit.name << id;
                valid = false;
            }
            outfit.items.append(id);
        }
        if (valid && !outfit.items.isEmpty()) outfits.append(outfit);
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
    if (path.startsWith(QStringLiteral("images/"))) source.load(catalogDir().filePath(path));
    if (!source.isNull()) return source.scaled(size, Qt::KeepAspectRatio, Qt::SmoothTransformation);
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
