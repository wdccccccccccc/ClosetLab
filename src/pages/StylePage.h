#pragma once

#include "data/Catalog.h"
#include <QWidget>

class QScrollArea;

class JournalStore;
class StylePage : public QWidget {
    Q_OBJECT
public:
    explicit StylePage(const Catalog& catalog, QWidget* parent = nullptr);
    void refreshInventory();
    void bindWorks(JournalStore* store);
signals:
    void editWorkRequested(QString id);
    void worksChanged();
private:
    JournalStore* works_ = nullptr;
    const Catalog& catalog_;
    QScrollArea* scroll_;
    QString selectedWork_;
};
