#pragma once
#include <QMainWindow>
class Catalog;
class MainWindow final : public QMainWindow {
public:
    explicit MainWindow(Catalog& catalog);
};
