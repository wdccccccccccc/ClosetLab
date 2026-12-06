#pragma once

#include "data/Catalog.h"
#include <QDate>
#include <QMap>
#include <QWidget>

class QLabel;
class QGridLayout;
class QVBoxLayout;

class CalendarPage : public QWidget {
public:
    explicit CalendarPage(const Catalog& catalog, QWidget* parent = nullptr);

private:
    void showDate(QDate date);
    void refreshRecord();
    QList<int> recorded(QDate date) const;
    void appendOutfit(int index, const QString& source);
    QMap<QDate, int> plans_;

    const Catalog& catalog_;
    QDate selected_;
    QLabel* monthLabel_;
    QGridLayout* days_;
    QVBoxLayout* record_;
};
