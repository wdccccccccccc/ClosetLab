#pragma once
#include <QFrame>
class QButtonGroup;
class Sidebar final : public QFrame {
    Q_OBJECT
public:
    Sidebar();
    void select(int index);
signals:
    void navigate(int index);
private:
    QButtonGroup* buttons_;
};
