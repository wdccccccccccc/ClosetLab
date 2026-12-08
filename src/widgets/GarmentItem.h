#pragma once

#include <QGraphicsPixmapItem>
#include <QString>

class GarmentItem final : public QGraphicsPixmapItem {
public:
    enum { Type = UserType + 1 };
    GarmentItem(const QString& id, const QPixmap& pixmap);
    QPainterPath shape() const override;
    int type() const override { return Type; }
    const QString& garmentId() const { return id_; }

private:
    QString id_;
};
