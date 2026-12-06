#pragma once

#include "data/Catalog.h"
#include <QStringList>
#include <QWidget>

class QComboBox;
class QGraphicsScene;
class QLabel;
class QListWidget;
class QPushButton;
class QSlider;
class GarmentItem;

class StudioPage final : public QWidget {
public:
    explicit StudioPage(const Catalog& catalog, QWidget* parent = nullptr);
    ~StudioPage() override;
    void loadOutfit(const QStringList& ids);

private:
    void refreshLibrary();
    void addSelected();
    GarmentItem* addItem(const Garment& garment, const QPointF& center);
    GarmentItem* selected() const;
    void refreshInspector();

    const Catalog& catalog_;
    QGraphicsScene* scene_;
    QComboBox* categories_;
    QListWidget* library_;
    QPushButton* add_;
    QLabel* name_;
    QLabel* details_;
    QSlider* scale_;
    QSlider* rotation_;
    QLabel* scaleValue_;
    QLabel* rotationValue_;
    QPushButton* remove_;
};
