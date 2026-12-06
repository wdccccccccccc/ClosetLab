#include "Sidebar.h"
#include <QButtonGroup>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

Sidebar::Sidebar() : buttons_(new QButtonGroup(this)) {
    setObjectName("rail");
    setFixedWidth(220);
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(20,36,20,24);
    layout->setSpacing(8);
    auto* brand = new QLabel("ClosetLab");
    brand->setObjectName("brand");
    layout->addWidget(brand);
    auto* strap = new QLabel("PERSONAL WARDROBE");
    strap->setObjectName("kicker");
    layout->addWidget(strap);
    layout->addSpacing(42);
    const QStringList labels = {"TODAY\n今日穿搭", "WARDROBE\n我的衣橱", "STUDIO\n搭配创作", "CALENDAR\n穿搭日历", "MY STYLE\n个人风格", "INSPIRATION\n穿搭灵感"};
    for (int i=0; i<labels.size(); ++i) {
        auto* button = new QPushButton(labels[i]);
        button->setCheckable(true);
        buttons_->addButton(button,i);
        layout->addWidget(button);
    }
    select(0);
    connect(buttons_,&QButtonGroup::idClicked,this,&Sidebar::navigate);
    layout->addStretch();
    auto* imprint = new QLabel("衣橱手记   /   VOL. 01");
    imprint->setObjectName("muted");
    layout->addWidget(imprint);
}
void Sidebar::select(int index) {
    if (auto* button = buttons_->button(index)) button->setChecked(true);
}
