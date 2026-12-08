#pragma once

#include "data/Catalog.h"
#include <QWidget>

class QComboBox;
class QLabel;
class QLineEdit;
class QGridLayout;
class QScrollArea;
class QToolButton;
class QPushButton;

class WardrobePage : public QWidget {
    Q_OBJECT
public:
    explicit WardrobePage(Catalog& catalog, QWidget* parent = nullptr);
public slots:
    void showGarment(const QString& id);
    void showAccessoryGroup(const QString& group);
signals:
    void inventoryChanged();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void refresh();
    void editGarment(QString id = {});
    void manageExamples(Catalog::Examples group, bool hide);
    void populateFilters();
    Catalog& catalog_;
    void resetFilters();
    void firstPage();
    QComboBox *subcategory_, *sort_, *pageSize_;
    QToolButton *season_, *material_, *style_, *warmth_, *source_;
    QPushButton *previous_, *next_, *incomplete_;
    int pageIndex_ = 0;
    QString accessoryGroup_;
    QLineEdit* search_;
    QComboBox* category_;
    QComboBox* brand_;
    QComboBox* color_;
    QLabel* count_;
    QScrollArea* scroll_;
    QGridLayout* grid_;
    int columns_ = 0;
};
