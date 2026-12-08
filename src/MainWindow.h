#pragma once
#include <QMainWindow>
class Catalog;
class StudioPage;
class QCloseEvent;
class MainWindow final : public QMainWindow {
public:
    explicit MainWindow(Catalog& catalog, const QString& lookRoot = {}, bool lookTestMode = false);
protected:
    void closeEvent(QCloseEvent* event) override;
private:
    StudioPage* studio_;
};
