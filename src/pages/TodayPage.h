#pragma once

#include "data/Weather.h"
#include "data/JournalStore.h"
#include <QWidget>
#include <QMap>
class QScrollArea;

class QLabel;
class QPushButton;
class EditorialFlatLay;
class QListWidget;
class QStackedWidget;
class QComboBox;

class TodayPage : public QWidget {
    Q_OBJECT
public:
    explicit TodayPage(const Catalog& catalog, QWidget* parent = nullptr);
    void refreshInventory();
    void bindWorks(JournalStore* store);
    JournalRecord editWork() const;
signals:
    void worksChanged();
    void calendarSaveRequested(QString title, QStringList ids);
    void calendarWorkRequested(QString id);
    void editRequested(const QStringList& ids);
    void viewGarmentRequested(const QString& id);
    void browseAccessoryGroupRequested(const QString& group);
private:
    QString styleFilter() const;
    void rebuild(bool preserve);
    void loadLook(int index);
    void refresh();
    void showPiece(const QString& id);
    const JournalRecord* todayWork() const;
    JournalStore* works_ = nullptr;
    QDate displayDate_;
    QPushButton *restoreAuto_, *regen_, *restoreFavoriteButton_;
    QLabel* accessoryTitle_;
    const Catalog& catalog_;
    int current_ = -1;
    QList<Outfit> looks_;
    Outfit displayed_;
    void recommend();
    void renderAccessories();
    void chooseAccessory(const QString& group, const QString& id);
    void openFavorites();
    void restoreFavorite(const QStringList& ids);
    QStringList baseIds_, included_, ids_;
    QList<AccessoryPick> ranked_;
    QMap<QString,QString> cardIds_;
    QScrollArea* accessoryStrip_;
    QString selected_;
    WeatherService weather_;
    QString city_;
    double latitude_=0, longitude_=0;
    QComboBox *occasion_, *style_, *choices_, *candidates_;
    QPushButton *calendar_, *favorite_, *edit_, *contents_, *next_, *replace_;
    QLabel *name_, *reason_, *scene_, *colorAnalysis_, *shape_, *missing_, *origin_, *edition_, *pieceImage_, *pieceName_, *pieceInfo_;
    QListWidget* pieces_;
    EditorialFlatLay* flatLay_;
    QStackedWidget* notes_;
};