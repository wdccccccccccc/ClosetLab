#pragma once

#include "data/Weather.h"
#include <QSet>
#include <QWidget>

class QLabel;
class QPushButton;
class EditorialFlatLay;
class QListWidget;
class QHBoxLayout;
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
    void loadLook(int index);
    void refresh();
    void showPiece(const QString& id);
    void refreshAccessories(bool rotate = false);
    const Catalog& catalog_;
    int current_ = 0;
    QStringList ids_, originalIds_;
    QString selected_, accessory_;
    WeatherService weather_;
    Outfit personal_;
    int variant_ = 0;
    QLabel *weatherInfo_, *weatherIcon_, *colorAnalysis_;
    QString city_;
    double latitude_=0, longitude_=0;
    QComboBox *occasion_, *style_;
    QPushButton *calendar_;
    QSet<QString> seenAccessories_;
    QLabel *name_, *reason_, *scene_, *tags_, *edition_, *pieceImage_, *pieceName_, *pieceInfo_;
    QLabel *accTitle_, *accImage_, *accName_, *accReason_, *accInfo_;
    QPushButton *favorite_, *edit_, *contents_, *next_, *replace_, *accNext_, *accView_, *accOpen_, *accFavorite_;
    QComboBox* candidates_;
    QListWidget* pieces_;
    EditorialFlatLay* flatLay_;
    QStackedWidget* notes_;
    QHBoxLayout* alternatives_;
};
