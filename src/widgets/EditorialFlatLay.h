#pragma once

#include "data/Catalog.h"
#include "data/JournalStore.h"
#include <QWidget>

class QGraphicsScene;
class EditorialFlatLay : public QWidget {
    Q_OBJECT
public:
    explicit EditorialFlatLay(const Catalog& catalog, QWidget* parent = nullptr);
    ~EditorialFlatLay() override;
    void setOutfit(const QStringList& ids, const QStringList& tags = {}, const QString& scene = {});
    void setLayers(const QList<JournalLayer>& layers);
    QList<JournalLayer> layers() const;
    void selectGarment(const QString& id);
    QString layoutMode() const { return mode_; }
    // Adjust a piece on the current sheet; coordinates are relative to the garment area.
    bool setGarmentPlacement(const QString& id, const QRectF& normalizedBox, qreal angle);
    QSize sizeHint() const override { return QSize(570, 410); }
signals:
    void selectionChanged(const QString& id);
private:
    const Catalog& catalog_;
    QGraphicsScene* sheet_;
    QString mode_ = QStringLiteral("center");
    QString selected_;
    QList<JournalLayer> savedLayers_;
};
