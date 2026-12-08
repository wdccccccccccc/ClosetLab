#pragma once

#include "data/Catalog.h"
#include "data/JournalStore.h"
#include <QStringList>
#include <QWidget>

class QComboBox;
class QGraphicsScene;
class QGraphicsView;
class QTabBar;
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
    enum class Source { Studio, Calendar, Today, Portfolio };
    void bindWorks(JournalStore* store) { store_ = store; }
    bool startEdit(const JournalRecord& record, Source source);
    void setCalendarEditMode(bool active);
    void loadOutfit(const QStringList& ids);
    QList<JournalLayer> composition() const;
    bool restoreRecord(const JournalRecord& record);
    void markSaved(const QString& id);
    QString editingId() const { return editingId_; }
    bool confirmExit();
    bool closingTab() const { return resolvingClose_; }
    void setCalendarDate(QDate date) { calendarDate_ = date; }
    void refreshActiveWork();
signals:
    void saveJournalRequested(bool asCopy);
    void prepareCalendarSave(QDate date);
    void openCalendarRequested();
    void openTodayRequested();
    void openPortfolioRequested();
    void worksChanged();
public slots:
    void refreshInventory();

private:
    struct Tab {
        QGraphicsScene* scene = nullptr;
        QList<JournalLayer> baseline;
        QString id;
        JournalRecord draft;
        Source source = Source::Studio;
        QDate todayDate, calendarDate;
    };
    QList<Tab> documents_;
    int active_ = -1;
    QTabBar* tabs_;
    QGraphicsView* view_;
    QDate calendarDate_;
    bool resolvingClose_ = false;
    void addTab();
    void activate(int index);
    void stash();
    void updateTab();
    void closeTab(int index);
    bool resolveDirty();
    void saveCalendar(bool copy);
    bool replaceCanvas(const QList<JournalLayer>& layers, const QString& id);
    QPushButton* calendarButton_;
    void setSource(Source source);
    void returnToSource();
    void saveWork(bool portfolio, bool calendar);
    bool canUpdate();
    Source source_ = Source::Studio;
    JournalStore* store_ = nullptr;
    JournalRecord draft_;
    QDate todayEditDate_;
    QLabel* sourceLabel_;
    QPushButton* workButton_;
    QPushButton* copyButton_;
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
