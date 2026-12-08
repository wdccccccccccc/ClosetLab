#pragma once

#include <map>
#include <QDate>
#include <QList>
#include <QPixmap>
#include <QSize>
#include <QSet>
#include <QStringList>

struct Garment {
    QString id, name, category, color, brand, image;
    QString subcategory, season, material;
    QStringList styleTags;
    QString warmth = QStringLiteral("未知");
    enum class Source { Example, Personal };
    Source source = Source::Example;
    QString filterCategory() const { return category.trimmed(); }
    QStringList tags() const {
        QStringList result{filterCategory(), subcategory, color.trimmed(), brand.trimmed(), season, material, warmth};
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
    bool isPersonal(const QString& id) const;
    static QStringList values(const QString& text);
    QPixmap pixmap(const Garment&, QSize, bool originalOnly = false) const;
    QPixmap canvasPixmap(const Garment&) const;
    QString imagePath(const Garment&) const;
    static QStringList categories();
    static QStringList subcategories(const QString& category);
    bool addGarment(Garment garment, const QString& sourceImage, QString* id = nullptr, QString* error = nullptr);
    const Garment* findArchived(const QString&) const;
    static QStringList warmthLevels();
    bool updateGarment(const Garment&, QString* error = nullptr);
    enum class Examples { Clothing, Accessories, All };
    int exampleCount(Examples group, bool hidden = false) const;
    bool setExamplesHidden(Examples group, bool hide, QString* error = nullptr);
private:
    void rebuild();
    QString userRoot_;
    std::map<QString,Garment> records_;
    QStringList order_;
    QList<Outfit> originalOutfits_;
    QSet<QString> hidden_;
};
