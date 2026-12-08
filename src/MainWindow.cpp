#include "MainWindow.h"
#include "data/Catalog.h"
#include "widgets/Sidebar.h"
#include "pages/TodayPage.h"
#include "pages/WardrobePage.h"
#include "pages/StudioPage.h"
#include "pages/CalendarPage.h"
#include "pages/StylePage.h"
#include <QCloseEvent>
#include <QDateEdit>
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
    auto* studio = studio_ = new StudioPage(catalog);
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
    auto* calendarDate = calendar->findChild<QDateEdit*>("journalMonth");
    connect(calendar, &CalendarPage::openStudioRequested, this, [=]{
        studio->setCalendarDate(calendarDate->date()); pages->setCurrentWidget(studio);
    });
    connect(studio, &StudioPage::prepareCalendarSave, calendarDate, &QDateEdit::setDate);
    connect(studio, &StudioPage::openCalendarRequested, this, [=]{ if (!studio->closingTab()) pages->setCurrentWidget(calendar); });
    connect(today, &TodayPage::calendarSaveRequested, calendar, &CalendarPage::saveFromToday);
    auto* style = new StylePage(catalog);
    pages->addWidget(style);
    auto* works = calendar->workStore();
    today->bindWorks(works);
    style->bindWorks(works);
    studio->bindWorks(works);
    auto refreshWorks = [=] {
        studio->refreshActiveWork(); calendar->refreshWorks();
        style->refreshInventory();
        today->refreshInventory();
    };
    connect(today, &TodayPage::worksChanged, this, [=]{ studio->refreshActiveWork(); calendar->refreshWorks(); style->refreshInventory(); });
    connect(calendar, &CalendarPage::worksChanged, this, refreshWorks);
    connect(style, &StylePage::worksChanged, this, refreshWorks);
    connect(studio, &StudioPage::worksChanged, this, refreshWorks);
    connect(today, &TodayPage::calendarWorkRequested, calendar, &CalendarPage::scheduleWork);
    connect(studio, &StudioPage::openTodayRequested, this, [=]{ pages->setCurrentWidget(today); });
    connect(studio, &StudioPage::openPortfolioRequested, this, [=]{ pages->setCurrentWidget(style); });
    connect(style, &StylePage::editWorkRequested, this, [=](const QString& id) {
        if (const auto* work = works->find(id)) {
            const auto record = *work;
            if (studio->startEdit(record, StudioPage::Source::Portfolio)) pages->setCurrentWidget(studio);
        }
    });
    connect(wardrobe, &WardrobePage::inventoryChanged, style, &StylePage::refreshInventory);
    connect(wardrobe, &WardrobePage::inventoryChanged, calendar, &CalendarPage::refreshCatalog);
    auto* inspiration = new InspirationPage(lookRoot, lookTestMode);
    pages->addWidget(inspiration);
    if (!catalog.outfits.isEmpty()) studio->loadOutfit(catalog.outfits.first().items);
    connect(nav,&Sidebar::navigate,pages,&QStackedWidget::setCurrentIndex);
    connect(pages,&QStackedWidget::currentChanged,nav,&Sidebar::select);
    connect(pages, &QStackedWidget::currentChanged, this, [=] {
        if (pages->currentWidget() == today) today->refreshInventory();
        else if (pages->currentWidget() == style) style->refreshInventory();
        else if (pages->currentWidget() == calendar) calendar->refreshWorks();
        else if (pages->currentWidget() == studio) studio->refreshActiveWork();
    });
    connect(today, &TodayPage::editRequested, this, [=](const QStringList&) {
        const auto work = today->editWork();
        if (studio->startEdit(work, StudioPage::Source::Today)) pages->setCurrentWidget(studio);
    });
}

void MainWindow::closeEvent(QCloseEvent* event) {
    if (!studio_->confirmExit()) { event->ignore(); return; }
    QMainWindow::closeEvent(event);
}
