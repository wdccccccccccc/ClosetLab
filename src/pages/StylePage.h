#pragma once

#include "data/Catalog.h"
#include <QWidget>

class QScrollArea;

class StylePage : public QWidget {
public:
    explicit StylePage(const Catalog& catalog, QWidget* parent = nullptr);
    void refreshInventory();
private:
    const Catalog& catalog_;
    QScrollArea* scroll_;
};
