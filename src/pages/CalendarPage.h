#pragma once
#include "data/Catalog.h"
#include "data/JournalStore.h"
#include <QMap>
#include <QPointer>
#include <QWidget>

class QLabel;
class QScrollArea;
class QDateEdit;
class QGridLayout;
class QVBoxLayout;
class StudioPage;
class CalendarPage : public QWidget {
    Q_OBJECT
public:
    explicit CalendarPage(const Catalog& catalog, QWidget* parent = nullptr, const QString& journalDirectory = {});
    void refreshCatalog();
    JournalStore* workStore() { return &store_; }
    void refreshWorks();
    void scheduleWork(QString id);
    void bindStudio(StudioPage* studio);
    void saveFromToday(const QString& title, const QStringList& ids);
signals:
    void openStudioRequested();
    void worksChanged();
private:
    void showDate(QDate date);
    void refreshRecord();
    QList<int> recorded(QDate date) const;
    void appendOutfit(int index, const QString& source);
    void appendRecord(const JournalRecord& record);
    bool editAndSave(JournalRecord& record);
    void editWork(const QString& id);
    QString editingWork_;
    QDate editingDate_;
    QMap<QDate, int> plans_;
    JournalStore store_;
    QPointer<StudioPage> studio_;
    const Catalog& catalog_;
    QDate selected_;
    QScrollArea* scroll_;
    QLabel* monthLabel_;
    QDateEdit* jump_;
    QGridLayout* days_;
    QVBoxLayout* record_;
};
