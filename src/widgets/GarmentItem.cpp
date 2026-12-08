#include "GarmentItem.h"
#include <QCursor>
#include <QPainterPath>

GarmentItem::GarmentItem(const QString& id, const QPixmap& pixmap)
    : QGraphicsPixmapItem(pixmap), id_(id) {
    setFlags(ItemIsMovable | ItemIsSelectable);
    setCacheMode(NoCache);
    setShapeMode(BoundingRectShape);
    setTransformationMode(Qt::SmoothTransformation);
    const auto center = boundingRect().center();
    setOffset(-center);
    setTransformOriginPoint(0, 0);
    setCursor(Qt::OpenHandCursor);
}

QPainterPath GarmentItem::shape() const {
    QPainterPath path;
    path.addRect(QRectF(offset(),pixmap().deviceIndependentSize()));
    return path;
}
