#pragma once
#include <QMainWindow>
class Catalog;
class MainWindow final : public QMainWindow {
public:
    explicit MainWindow(const Catalog& catalog);
};
