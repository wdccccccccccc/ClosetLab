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
    explicit WardrobePage(Catalog& catalog, QWidget* parent = nullptr);
public slots:
    void showGarment(const QString& id);
signals:
    void inventoryChanged();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void refresh();
    void addGarment();
    void populateFilters();
    Catalog& catalog_;
    QComboBox *subcategory_, *season_, *material_, *style_;
    QLineEdit* search_;
    QComboBox* category_;
    QComboBox* brand_;
    QComboBox* color_;
    QLabel* count_;
    QScrollArea* scroll_;
    QGridLayout* grid_;
    int columns_ = 0;
};
