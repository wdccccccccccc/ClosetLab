#pragma once

#include <QJsonObject>
#include <QMetaType>
#include <QStringList>
#include <QVector>

struct LookItem {
    QString id, name, category, subcategory, color, material, role, wearing;
};

struct LookRights {
    QString status, display, web, online, cache, process, distribute;
    QString evidence, territory, expires, portraitEvidence;
};

struct Look {
    QString id, title, image, description, wearing, photographer, publisher, source, attribution;
    QStringList styles, seasons, scenes;
    QVector<LookItem> items;
    QString review, sha256;
    LookRights rights;
    QJsonObject audit;
};

struct LookTransfer { QString lookId; QStringList itemIds; };
Q_DECLARE_METATYPE(LookTransfer)

class LookCatalog {
public:
    explicit LookCatalog(const QString& root = QString(), bool testMode = false);
    const QVector<Look>& looks() const { return looks_; }
    const Look* find(const QString& id) const;
    bool testMode() const { return testMode_; }
    QString error() const { return error_; }
private:
    QVector<Look> looks_;
    bool testMode_;
    QString error_;
};
