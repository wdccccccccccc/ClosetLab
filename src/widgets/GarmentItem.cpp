#include "GarmentItem.h"
#include <QCursor>

GarmentItem::GarmentItem(const QString& id, const QPixmap& pixmap)
    : QGraphicsPixmapItem(pixmap), id_(id) {
    setFlags(ItemIsMovable | ItemIsSelectable);
    setShapeMode(BoundingRectShape);
    setTransformationMode(Qt::SmoothTransformation);
    const auto center = boundingRect().center();
    setOffset(-center);
    setTransformOriginPoint(0, 0);
    setCursor(Qt::OpenHandCursor);
}
