#include "MainWindow.h"
#include "data/Catalog.h"
#include "pages/TodayPage.h"
#include "pages/WardrobePage.h"
#include "widgets/Sidebar.h"

#include "pages/StudioPage.h"
#include "pages/CalendarPage.h"
#include "pages/StylePage.h"
#include "widgets/GarmentItem.h"

#include <QComboBox>
#include <QGraphicsView>
#include <QLineEdit>
#include <QListWidget>
#include <QScrollArea>
#include <QSlider>
#include <QAbstractButton>
#include <QApplication>
#include <QBuffer>
#include <QButtonGroup>
#include <QDebug>
#include <QDirIterator>
#include <QFile>
#include <QImageReader>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QMap>
#include <QStackedWidget>
#include <QTest>
#include <QTimer>
#include <QDialog>
#include <QDialogButtonBox>
#include <QMessageBox>
#include <QPushButton>
#include <QPainter>
#include <QSettings>
#include <QTemporaryDir>
#include "widgets/EditorialFlatLay.h"

namespace {
void probeFormats() {
    // Independent 2x2 red Pillow-encoded fixtures; no Qt writer or file extension involved.
    const struct { const char* format; const char* base64; } samples[] = {
        {"png", "iVBORw0KGgoAAAANSUhEUgAAAAIAAAACCAIAAAD91JpzAAAAFklEQVR42mP8z8DAwMDAxMDAwMDAAAANHQEDaB7T3gAAAABJRU5ErkJggg=="},
        {"jpeg", "/9j/4AAQSkZJRgABAQAAAQABAAD/2wBDAAgGBgcGBQgHBwcJCQgKDBQNDAsLDBkSEw8UHRofHh0aHBwgJC4nICIsIxwcKDcpLDAxNDQ0Hyc5PTgyPC4zNDL/2wBDAQkJCQwLDBgNDRgyIRwhMjIyMjIyMjIyMjIyMjIyMjIyMjIyMjIyMjIyMjIyMjIyMjIyMjIyMjIyMjIyMjIyMjL/wAARCAACAAIDASIAAhEBAxEB/8QAFQABAQAAAAAAAAAAAAAAAAAAAAb/xAAUEAEAAAAAAAAAAAAAAAAAAAAA/8QAFQEBAQAAAAAAAAAAAAAAAAAABgf/xAAUEQEAAAAAAAAAAAAAAAAAAAAA/9oADAMBAAIRAxEAPwCLAGVxf//Z"},
        {"webp", "UklGRjwAAABXRUJQVlA4IDAAAADQAQCdASoCAAIAAUAmJaACdLoB+AADsAD+8ut//NgVzXPv9//S4P0uD9Lg/9KQAAA="},
        {"avif", "AAAAIGZ0eXBhdmlmAAAAAGF2aWZtaWYxbWlhZk1BMUIAAADrbWV0YQAAAAAAAAAhaGRscgAAAAAAAAAAcGljdAAAAAAAAAAAAAAAAAAAAAAOcGl0bQAAAAAAAQAAAB5pbG9jAAAAAEQAAAEAAQAAAAEAAAETAAAAKgAAAChpaW5mAAAAAAABAAAAGmluZmUCAAAAAAEAAGF2MDFDb2xvcgAAAABqaXBycAAAAEtpcGNvAAAAFGlzcGUAAAAAAAAAAgAAAAIAAAAQcGl4aQAAAAADCAgIAAAADGF2MUOBAAwAAAAAE2NvbHJuY2x4AAEADQAGgAAAABdpcG1hAAAAAAAAAAEAAQQBAoMEAAAAMm1kYXQSAAoIGAA2iAhoNCAyHBTHh4ZlAgggnlAAAABIWtlc1jIgMQsbXgqRN4A="}
    };
    for (const auto& sample : samples) {
        QBuffer bytes;
        bytes.setData(QByteArray::fromBase64(sample.base64));
        bytes.open(QIODevice::ReadOnly);
        QImageReader reader(&bytes);
        reader.setDecideFormatFromContent(true);
        const auto image = reader.read();
        const bool ok = image.size() == QSize(2, 2) && image.pixelColor(0, 0).red() > 200;
        qInfo().noquote() << "probe" << sample.format << (ok ? "decoded" : "not decoded")
                          << (ok ? QString() : reader.errorString());
    }
}

void scanSources(const QString& dir) {
    QMap<QString, int> totals;
    QDirIterator files(dir, QDir::Files, QDirIterator::Subdirectories);
    while (files.hasNext()) {
        QFile file(files.next());
        if (!file.open(QIODevice::ReadOnly)) { qWarning() << file.fileName() << file.errorString(); continue; }
        QImageReader reader(&file);
        reader.setDecideFormatFromContent(true);
        const auto header = file.peek(32);
        QString format = QString::fromLatin1(reader.format());
        if (format.isEmpty()) format = header.mid(4, 8) == "ftypavif" ? "avif" : "unknown";
        const bool decoded = !reader.read().isNull();
        ++totals[format + (decoded ? "/decoded" : "/failed")];
        if (!decoded || QFileInfo(file).suffix().compare(format, Qt::CaseInsensitive) != 0)
            qInfo().noquote() << "source" << file.fileName() << format << (decoded ? "decoded" : reader.errorString());
    }
    qInfo() << "source format counts:" << totals;
}

bool check(bool ok, const QString& message) {
    if (!ok) qCritical().noquote() << "FAIL:" << message;
    return ok;
}

QAbstractButton* action(QWidget* page, const QString& text) {
    for (auto* button : page->findChildren<QAbstractButton*>())
        if (button->isVisible() && button->isEnabled() && button->text().contains(text)) return button;
    return nullptr;
}

bool navigate(QStackedWidget& pages, QButtonGroup& buttons, QWidget* page) {
    auto* button = page ? buttons.button(pages.indexOf(page)) : nullptr;
    if (!check(button && button->isVisible() && button->isEnabled(), "missing navigation target")) return false;
    QTest::mouseClick(button, Qt::LeftButton);
    return check(QTest::qWaitFor([&] { return pages.currentWidget() == page && button->isChecked()
        && page->isVisible(); }), "sidebar selection does not match page");
}

bool save(MainWindow& window, const QDir& out, const QString& name) {
    QApplication::processEvents();
    if (name=="Wardrobe") {
        auto* page=window.findChild<WardrobePage*>();
        if (!check(page && QTest::qWaitFor([&] {
            for (auto* label : page->findChildren<QLabel*>("catalogImage"))
                if (!label->visibleRegion().isEmpty() && !label->pixmap().isNull() && label->width()>100) return true;
            return false;
        }),"Wardrobe grid did not expose its garment images")) return false;
    }
    const auto path = out.absoluteFilePath(name + ".png");
    if (!check(window.grab().save(path, "PNG"), "cannot save " + path)) return false;
    qInfo().noquote() << "saved" << path;
    return true;
}

QList<QImage> flatLay(QWidget* today) {
    QList<QImage> images;
    if (auto* canvas = today->findChild<EditorialFlatLay*>()) {
        auto* view = canvas->findChild<QGraphicsView*>();
        if (view && view->viewport()->isVisible() && !view->viewport()->visibleRegion().isEmpty())
            images << view->viewport()->grab().toImage();
    } else {
        for (auto* label : today->findChildren<QLabel*>())
            if (label->isVisible() && !label->visibleRegion().isEmpty() && !label->pixmap().isNull())
                images << label->pixmap().toImage();
    }
    return images;
}

bool outfits(MainWindow& window, QWidget* today, const QDir& out) {
    QList<QList<QImage>> seen;
    auto* sheet = today->findChild<EditorialFlatLay*>();
    if (!check(sheet, "missing editorial canvas")) return false;
    auto* pieces = today->findChild<QListWidget*>("todayPieceList");
    auto* next = today->findChild<QAbstractButton*>("todayNextOutfit");
    if (!check(pieces && pieces->count()>0 && next && next->isEnabled(), "opening Today must immediately show a complete catalog outfit without a click")) return false;
    const QStringList defaultIds{"top-450259","pants-457973","shoes-11561810700","pack-481359"};
    QStringList listed;
    for (int i=0;i<pieces->count();++i) listed << pieces->item(i)->data(Qt::UserRole).toString();
    auto* view=sheet->findChild<QGraphicsView*>();
    if (!check(view && view->scene() && listed==defaultIds,"incomplete default Today outfit list")) return false;
    QStringList displayed;
    for (auto* item : view->scene()->items()) if (!item->data(0).toString().isEmpty()) displayed << item->data(0).toString();
    listed.sort(); displayed.sort();
    if (!check(displayed==listed,"incomplete default Today canvas")) return false;
    QSet<QString> modes;
    for (int i = 0; i < 4; ++i) {
        if (i) {
            auto* next = action(today, "换一套");
            if (!check(next, "missing next outfit action")) return false;
            QTest::mouseClick(next, Qt::LeftButton);
        }
        QList<QImage> images;
        if (!check(QTest::qWaitFor([&] { images = flatLay(today); return !images.isEmpty() && !seen.contains(images); }),
                   "outfit action did not produce a distinct flat lay")) return false;
        seen << images;
        modes.insert(sheet->layoutMode());
        if (!save(window, out, QString("Today-outfit-%1").arg(i + 1))) return false;
    }
    return check(modes == QSet<QString>{"center", "diagonal", "layered", "editorial"}, "four distinct real layout modes required: " + QStringList(modes.values()).join(", "));
}

bool filters(QWidget* wardrobe, const Catalog& catalog) {
    auto* search = wardrobe->findChild<QLineEdit*>();
    auto* scroll = wardrobe->findChild<QScrollArea*>();
    const auto& garment = catalog.garments.first();
    auto* category = wardrobe->findChild<QComboBox*>("wardrobeCategory");
    if (!check(search && category && category->count() > 2 && scroll, "missing wardrobe filters or grid")) return false;
    auto matches = [&](int expected) {
        return QTest::qWaitFor([&] {
            int images = 0; bool found = false;
            for (auto* label : scroll->widget()->findChildren<QLabel*>()) {
                if (!label->isVisible()) continue;
                if (!label->pixmap().isNull()) ++images;
                if (label->text() == garment.name) found = true;
            }
            return images == expected && (expected == 0 || found);
        });
    };
    const int group = category->findData(garment.filterCategory());
    if (!check(group > 0, "garment category not offered")) return false;
    category->setCurrentIndex(group);
    search->setText(garment.id + " " + garment.name);
    if (!check(matches(1), "search and category did not isolate intended garment")) return false;
    search->setText(garment.id + " _not_a_garment_");
    if (!check(matches(0), "search ignored its second term")) return false;
    search->setText(garment.id);
    category->setCurrentIndex(group == 1 ? 2 : 1);
    if (!check(matches(0), "category did not exclude search hit")) return false;
    category->setCurrentIndex(0);
    if (!check(matches(1), "clearing category did not restore search hit")) return false;
    search->clear();
    auto* size=wardrobe->findChild<QComboBox*>("wardrobePageSize");
    auto* next=wardrobe->findChild<QPushButton*>("wardrobeNext");
    if (!check(size && next && matches(qMin(int(catalog.garments.size()),size->currentData().toInt())), "clearing filters did not restore first page")) return false;
    QSet<QString> seen;
    do {
        if (!check(QTest::qWaitFor([&]{return !scroll->widget()->findChildren<QFrame*>("card").isEmpty();}),"missing wardrobe page")) return false;
        for (auto* card : scroll->widget()->findChildren<QFrame*>("card")) {
            const auto id=card->property("garmentId").toString();
            auto* image=card->findChild<QLabel*>("catalogImage");
            if (!check(catalog.find(id) && !seen.contains(id) && image && !image->pixmap().isNull(),"invalid wardrobe card: "+id)) return false;
            seen.insert(id);
        }
        if (!next->isEnabled()) break;
        QTest::mouseClick(next,Qt::LeftButton);
    } while (true);
    return check(seen.size()==catalog.garments.size(),"wardrobe pages omit catalog entries");
}

QPoint hitPoint(QGraphicsView* view, QGraphicsItem* target) {
    const QRect r = target ? view->mapFromScene(target->sceneBoundingRect()).boundingRect().intersected(view->viewport()->rect()) : view->viewport()->rect();
    for (int y = r.top()+2; y <= r.bottom(); y += 4)
        for (int x = r.left()+2; x <= r.right(); x += 4)
            if (view->itemAt(x,y) == target) return {x,y};
    return {-1,-1};
}

bool inspectLook(MainWindow& window, TodayPage* today, WardrobePage* wardrobe, QStackedWidget& pages,
                 QButtonGroup& nav, const Catalog& catalog, const QDir& out) {
    auto* view = today->findChild<QGraphicsView*>();
    auto* name = today->findChild<QLabel*>("todayPieceName");
    auto* list = today->findChild<QListWidget*>("todayPieceList");
    auto* candidates = today->findChild<QComboBox*>("todayReplacementCandidates");
    auto* clear = today->findChild<QAbstractButton*>("todayClearSelection");
    auto* swap = today->findChild<QAbstractButton*>("todayReplacePiece");
    auto* open = today->findChild<QAbstractButton*>("todayOpenPiece");
    if (!check(view && view->scene() && name && list && candidates && clear && swap && open, "missing Today controls")) return false;
    QString replaceId;
    QSet<QString> seen, listed;
    for (int i=0; i<list->count(); ++i) listed.insert(list->item(i)->data(Qt::UserRole).toString());
    for (auto* item : view->scene()->items()) {
        const auto id = item->data(0).toString();
        if (id.isEmpty()) continue;
        const auto* g = catalog.find(id);
        const QPoint p = hitPoint(view,item);
        if (!check(g && p.x() >= 0, "no hit region for " + id)) return false;
        QTest::mouseClick(view->viewport(),Qt::LeftButton,{},p);
        if (!check(item->isSelected() && name->isVisible() && name->text()==g->name, "wrong selected panel for " + id)) return false;
        seen.insert(id); if (swap->isEnabled()) replaceId=id;
    }
    if (!check(seen==listed && !replaceId.isEmpty(), "scene IDs differ from outfit list or no replacement")) return false;
    QTest::mouseClick(clear,Qt::LeftButton);
    if (!check(!name->isVisible() && view->scene()->selectedItems().isEmpty(), "panel clear did not clear scene")) return false;
    auto* item = view->scene()->items().first();
    for (auto* it : view->scene()->items()) if (it->data(0).toString()==replaceId) item=it;
    const QPoint p=hitPoint(view,item), blank=hitPoint(view,nullptr);
    if (!check(blank.x()>=0,"no empty flat lay spot")) return false;
    QTest::mouseClick(view->viewport(),Qt::LeftButton,{},p);
    QTest::mouseClick(view->viewport(),Qt::LeftButton,{},blank);
    if (!check(!name->isVisible() && view->scene()->selectedItems().isEmpty(), "blank click did not clear panel")) return false;
    QTest::mouseClick(view->viewport(),Qt::LeftButton,{},p);
    if (!save(window,out,"Today-selected-detail")) return false;
    const auto fresh=candidates->currentData().toString();
    if (!check(catalog.find(fresh) && !listed.contains(fresh) && catalog.find(fresh)->category==catalog.find(replaceId)->category,"invalid replacement candidate")) return false;
    QTest::mouseClick(swap,Qt::LeftButton);
    QSet<QString> after;
    for (auto* it : view->scene()->items()) if (!it->data(0).toString().isEmpty()) after.insert(it->data(0).toString());
    listed.remove(replaceId); listed.insert(fresh);
    if (!check(after==listed && name->text()==catalog.find(fresh)->name, "replacement did not update scene/detail")) return false;
    QTest::mouseClick(open,Qt::LeftButton);
    auto* search=wardrobe->findChild<QLineEdit*>();
    return check(pages.currentWidget()==wardrobe && nav.checkedId()==pages.indexOf(wardrobe) && search && search->text()==fresh,"wardrobe did not locate replaced piece") && navigate(pages,nav,today);
}

bool accessories(MainWindow& window, TodayPage* today, const Catalog& catalog, const QDir& out) {
    auto* name=today->findChild<QLabel*>("todayAccessoryName");
    auto* reason=today->findChild<QLabel*>("todayAccessoryReason");
    auto* info=today->findChild<QLabel*>("todayAccessoryInfo");
    auto* image=today->findChild<QLabel*>("todayAccessoryImage");
    auto* next=today->findChild<QAbstractButton*>("todayNextAccessory");
    auto* fav=today->findChild<QAbstractButton*>("todayFavoriteAccessory");
    auto* details=today->findChild<QAbstractButton*>("todayViewAccessory");
    if (!check(name && reason && info && image && next && fav && details,"missing accessory card controls")) return false;
    QSet<QString> expected, seen;
    for (const auto& g : catalog.garments) if (g.category=="配饰") expected.insert(g.id);
    if (!check(expected.size()>=2 && next->isEnabled(),"not enough real accessory candidates")) return false;
    for (int i=0; i<expected.size(); ++i) {
        const auto id=name->property("garmentId").toString(); const auto* g=catalog.find(id);
        if (!check(expected.contains(id) && !seen.contains(id) && g && name->text()==g->name && !reason->text().isEmpty() && !image->pixmap().isNull(),"invalid or repeated accessory pick: "+id)) return false;
        if (!i) {
            QTest::mouseClick(details,Qt::LeftButton);
            if (!check(info->isVisible() && info->text().contains(g->subcategory),"accessory detail mismatch") || !save(window,out,"Today-accessories")) return false;
            QTest::mouseClick(fav,Qt::LeftButton);
            if (!check(QSettings().value("today/favoriteAccessoryIds").toStringList().contains(id),"favorite ID not persisted")) return false;
        }
        seen.insert(id); QTest::mouseClick(next,Qt::LeftButton);
        if (!check(name->property("garmentId").toString()!=id,"next accessory repeated current item")) return false;
    }
    Catalog small=catalog; small.garments.clear(); small.outfits.clear();
    TodayPage edge(small);
    auto* edgeNext=edge.findChild<QAbstractButton*>("todayNextAccessory"); auto* edgeName=edge.findChild<QLabel*>("todayAccessoryName");
    auto* edgeView=edge.findChild<QAbstractButton*>("todayViewAccessory");
    if (!check(edgeNext && edgeName && edgeView && !edgeNext->isEnabled() && !edgeView->isEnabled() && edgeName->property("garmentId").toString().isEmpty(),"empty recommendation state")) return false;
    const QString personalId = catalog.garments.last().id;
    if (!check(catalog.isPersonal(personalId) && seen.contains(personalId), "added bracelet missing from accessory rotation")) return false;
    small.garments.append(*catalog.find(personalId));
    edge.refreshInventory();
    return check(!edgeNext->isEnabled() && edgeView->isEnabled() && edgeName->property("garmentId").toString()==personalId,"single recommendation state");
}

bool addAccessory(WardrobePage* wardrobe, Catalog& catalog, const QString& root, QString& id) {
    auto* add=action(wardrobe,"添加衣物");
    if (!check(add,"missing add clothing action")) return false;
    QImage fixture(128,128,QImage::Format_ARGB32); fixture.fill(Qt::transparent);
    { QPainter p(&fixture); p.setRenderHint(QPainter::Antialiasing); p.setPen(QPen(QColor("#927338"),10)); p.drawEllipse(QRectF(20,20,88,88)); }
    const QString file=QDir(root).filePath("test-bracelet.png");
    if (!check(fixture.save(file),"cannot prepare test bracelet image")) return false;
    const auto before=catalog.garments.size(); bool entered=false;
    QTimer::singleShot(0,wardrobe,[&] {
        auto* dlg=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if (!check(dlg,"no add dialog")) return;
        auto* category=dlg->findChild<QComboBox*>("garmentCategory"); auto* sub=dlg->findChild<QComboBox*>("garmentSubcategory");
        auto* buttons=dlg->findChild<QDialogButtonBox*>();
        if (!check(category && sub && buttons && buttons->button(QDialogButtonBox::Save),"missing form controls")) {dlg->reject();return;}
        for (const auto& group : QList<QPair<QString,QStringList>>{{"包袋",{"双肩包","单肩包","手提包","斜挎包","托特包"}},{"配饰",{"帽子","围巾","腰带","首饰","眼镜","手套"}}}) {
            category->setCurrentText(group.first);
            QStringList actual; for (int i=0;i<sub->count();++i) actual<<sub->itemText(i);
            actual.sort(); auto expected=group.second; expected.sort();
            if (!check(actual==expected,"unexpected subcategories for "+group.first)) {dlg->reject();return;}
        }
        auto* warmth=dlg->findChild<QComboBox*>("garmentWarmth");
        sub->setCurrentText("手套");
        if (!check(warmth && warmth->isEnabled() && warmth->findText("厚实")>=0,"glove warmth not editable")) {dlg->reject();return;}
        sub->setCurrentText("首饰");
        if (!check(!warmth->isEnabled(),"jewelry unexpectedly accepts warmth")) {dlg->reject();return;}
        for (const auto& field: QList<QPair<QString,QString>>{{"garmentName","验收手镯"},{"garmentColor","金色"},{"garmentMaterial","黄铜"},{"garmentSeason","四季"},{"garmentStyleTags","简约,通勤"},{"garmentImage",file}}) {
            auto* input=dlg->findChild<QLineEdit*>(field.first); if (!check(input,"missing field "+field.first)) {dlg->reject();return;} input->setText(field.second);
        }
        QTest::mouseClick(buttons->button(QDialogButtonBox::Save),Qt::LeftButton);
        entered=dlg->result()==QDialog::Accepted; if (!entered) dlg->reject();
    });
    QTest::mouseClick(add,Qt::LeftButton);
    if (!check(entered && catalog.garments.size()==before+1,"form did not save bracelet")) return false;
    id=catalog.garments.last().id;
    Catalog reopened(root); const auto* g=reopened.find(id);
    return check(g && g->name=="验收手镯" && g->category=="配饰" && g->subcategory=="首饰" && g->material=="黄铜" && g->season=="四季" && g->styleTags==QStringList{"简约","通勤"} && QImage(reopened.imagePath(*g))==fixture,"saved garment ID, image or metadata did not survive reload");
}

bool flatLayScale(const Catalog& catalog, const QString& bracelet, const QDir& out) {
    QString bag, top;
    for (const auto& g : catalog.garments) {
        if (bag.isEmpty() && g.category=="包袋") bag=g.id;
        if (top.isEmpty() && g.category=="上衣") top=g.id;
    }
    EditorialFlatLay sheet(catalog); sheet.resize(570,410); sheet.setOutfit({top,bag,bracelet}); sheet.show();
    QApplication::processEvents(); auto* view=sheet.findChild<QGraphicsView*>();
    if (!check(view && view->scene(),"missing accessory comparison canvas")) return false;
    QMap<QString,int> pixels;
    for (int y=0;y<view->viewport()->height();y+=2) for(int x=0;x<view->viewport()->width();x+=2) {
        if (auto* item=view->itemAt(x,y)) ++pixels[item->data(0).toString()];
    }
    qInfo()<<"flat lay visible area samples bag / jewelry"<<pixels[bag]<<pixels[bracelet];
    return check(pixels[bracelet]>0 && pixels[bracelet]<pixels[bag],"flat lay jewelry must be visible but smaller than bag") && check(sheet.grab().save(out.filePath("FlatLay-accessories.png")),"cannot save accessory comparison");
}

bool accessoryScale(MainWindow& window, StudioPage* studio, const Catalog& catalog, const QString& bracelet, const QDir& out) {
    QString bag;
    for (const auto& g : catalog.garments) if (g.category=="包袋") { bag=g.id; break; }
    auto* list=studio->findChild<QListWidget*>("studioLibrary");
    auto* add=action(studio,"添加到画布"); auto* view=studio->findChild<QGraphicsView*>();
    if (!check(list && add && view && view->scene() && !bag.isEmpty(),"missing Studio library or bag")) return false;
    bool confirmed=false;
    QTimer::singleShot(0,studio,[&] {
        auto* prompt=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        if (prompt && prompt->windowTitle()=="替换画布") { confirmed=true; prompt->button(QMessageBox::Yes)->click(); }
        else if (prompt) prompt->reject();
    });
    studio->loadOutfit({});
    if (!check(confirmed && view->scene()->items().isEmpty(),"discard confirmation did not clear the modified Studio canvas")) return false;
    QList<qreal> areas;
    for (const auto& id : {bag,bracelet}) {
        int row=-1; for(int i=0;i<list->count();++i) if(list->item(i)->data(Qt::UserRole).toString()==id) row=i;
        if (!check(row>=0,"Studio did not refresh library with "+id)) return false;
        list->setCurrentRow(row); QTest::mouseClick(add,Qt::LeftButton);
        const auto selected=view->scene()->selectedItems();
        auto* item=selected.size()==1 ? qgraphicsitem_cast<GarmentItem*>(selected.first()) : nullptr;
        if (!check(item && item->garmentId()==id,"Studio failed to add intended size probe")) return false;
        auto img=item->pixmap().toImage().convertToFormat(QImage::Format_ARGB32);
        qreal opaque=0; for(int y=0;y<img.height();++y) {const auto* p=reinterpret_cast<const QRgb*>(img.constScanLine(y));for(int x=0;x<img.width();++x) opaque+=qAlpha(p[x])/255.;}
        const auto t=item->sceneTransform(); areas<<opaque*qAbs(t.determinant())/qPow(item->pixmap().devicePixelRatio(),2);
    }
    qInfo()<<"Studio visible areas bag / jewelry"<<areas;
    return check(areas.last()>0 && areas.last()<areas.first(),"jewelry must occupy less visible area than bag") && save(window,out,"Studio-accessories");
}

bool calendarActions(CalendarPage* page, const Catalog& catalog) {
    auto day = [&](const QDate& date) -> QAbstractButton* {
        QApplication::processEvents(); // Date changes rebuild the grid; wait for the new widgets to be shown.
        for (auto* b : page->findChildren<QAbstractButton*>()) if (b->isVisible() && b->accessibleName()==date.toString(Qt::ISODate)) return b;
        return nullptr;
    };
    const QDate now=QDate::currentDate(), date=now.addMonths(1);
    auto* next=action(page,"下月"); if (!check(next,"missing calendar next month")) return false;
    QTest::mouseClick(next,Qt::LeftButton);
    auto* selected=day(date); if (!check(selected && selected->objectName()=="primary","calendar month did not advance")) return false;
    QComboBox* choice=nullptr; for (auto* c:page->findChildren<QComboBox*>()) if (c->isVisible()) choice=c;
    auto* plan=action(page,"安排到这天");
    if (!check(choice && plan && choice->count()==catalog.outfits.size(),"calendar plan choices missing")) return false;
    choice->setCurrentIndex(choice->count()-1); const auto name=choice->currentText(); QTest::mouseClick(plan,Qt::LeftButton);
    selected=day(date); auto* remove=action(page,"移除计划");
    if (!check(remove && selected && selected->toolTip()==name && !selected->icon().isNull(),"planned outfit missing from calendar day")) return false;
    QTest::mouseClick(remove,Qt::LeftButton);
    auto* back=action(page,"今天"); if (!check(back && !action(page,"移除计划"),"calendar plan was not removed")) return false;
    QTest::mouseClick(back,Qt::LeftButton);
    return check(day(now) && day(now)->objectName()=="primary","calendar did not return to today");
}

bool studioActions(QWidget* studio, const Catalog& catalog) {
    auto* view = studio->findChild<QGraphicsView*>();
    auto* list = studio->findChild<QListWidget*>("studioLibrary");
    auto* add = action(studio, "添加到画布");
    if (!check(view && view->scene() && list && list->count() && add, "missing studio controls")) return false;
    auto* scene = view->scene();
    QSet<QString> libraryIds;
    for (int i=0;i<list->count();++i) {
        auto* entry=list->item(i); const auto id=entry->data(Qt::UserRole).toString();
        if (!check(catalog.find(id) && !libraryIds.contains(id) && !entry->icon().isNull(),"invalid Studio library entry: "+id)) return false;
        libraryIds.insert(id); list->setCurrentRow(i); QTest::mouseClick(add,Qt::LeftButton);
        const auto selected=scene->selectedItems();
        auto* garment=selected.size()==1 ? qgraphicsitem_cast<GarmentItem*>(selected.first()) : nullptr;
        auto* remove=action(studio,"删除");
        if (!check(garment && garment->garmentId()==id && !garment->pixmap().isNull() && remove,"cannot place Studio garment: "+id)) return false;
        QTest::mouseClick(remove,Qt::LeftButton);
    }
    if (!check(libraryIds.size()==catalog.garments.size(),"Studio library omits catalog entries")) return false;
    auto* row = list->item(0);
    list->scrollToItem(row);
    QTest::mouseClick(list->viewport(), Qt::LeftButton, {}, list->visualItemRect(row).center());
    const auto before = scene->items();
    QTest::mouseClick(add, Qt::LeftButton);
    const auto selected = scene->selectedItems();
    if (!check(scene->items().size() == before.size() + 1 && selected.size() == 1 && !before.contains(selected.first()),
               "add did not select a new scene item")) return false;
    auto* item = qgraphicsitem_cast<GarmentItem*>(selected.first());
    if (!check(item && item->garmentId() == row->data(Qt::UserRole).toString(), "wrong library item added")) return false;
    auto* viewport = view->viewport();
    QPoint empty;
    for (int y = 5; y < viewport->height() && empty.isNull(); y += 12)
        for (int x = 5; x < viewport->width(); x += 12)
            if (!view->itemAt(x,y)) { empty = QPoint(x,y); break; }
    if (!check(!empty.isNull(), "no empty canvas position")) return false;
    QTest::mouseClick(viewport, Qt::LeftButton, {}, empty);
    if (!check(scene->selectedItems().isEmpty(), "blank canvas click did not clear selection")) return false;
    const QPoint start = hitPoint(view,item);
    if (!check(start.x()>=0,"selected Studio garment has no clickable silhouette")) return false;
    QTest::mouseClick(viewport, Qt::LeftButton, {}, start);
    if (!check(item->isSelected(), "canvas click did not reselect added item")) return false;
    const QPoint end = start + QPoint(44, 32);
    const auto expected = item->pos() + view->mapToScene(end) - view->mapToScene(start);
    QTest::mousePress(viewport, Qt::LeftButton, {}, start);
    QTest::mouseMove(viewport, (start + end) / 2);
    QTest::mouseMove(viewport, end);
    QTest::mouseRelease(viewport, Qt::LeftButton, {}, end);
    if (!check(QLineF(item->pos(), expected).length() < 3, "mouse drag did not translate the scene item")) return false;
    bool scaled = false, rotated = false;
    for (auto* slider : studio->findChildren<QSlider*>()) {
        if (!slider->isEnabled()) continue;
        const auto old = slider->value();
        QTest::keyClick(slider, Qt::Key_Right);
        if (slider->value() == old) continue;
        if (slider->minimum() < 0) rotated = qFuzzyCompare(item->rotation(), qreal(slider->value()));
        else scaled = qFuzzyCompare(item->scale(), slider->value() / 100.0);
    }
    return check(scaled && rotated, "inspector edits did not change selected item scale and rotation");
}
}

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    app.setApplicationName("ClosetLab");
    const auto args = app.arguments();
    if (args.size() < 2 || args.size() > 3) {
        qCritical() << "usage: asset_acceptance <screenshot-directory>|--probe-only [source-directory]"; return 2;
    }
    qInfo() << "Qt" << qVersion();
    probeFormats();
    if (args.size() == 3) {
        if (!QDir(args.at(2)).exists()) { qCritical() << "missing source directory" << args.at(2); return 2; }
        scanSources(args.at(2));
    }
    if (args.at(1) == "--probe-only") return 0;
    QDir out(args.at(1));
    if (!out.mkpath(".")) { qCritical() << "cannot create" << out.absolutePath(); return 2; }
    QTemporaryDir isolated;
    if (!check(isolated.isValid(), "cannot isolate acceptance data")) return 1;
    qputenv("CLOSETLAB_DATA_DIR", isolated.path().toUtf8());
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, isolated.path());
    QSettings::setPath(QSettings::IniFormat, QSettings::SystemScope, isolated.path());
    app.setOrganizationName("ClosetLab");
    if (!check(QSettings().format()==QSettings::IniFormat && QDir::fromNativeSeparators(QSettings().fileName()).startsWith(isolated.path()+"/"), "refusing to write favorites outside isolated directory")) return 1;
    app.setStyle("Fusion");
    QFile qss(":/styles/main.qss");
    if (!qss.open(QIODevice::ReadOnly)) { qCritical() << qss.errorString(); return 1; }
    app.setStyleSheet(QString::fromUtf8(qss.readAll()));
    Catalog catalog(isolated.path());
    if (catalog.garments.isEmpty()) { qCritical() << "empty runtime catalog"; return 1; }
    const QDir root(app.applicationDirPath() + "/resources/catalog");
    // Original v2 decisions remain mandatory; new entries may display their original photo.
    QSet<QString> legacyIds{
        "cap-478306","pack-481359","bag-479281","bag-481610","skirt-453595","pants-456106","pants-436604","pants-457973",
        "pants-476209","pants-482280","shorts-483914","jacket-419505","jacket-469896","jacket-469292","jacket-488726","jacket-489026",
        "shoes-11561810700","shoes-11629710800","shoes-12249921025","shoes-13556810850","top-450510","top-444998","top-470191",
        "top-471668","top-450259","top-465185","top-482766","top-483461","top-469395","top-469052","uniqlo-472902-69","uniqlo-487393-56",
        "E3366WOMCY_D03S","N2241WOMCY_D001","B6068115","B6048617","B4241900","J13712","uniqlo-488204-69","uniqlo-461505-63",
        "FS262RS11F001-665","KA9272","FS262SK11F001-100","JN0759","HT7184","FM1331","N4802700","JRDV95006_0000","JRDV95018_0000","JRDV94018_0000"};
    int accepted = 0, newItems = 0;
    bool valid = true;
    for (const auto& g : catalog.garments) {
        QImageReader reader(root.filePath(g.image));
        if (!QDir::cleanPath(g.image).startsWith("images/") || reader.read().isNull()) {
            qCritical() << "invalid catalog image" << g.id << g.image << reader.errorString(); valid = false;
        }
        const QDir derivatives(root.filePath("images/products/cutouts/v2"));
        QFile manifest(derivatives.filePath(g.id+".json"));
        if (!legacyIds.remove(g.id)) {
            ++newItems;
            if (!manifest.exists()) {
                QImageReader source(root.filePath(g.image));
                source.setScaledSize(source.size().scaled(QSize(112,112),Qt::KeepAspectRatio));
                const auto expected=QPixmap::fromImage(source.read()).toImage();
                const auto shown=catalog.pixmap(g,{128,128}).toImage();
                if (!check(!expected.isNull() && shown.size()==expected.size()+QSize(16,16) &&
                    shown.copy(8,8,expected.width(),expected.height()).convertToFormat(QImage::Format_ARGB32_Premultiplied)==expected.convertToFormat(QImage::Format_ARGB32_Premultiplied),"new catalog photo not rendered: "+g.id)) return 1;
                continue;
            }
        }
        if (!check(manifest.open(QIODevice::ReadOnly),"missing v2 decision for "+g.id)) return 1;
        const auto entry=QJsonDocument::fromJson(manifest.readAll()).object();
        if (entry["status"]!="accepted") continue;
        ++accepted;
        QImageReader cut(derivatives.filePath(g.id+"-"+entry["displaySha256"].toString()+".png"));
        cut.setScaledSize(cut.size().scaled(QSize(112,112),Qt::KeepAspectRatio));
        const auto decoded=cut.read();
        if (!check(!decoded.isNull() && decoded.hasAlphaChannel(),"invalid accepted cutout: "+g.id)) return 1;
        const auto expected=QPixmap::fromImage(decoded).toImage();
        const auto shown=catalog.pixmap(g,{128,128}).toImage();
        if (!check(shown.size()==expected.size()+QSize(16,16),"wrong cutout dimensions: "+g.id)) return 1;
        const auto inner=shown.copy(8,8,expected.width(),expected.height()).convertToFormat(QImage::Format_ARGB32_Premultiplied);
        const auto reference=expected.convertToFormat(QImage::Format_ARGB32_Premultiplied);
        for (int y=0;y<inner.height();++y) if (!check(!memcmp(inner.constScanLine(y),reference.constScanLine(y),inner.width()*4),"display pixels differ from accepted cutout: "+g.id)) return 1;
    }
    if (!valid || !check(legacyIds.isEmpty(),"missing original catalog IDs: "+QStringList(legacyIds.values()).join(", ")) ||
        !check(newItems>0,"expanded catalog is missing") || !check(accepted>0,"no accepted v2 images exercised")) return 1;
    qInfo() << "verified v2 display pixels for" << accepted << "garments";
    qInfo() << "decoded all" << catalog.garments.size() << "catalog images";
    MainWindow window(catalog);
    window.show();
    QTimer::singleShot(0, &window, [&] {
        auto* pages = window.findChild<QStackedWidget*>();
        auto* sidebar = window.findChild<Sidebar*>();
        auto* buttons = sidebar ? sidebar->findChild<QButtonGroup*>() : nullptr;
        auto* today = window.findChild<TodayPage*>();
        auto* wardrobe = window.findChild<WardrobePage*>();
        if (!pages || !today || !buttons || pages->currentWidget() != today || !QTest::qWaitForWindowExposed(&window)) {
            qCritical() << "main window did not expose the initial Today page"; app.exit(1); return;
        }
        StudioPage* studio = nullptr;
        CalendarPage* calendar = nullptr;
        StylePage* style = nullptr;
        for (int i = 0; i < pages->count(); ++i) {
            auto* page = pages->widget(i);
            if (auto* p = dynamic_cast<StudioPage*>(page)) studio = p;
            if (auto* p = dynamic_cast<CalendarPage*>(page)) calendar = p;
            if (auto* p = dynamic_cast<StylePage*>(page)) style = p;
        }
        const QList<QPair<QString,QWidget*>> targets = {{"Wardrobe", wardrobe}, {"Studio", studio},
            {"Calendar", calendar}, {"Style", style}, {"Today", today}};
        bool ok = true;
        for (const auto size : {QSize(1100,720), QSize(1440,900)}) {
            window.resize(size);
            QDir sized(out.filePath(QString("%1x%2").arg(size.width()).arg(size.height())));
            ok = check(sized.mkpath(".") && QTest::qWaitFor([&] { return window.size() == size; }), "requested window size unavailable");
            for (const auto& target : targets) {
                if (!ok) break;
                ok = navigate(*pages, *buttons, target.second) && save(window, sized, target.first);
            }
            if (!ok) break;
        }
        QString bracelet;
        if (ok) ok = outfits(window, today, out) && inspectLook(window,today,wardrobe,*pages,*buttons,catalog,out)
            && navigate(*pages, *buttons, wardrobe) && filters(wardrobe, catalog)
            && addAccessory(wardrobe,catalog,isolated.path(),bracelet)
            && navigate(*pages,*buttons,today) && accessories(window,today,catalog,out)
            && navigate(*pages, *buttons, studio) && studioActions(studio,catalog)
            && accessoryScale(window,studio,catalog,bracelet,out) && flatLayScale(catalog,bracelet,out)
            && navigate(*pages,*buttons,calendar) && calendarActions(calendar,catalog);
        if (ok) qInfo() << "PASS: navigation, outfits, combined search/category, canvas add/select/drag/transform";
        app.exit(ok ? 0 : 1);
    });
    return app.exec();
}
