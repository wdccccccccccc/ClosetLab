#pragma once

#include <QDate>
#include <QList>
#include <QPixmap>
#include <QSize>
#include <QStringList>

struct Garment {
    QString id, name, category, color, brand, image;
    QString filterCategory() const {
        const auto value = category.trimmed();
        if (value == QStringLiteral("包") || value == QStringLiteral("包包") || value == QStringLiteral("配饰"))
            return QStringLiteral("包包及配饰");
        return value;
    }
    QStringList tags() const {
        QStringList result{category.trimmed(), color.trimmed(), brand.trimmed()};
        result.removeAll(QString());
        return result;
    }
};

struct Outfit {
    QString name, reason;
    QStringList items;
    QDate date;
    QString scene;
    QStringList tags;
};

class Catalog {
public:
    Catalog();
    QList<Garment> garments;
    QList<Outfit> outfits;
    const Garment* find(const QString&) const;
    QPixmap pixmap(const Garment&, QSize) const;
};
