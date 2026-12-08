#include "MainWindow.h"
#include "data/Catalog.h"
#include "pages/InspirationPage.h"
#include <QApplication>
#include <QButtonGroup>
#include <QDialog>
#include <QFile>
#include <QImage>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QSettings>
#include <QTemporaryDir>
#include <cstdio>

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    QTemporaryDir empty;
    if (!empty.isValid() || LookCatalog(empty.path(), true).looks().size() || LookCatalog(empty.path(), false).looks().size()) return 1;
    QSettings::setDefaultFormat(QSettings::IniFormat);
    for (auto scope : {QSettings::UserScope, QSettings::SystemScope})
        QSettings::setPath(QSettings::IniFormat, scope, empty.path());
    app.setStyle("Fusion"); QFile style(":/styles/main.qss");
    if (style.open(QIODevice::ReadOnly)) app.setStyleSheet(QString::fromUtf8(style.readAll()));
    Catalog wardrobe(empty.path()); MainWindow window(wardrobe); window.resize(1440,900); window.show();
    auto* rail = window.findChild<QWidget*>("rail");
    auto* nav = rail ? rail->findChild<QButtonGroup*>() : nullptr;
    if (!nav || !nav->button(5)) return 2;
    nav->button(5)->click(); app.processEvents();
    auto* page = window.findChild<InspirationPage*>();
    if (!page || !page->isVisible() || page->openReference("nonexistent")) return 2;
    const Look* first = page->firstReference();
#ifdef CLOSETLAB_LOCAL_LOOK_ROOT
    LookCatalog local;
    if (!first || local.looks().size() != 25 || page->findChild<QLabel*>("inspirationResearchBadge")) return 3;
    if (argc==2 && !window.grab().save(app.arguments()[1])) return 8;
    for (const auto& look : local.looks()) {
        auto cards = page->findChildren<QPushButton*>("inspirationCard_" + look.id);
        if (cards.size()!=1 || look.review!="local-research" || look.rights.status!="unverified" || QImage(look.image).isNull()) return 4;
        auto* card = cards.first(); auto* area = page->findChild<QScrollArea*>();
        app.sendPostedEvents(nullptr, QEvent::DeferredDelete); app.processEvents();
        area->ensureVisible(card->mapTo(area->widget(), card->rect().center()).x(),
                            card->mapTo(area->widget(), card->rect().center()).y()); app.processEvents();
        if (!card->isVisible() || !area->viewport()->rect().contains(card->mapTo(area->viewport(),card->rect().center())) || !card->findChildren<QLabel*>().isEmpty()) return 9;
        card->click(); app.processEvents();
        auto* title = page->findChild<QLabel*>("inspirationDetailTitle");
        auto* enlarge = page->findChild<QPushButton*>("inspirationEnlarge");
        if (!title || !title->isVisible() || title->text()!=look.title || !enlarge || !enlarge->isEnabled()) return 5;
        for (auto* label : page->findChildren<QLabel*>()) if (label->isVisible() && label->text()=="影像来源与署名") return 10;
        enlarge->click(); app.processEvents();
        auto* large = page->findChild<QPushButton*>("inspirationLargePhoto");
        bool painted = false;
        if (large && large->isVisible()) for (auto* child : large->findChildren<QLabel*>())
            painted |= child->isVisible() && !child->pixmap().isNull();
        if (!painted) return 11;
        page->findChild<QPushButton*>("inspirationCloseImage")->click();
        page->findChild<QPushButton*>("inspirationBack")->click(); app.processEvents();
        std::puts(qPrintable(look.id));
    }
#else
    if (first && first->review == "local-research") return 6;
    if (page->findChild<QLabel*>("inspirationResearchBadge")) return 7;
#endif
    std::puts("look source isolation and navigation: OK");
}
