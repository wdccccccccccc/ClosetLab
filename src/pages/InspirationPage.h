#pragma once

#include "data/LookCatalog.h"
#include <QWidget>

class QComboBox;
class QGridLayout;
class QPushButton;
class QScrollArea;
class QStackedWidget;

class InspirationPage : public QWidget {
    Q_OBJECT
public:
    explicit InspirationPage(const QString& root = QString(), bool testMode = false, QWidget* parent = nullptr);
    const Look* firstReference() const;
    bool openReference(const QString& id);
signals:
    void transferRequested(const LookTransfer& transfer);
protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
private:
    void rebuild();
    void arrange();
    void showDetail(const QString& id);
    void showList();
    void toggleFavorite(const QString& id);
    LookCatalog catalog_;
    QStringList favorites_;
    QStackedWidget* stack_;
    QScrollArea* list_;
    QWidget* detail_ = nullptr;
    QGridLayout* grid_;
    QGridLayout* filters_;
    QComboBox *style_, *season_, *scene_;
    QPushButton *discover_, *saved_, *clear_;
    QList<QWidget*> cards_;
    QWidget* empty_ = nullptr;
    int savedScroll_ = 0;
};
