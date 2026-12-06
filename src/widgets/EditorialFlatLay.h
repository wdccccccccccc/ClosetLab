#pragma once

#include "data/Catalog.h"
#include <QWidget>

class EditorialFlatLay : public QWidget {
    Q_OBJECT
public:
    explicit EditorialFlatLay(const Catalog& catalog, QWidget* parent = nullptr);
    void setOutfit(const QStringList& ids);
    QSize sizeHint() const override { return QSize(570, 410); }
protected:
    void paintEvent(QPaintEvent*) override;
private:
    struct Piece { QPixmap image, shadow; int role; QRectF box; qreal angle; };
    const Catalog& catalog_;
    QList<Piece> pieces_;
    int plate_ = 0;
};
