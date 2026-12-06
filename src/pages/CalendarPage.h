#pragma once

#include "data/Catalog.h"
#include <QDate>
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
    int recordIndex(QDate date) const;

    const Catalog& catalog_;
    QDate selected_;
    QLabel* monthLabel_;
    QGridLayout* days_;
    QVBoxLayout* record_;
};
