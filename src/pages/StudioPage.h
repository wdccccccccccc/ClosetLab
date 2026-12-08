#pragma once

#include "data/Catalog.h"
#include "data/JournalStore.h"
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
    Q_OBJECT
public:
    explicit StudioPage(const Catalog& catalog, QWidget* parent = nullptr);
    ~StudioPage() override;
    void setCalendarEditMode(bool active);
    void loadOutfit(const QStringList& ids);
    QList<JournalLayer> composition() const;
    bool restoreRecord(const JournalRecord& record);
    void markSaved(const QString& id);
    QString editingId() const { return editingId_; }
signals:
    void saveJournalRequested(bool asCopy);
    void openCalendarRequested();
public slots:
    void refreshInventory();

private:
    bool replaceCanvas(const QList<JournalLayer>& layers, const QString& id);
    QPushButton* calendarButton_;
    bool calendarEditMode_ = false;
    QString editingId_;
    QList<JournalLayer> baseline_;
    void refreshLibrary();
    void addSelected();
    GarmentItem* addItem(const Garment& garment, const QPointF& center);
    GarmentItem* selected() const;
    void refreshInspector();
    void moveLayer(int offset);
    QListWidget* layers_;
    QPushButton* forward_;
    QPushButton* backward_;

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
