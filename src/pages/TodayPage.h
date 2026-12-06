#pragma once

#include "data/Catalog.h"
#include <QSet>
#include <QStringList>
#include <QWidget>

class QLabel;
class QPushButton;
class EditorialFlatLay;
class QListWidget;
class QHBoxLayout;

class TodayPage : public QWidget {
    Q_OBJECT
public:
    explicit TodayPage(const Catalog& catalog, QWidget* parent = nullptr);

signals:
    void editRequested(const QStringList& ids);

private:
    void refresh();
    const Catalog& catalog_;
    int current_ = 0;
    QSet<int> favorites_;
    QLabel* name_;
    QLabel* reason_;
    QPushButton* favorite_;
    QPushButton* edit_;
    QLabel* scene_;
    QLabel* tags_;
    QLabel* edition_;
    QPushButton* contents_;
    QListWidget* pieces_;
    EditorialFlatLay* flatLay_;
    QHBoxLayout* alternatives_;
};
