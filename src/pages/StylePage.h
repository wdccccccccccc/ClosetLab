#pragma once

#include "data/Catalog.h"
#include <QWidget>

class StylePage : public QWidget {
public:
    explicit StylePage(const Catalog& catalog, QWidget* parent = nullptr);
};
