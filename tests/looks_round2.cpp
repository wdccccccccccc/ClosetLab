#include "pages/InspirationPage.h"
#include <QApplication>
#include <QImage>
#include <QLabel>
#include <QTemporaryDir>
#include <cstdio>

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    InspirationPage page;
    const Look* first = page.firstReference();
    QTemporaryDir empty;
    if (!empty.isValid() || LookCatalog(empty.path(), true).looks().size() || LookCatalog(empty.path(), false).looks().size()) return 1;
    if (page.openReference("nonexistent")) return 2;
#ifdef CLOSETLAB_LOCAL_LOOK_ROOT
    LookCatalog local;
    if (!first || local.looks().size() != 4) return 3;
    for (const auto& look : local.looks()) {
        if (look.review != "local-research" || look.rights.status != "unverified" || QImage(look.image).isNull() || look.items.isEmpty() || !page.openReference(look.id)) return 4;
        auto* title = page.findChild<QLabel*>("inspirationDetailTitle");
        if (!title || title->text() != look.title || !page.findChild<QLabel*>("inspirationResearchBadge")) return 5;
    }
#else
    if (first && first->review == "local-research") return 6;
    if (page.findChild<QLabel*>("inspirationResearchBadge")) return 7;
#endif
    std::puts("look source isolation and navigation: OK");
}
