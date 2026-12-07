#pragma once

#include "data/Weather.h"
#include <QWidget>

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
signals:
    void calendarSaveRequested(QString title, QStringList ids);
    void editRequested(const QStringList& ids);
    void viewGarmentRequested(const QString& id);
private:
    QString styleFilter() const;
    void rebuild(bool preserve);
    void loadLook(int index);
    void refresh();
    void showPiece(const QString& id);
    const Catalog& catalog_;
    int current_ = -1;
    QList<Outfit> looks_;
    Outfit displayed_;
    QStringList ids_;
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