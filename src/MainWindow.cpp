#include "MainWindow.h"
#include "data/Catalog.h"
#include "widgets/Sidebar.h"
#include "pages/TodayPage.h"
#include "pages/WardrobePage.h"
#include "pages/StudioPage.h"
#include "pages/CalendarPage.h"
#include "pages/StylePage.h"
#include <QHBoxLayout>
#include <QStackedWidget>

#include "pages/InspirationPage.h"

MainWindow::MainWindow(Catalog& catalog, const QString& lookRoot, bool lookTestMode) {
    setWindowTitle("ClosetLab · 个人数字衣橱");
    setMinimumSize(1100,720);
    resize(1440,900);
    auto* body = new QWidget;
    setCentralWidget(body);
    auto* layout = new QHBoxLayout(body);
    layout->setContentsMargins(0,0,0,0);
    layout->setSpacing(0);
    auto* nav = new Sidebar;
    auto* pages = new QStackedWidget;
    layout->addWidget(nav);
    layout->addWidget(pages,1);
    auto* today = new TodayPage(catalog);
    auto* studio = new StudioPage(catalog);
    pages->addWidget(today);
    auto* wardrobe = new WardrobePage(catalog);
    pages->addWidget(wardrobe);
    connect(today, &TodayPage::viewGarmentRequested, this, [pages, wardrobe](const QString& id) {
        pages->setCurrentWidget(wardrobe);
        wardrobe->showGarment(id);
    });
    connect(today, &TodayPage::browseAccessoryGroupRequested, this, [pages, wardrobe](const QString& group) {
        wardrobe->showAccessoryGroup(group);
        pages->setCurrentWidget(wardrobe);
    });
    connect(wardrobe, &WardrobePage::inventoryChanged, today, &TodayPage::refreshInventory);
    connect(wardrobe, &WardrobePage::inventoryChanged, studio, &StudioPage::refreshInventory);
    pages->addWidget(studio);
    auto* calendar = new CalendarPage(catalog);
    pages->addWidget(calendar);
    calendar->bindStudio(studio);
    connect(calendar, &CalendarPage::openStudioRequested, this, [=]{ pages->setCurrentWidget(studio); });
    connect(studio, &StudioPage::openCalendarRequested, this, [=]{ pages->setCurrentWidget(calendar); });
    connect(today, &TodayPage::calendarSaveRequested, calendar, &CalendarPage::saveFromToday);
    auto* style = new StylePage(catalog);
    pages->addWidget(style);
    connect(wardrobe, &WardrobePage::inventoryChanged, style, &StylePage::refreshInventory);
    connect(wardrobe, &WardrobePage::inventoryChanged, calendar, &CalendarPage::refreshCatalog);
    auto* inspiration = new InspirationPage(lookRoot, lookTestMode);
    pages->addWidget(inspiration);
    if (!catalog.outfits.isEmpty()) studio->loadOutfit(catalog.outfits.first().items);
    connect(nav,&Sidebar::navigate,pages,&QStackedWidget::setCurrentIndex);
    const auto navMargins=nav->layout()->contentsMargins();
    auto fitTodayRail=[=](int index){
        if(index==0){
            nav->setStyleSheet("QLabel#brand {font-size:29px;} QLabel#kicker {font-size:12px;}");
            nav->setMinimumWidth(0); nav->setMaximumWidth(QWIDGETSIZE_MAX);
            nav->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
            nav->layout()->setContentsMargins(12,navMargins.top(),12,navMargins.bottom());
            layout->setStretch(0,3); layout->setStretch(1,17);
        } else {
            nav->setStyleSheet({}); nav->setFixedWidth(220); nav->layout()->setContentsMargins(navMargins);
            layout->setStretch(0,0); layout->setStretch(1,1);
        }
    };
    fitTodayRail(pages->currentIndex());
    connect(pages,&QStackedWidget::currentChanged,nav,fitTodayRail);
    connect(pages,&QStackedWidget::currentChanged,nav,&Sidebar::select);
    connect(pages,&QStackedWidget::currentChanged,today,[pages,today]{if (pages->currentWidget()==today) today->refreshInventory();});
    connect(today,&TodayPage::editRequested,this,[studio,pages](const QStringList& ids){
        studio->loadOutfit(ids);
        pages->setCurrentWidget(studio);
    });
}
