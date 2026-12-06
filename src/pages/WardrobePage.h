#pragma once

#include "data/Catalog.h"
#include <QWidget>

class QComboBox;
class QLabel;
class QLineEdit;
class QGridLayout;
class QScrollArea;

class WardrobePage : public QWidget {
    Q_OBJECT
public:
    explicit WardrobePage(const Catalog& catalog, QWidget* parent = nullptr);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void refresh();
    const Catalog& catalog_;
    QLineEdit* search_;
    QComboBox* category_;
    QComboBox* brand_;
    QComboBox* color_;
    QLabel* count_;
    QScrollArea* scroll_;
    QGridLayout* grid_;
    int columns_ = 0;
};
