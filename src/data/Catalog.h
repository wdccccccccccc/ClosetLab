#pragma once

#include <QDate>
#include <QList>
#include <QPixmap>
#include <QSize>
#include <QStringList>

struct Garment {
    QString id, name, category, color, brand, image;
    QString subcategory, season, material;
    QStringList styleTags;
    QString filterCategory() const { return category.trimmed(); }
    QStringList tags() const {
        QStringList result{filterCategory(), subcategory, color.trimmed(), brand.trimmed(), season, material};
        result.append(styleTags);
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
    explicit Catalog(const QString& userDataRoot = {});
    QList<Garment> garments;
    QList<Outfit> outfits;
    const Garment* find(const QString&) const;
    QPixmap pixmap(const Garment&, QSize) const;
    QString imagePath(const Garment&) const;
    static QStringList categories();
    static QStringList subcategories(const QString& category);
    bool addGarment(Garment garment, const QString& sourceImage, QString* id = nullptr, QString* error = nullptr);
private:
    QString userRoot_;
};
