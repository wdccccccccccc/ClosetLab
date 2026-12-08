#include "MainWindow.h"
#include "pages/TodayPage.h"
#include "pages/CalendarPage.h"
#include "pages/StudioPage.h"
#include "widgets/GarmentItem.h"
#include <QPainter>
#include <QImageReader>
#include <QDateEdit>
#include <QFormLayout>
#include <QDialogButtonBox>
#include <QMessageBox>
#include <QSlider>
#include <QTabBar>
#include <QCheckBox>
#include <QLineEdit>
#include <QTimer>
#include "widgets/EditorialFlatLay.h"
#include <QtTest>
#include <QComboBox>
#include <QButtonGroup>
#include <QStackedWidget>
#include <QDir>
#include <QFileInfo>
#include <QGraphicsItem>
#include <QGraphicsView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QSaveFile>
#include <QScrollArea>
#include <QScrollBar>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>

namespace {
QString core(const Catalog& c,const QStringList& ids) {
    QStringList key;
    for(const auto& id:ids) if(const auto* g=c.find(id)) {
        if(QStringList{"上衣","下装","连衣裙"}.contains(g->category)) key<<id;
    }
    key.sort(); return key.join('|');
}
QJsonObject record(const Catalog& c,const Outfit& o) {
    QJsonArray attributes;
    for(const auto& id:o.items) if(const auto* g=c.find(id)) attributes.append(QJsonObject{{"id",id},{"name",g->name},{"category",g->category},{"personal",c.isPersonal(id)},{"season",g->season},{"warmth",g->warmth},{"material",g->material},{"color",g->color},{"tags",QJsonArray::fromStringList(g->styleTags)}});
    return {{"name",o.name},{"reason",o.reason},{"ids",QJsonArray::fromStringList(o.items)},{"core",core(c,o.items)},{"attributes",attributes}};
}
QStringList listed(QListWidget* list) {
    QStringList ids; for(int i=0;i<list->count();++i) ids<<list->item(i)->data(Qt::UserRole).toString(); return ids;
}
QString add(Catalog& c,QString name,QString category,QString season,QString warmth,QString material,QStringList tags={},QString subcategory={}) {
    Garment g; g.subcategory=subcategory; g.name=name;g.category=category;g.season=season;g.warmth=warmth;g.material=material;g.styleTags=tags;g.color="蓝";
    QString id; if(!c.addGarment(g,{},&id)) return {}; return id;
}
}

class TodayDynamic : public QObject {
    Q_OBJECT
    QTemporaryDir temp;
    QDir output;
    bool reportReady=false;
    QJsonObject evidence;
    QList<Outfit> snapshot(QString key,const Catalog& c,const Weather& w={},QString scene="日常",QString style={}) {
        auto result=todayOutfits(c,w,scene,style); QJsonArray rows;
        for(const auto& o:result) rows.append(record(c,o));
        evidence.insert(key,QJsonObject{{"visibleCount",int(c.garments.size())},{"weather",w.description()},{"scene",scene},{"style",style},{"outfits",rows}}); return result;
    }
private slots:
    void initTestCase() {
        QVERIFY(temp.isValid()); const QString path=qEnvironmentVariable("CLOSETLAB_TODAY_REPORT"); QVERIFY2(!path.isEmpty(),"Set CLOSETLAB_TODAY_REPORT to an empty output directory");
        output=QDir(path); QVERIFY(output.mkpath(".")); QVERIFY2(output.entryList(QDir::Files|QDir::Dirs|QDir::NoDotAndDotDot).isEmpty(),"Refusing to mix old evidence with this run");
        reportReady=true; qputenv("CLOSETLAB_DATA_DIR",temp.path().toUtf8()); QSettings::setPath(QSettings::IniFormat,QSettings::SystemScope,temp.path()); QStandardPaths::setTestModeEnabled(true); qApp->setApplicationName(QFileInfo(temp.path()).fileName());
        QSettings::setDefaultFormat(QSettings::IniFormat); QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,temp.path());
        qApp->setStyle("Fusion"); QFile css(":/styles/main.qss"); QVERIFY(css.open(QIODevice::ReadOnly)); qApp->setStyleSheet(QString::fromUtf8(css.readAll()));
    }
    void sidebarAcrossPages() {
        Catalog c(temp.filePath("sidebar")); MainWindow window(c,temp.filePath("looks"),true);
        window.resize(1100,720); window.show();
        auto* rail=window.findChild<QWidget*>("rail"); QVERIFY(rail);
        auto* group=rail->findChild<QButtonGroup*>(); auto* pages=window.findChild<QStackedWidget*>(); QVERIFY(group && pages);
        for(int i : {0,1,2,3,4,5,0}) {
            auto* button=group->button(i); QVERIFY(button && button->isVisible());
            QTest::mouseClick(button,Qt::LeftButton); QTRY_COMPARE(pages->currentIndex(),i);
            QCOMPARE(group->checkedId(),i); QCOMPARE(rail->width(),220);
            QCOMPARE(window.childAt(button->mapTo(&window,button->rect().center())),button);
        }
    }
    void studioArchiveEntries() {
        QTemporaryDir root; QVERIFY(root.isValid()); const auto prev=qgetenv("CLOSETLAB_DATA_DIR"); qputenv("CLOSETLAB_DATA_DIR",root.path().toUtf8()); auto reset=qScopeGuard([&]{qputenv("CLOSETLAB_DATA_DIR",prev);});
        Catalog c(root.path()); MainWindow w(c,temp.filePath("looks"),true); w.show(); QApplication::processEvents(); auto* nav=w.findChild<QWidget*>("rail")->findChild<QButtonGroup*>(); auto* studio=w.findChild<StudioPage*>(); auto* cal=w.findChild<CalendarPage*>(); auto* pages=w.findChild<QStackedWidget*>(); QVERIFY(nav && studio && cal && pages);
        QTest::mouseClick(nav->button(2),Qt::LeftButton); QCOMPARE(pages->currentIndex(),2); const auto layers=studio->composition(); QVERIFY(!layers.isEmpty());
        for(const QString& name:{QString("保存到风格手记"),QString("保存到日历")}) {
            QPushButton* button=nullptr; for(auto* b:studio->findChildren<QPushButton*>()) if(b->isVisible() && b->text()==name) button=b; QVERIFY(button);
            QTimer::singleShot(0,&w,[]{auto* d=QApplication::activeModalWidget(); if(!d) qFatal("Missing studio save dialog"); auto* box=d->findChild<QDialogButtonBox*>(); if(!box) qFatal("Missing save controls"); QTest::mouseClick(box->button(QDialogButtonBox::Save),Qt::LeftButton);}); QTest::mouseClick(button,Qt::LeftButton);
            JournalStore readback(root.path()); QCOMPARE(readback.records().size(),1); const auto& work=readback.records().first(); QVERIFY(work.portfolio && work.layers==layers && work.todayDates.isEmpty()); QCOMPARE(work.id,studio->editingId()); QCOMPARE(work.calendarDates.contains(QDate::currentDate()),name=="保存到日历");
        }
        QCOMPARE(pages->currentIndex(),3);
    }
    void mainWindowWorkLifecycle() {
        const auto root=temp.filePath("work-lifecycle"); QVERIFY(QDir().mkpath(root));
        const auto previous=qgetenv("CLOSETLAB_DATA_DIR"); qputenv("CLOSETLAB_DATA_DIR",root.toUtf8());
        auto reset=qScopeGuard([&]{qputenv("CLOSETLAB_DATA_DIR",previous);});
        Catalog c(root); QString id; QList<JournalLayer> saved; const auto day=QDate::currentDate();
        auto press=[](QWidget* w,const QString& name){
            for(auto* b:w->findChildren<QPushButton*>()) if(b->isVisible() && b->isEnabled() && (b->text()==name || b->objectName()==name)){QTest::mouseClick(b,Qt::LeftButton); return true;}
            return false;
        };
        QObject callbackOwner;
        auto modal=[&](auto fn){QTimer::singleShot(0,&callbackOwner,[fn]{auto* w=QApplication::activeModalWidget(); if(!w) qFatal("Expected active modal dialog"); auto close=qScopeGuard([&]{if(w->isVisible()) w->close();}); fn(w);});};
        auto submit=[](QWidget* d){auto* box=d->findChild<QDialogButtonBox*>(); QVERIFY(box); auto* b=box->button(QDialogButtonBox::Save); QVERIFY(b && b->isEnabled()); QTest::mouseClick(b,Qt::LeftButton);};
        {
            MainWindow w(c,temp.filePath("looks"),true); w.show(); QApplication::processEvents();
            auto* pages=w.findChild<QStackedWidget*>(); auto* today=w.findChild<TodayPage*>(); auto* studio=w.findChild<StudioPage*>(); auto* cal=w.findChild<CalendarPage*>(); auto* nav=w.findChild<QWidget*>("rail")->findChild<QButtonGroup*>(); QVERIFY(pages && today && studio && cal && nav);
            const auto initial=today->editWork().layers; QVERIFY(press(today,"todayNextOutfit")); QVERIFY(today->editWork().layers!=initial);
            const auto exported=today->editWork().layers; QVERIFY(press(today,"todayEditOutfit")); QCOMPARE(pages->currentIndex(),2); QVERIFY(studio->composition()==exported);
            QVERIFY(press(studio,"添加到画布")); auto sliders=studio->findChildren<QSlider*>(); QCOMPARE(sliders.size(),2); sliders[0]->setValue(127); sliders[1]->setValue(31); saved=studio->composition(); QVERIFY(saved!=exported);
            modal([](QWidget* d){auto* box=qobject_cast<QMessageBox*>(d); QVERIFY(box && box->button(QMessageBox::No)); box->button(QMessageBox::No)->click();});
            QVERIFY(press(studio,"取消 / 返回今日")); QCOMPARE(pages->currentIndex(),2); QVERIFY(studio->composition()==saved && !cal->workStore()->todayWork(day));
            modal([&](QWidget* d){QCOMPARE(d->windowTitle(),QString("保存搭配作品")); auto* form=qobject_cast<QFormLayout*>(d->layout()); QVERIFY(form); auto* title=qobject_cast<QLineEdit*>(form->itemAt(0,QFormLayout::FieldRole)->widget()); QVERIFY(title); title->setText("集成作品"); for(auto* check:d->findChildren<QCheckBox*>()) check->setChecked(true); submit(d);});
            QVERIFY(press(studio,"保存今日搭配")); QCOMPARE(pages->currentIndex(),0); auto linked=today->editWork(); id=linked.id; QVERIFY(!id.isEmpty() && linked.layers==saved && linked.portfolio && linked.calendarDates.contains(day));
            QVERIFY(w.grab().save(output.filePath("work-today.png")));
            modal([&](QWidget* d){QCOMPARE(d->windowTitle(),QString("添加日历日期")); d->findChild<QDateEdit*>()->setDate(day.addDays(1)); submit(d);}); QVERIFY(press(today,"todayCalendar"));
            auto* tabs=studio->findChild<QTabBar*>("studioTabs"); QVERIFY(tabs); const int openCount=tabs->count();
            auto detail=[&](QString filename){modal([&,filename](QWidget* d){QCOMPARE(d->windowTitle(),QString("作品详情 · 集成作品")); bool large=false; QStringList fields; for(auto* l:d->findChildren<QLabel*>()){ large|=l->isVisible() && l->pixmap().size()==QSize(480,600); fields<<l->text(); } QVERIFY(large); for(const auto* label:{"搭配单品","风格标签","收录与关联","集成作品"}) QVERIFY(fields.contains(QString::fromUtf8(label))); QVERIFY(fields.join('\n').contains(day.addDays(1).toString(Qt::ISODate))); QVERIFY(d->width()<w.width() && d->height()<w.height()); QVERIFY(d->grab().save(output.filePath(filename))); QVERIFY(press(d,"工作室编辑"));});};
            w.resize(1100,720); QTest::mouseClick(nav->button(4),Qt::LeftButton); QCOMPARE(pages->currentIndex(),4); QApplication::processEvents(); QCOMPARE(linked.title,QString("集成作品")); detail("work-portfolio-detail.png"); QVERIFY(press(pages->currentWidget(),"集成作品")); QCOMPARE(pages->currentIndex(),2); QCOMPARE(studio->editingId(),id); QVERIFY(studio->composition()==saved);
            modal([&](QWidget* d){submit(d);}); QVERIFY(press(studio,"保存到风格手记")); QCOMPARE(pages->currentIndex(),4);
            QCOMPARE(tabs->count(),openCount); w.resize(1440,900); QTest::mouseClick(nav->button(3),Qt::LeftButton); QCOMPARE(pages->currentIndex(),3); QApplication::processEvents(); detail("work-calendar-detail.png"); QVERIFY(press(cal,"作品详情")); QCOMPARE(pages->currentIndex(),2); QCOMPARE(studio->editingId(),id); QVERIFY(studio->composition()==saved);
            modal([&](QWidget* d){submit(d);}); QVERIFY(press(studio,"保存到日历")); QCOMPARE(pages->currentIndex(),3); QCOMPARE(cal->workStore()->records().size(),1); QCOMPARE(tabs->count(),openCount);
        }
        Catalog reopened(root); MainWindow w(reopened,temp.filePath("looks"),true); w.show(); QApplication::processEvents(); auto* today=w.findChild<TodayPage*>(); QVERIFY(today); QCOMPARE(today->editWork().id,id); auto* weather=today->findChild<WeatherService*>(); QVERIFY(weather && weather->manual(3,true)); QVERIFY(today->editWork().id==id && today->editWork().layers==saved); QSignalSpy changes(today,&TodayPage::worksChanged); QVERIFY(press(today,"todayRestoreAutomatic")); QCOMPARE(changes.count(),1); QVERIFY(today->editWork().id.isEmpty()); JournalStore disk(root); auto* retained=disk.find(id); QVERIFY(retained && retained->todayDates.isEmpty() && retained->calendarDates.contains(day.addDays(1)) && retained->portfolio && retained->layers==saved);
    }
    void independentStudioTabs() {
        QTemporaryDir root; QVERIFY(root.isValid()); const auto prev=qgetenv("CLOSETLAB_DATA_DIR"); qputenv("CLOSETLAB_DATA_DIR",root.path().toUtf8()); auto reset=qScopeGuard([&]{qputenv("CLOSETLAB_DATA_DIR",prev);});
        Catalog c(root.path()); MainWindow w(c,temp.filePath("looks"),true); w.show();
        w.findChild<QWidget*>("rail")->findChild<QButtonGroup*>()->button(2)->click();
        auto* s=w.findChild<StudioPage*>(); auto* tabs=s->findChild<QTabBar*>("studioTabs"); auto* canvas=s->findChild<QGraphicsView*>("studioCanvas"); QVERIFY(tabs && canvas); QCOMPARE(tabs->count(),1);
        auto id=c.garments.first().id; QList<QList<JournalLayer>> before; QList<QGraphicsItem*> chosen;
        for(int i=0;i<3;++i){
            if(i) s->loadOutfit({id,id,c.garments.at(i).id});
            auto* item=canvas->scene()->items(Qt::AscendingOrder).at(i); canvas->scene()->clearSelection(); item->setSelected(true);
            item->setPos(100+i*30,148+i*71); item->setScale(.75+i*.2); item->setRotation(-32+i*29); item->setZValue(13+i); chosen<<item; before<<s->composition();
        }
        QCOMPARE(tabs->count(),3);
        for(int i:{1,0,2}){tabs->setCurrentIndex(i); QCOMPARE(s->composition(),before[i]); QCOMPARE(canvas->scene()->selectedItems(),QList<QGraphicsItem*>{chosen[i]}); QCOMPARE(s->findChild<QSlider*>("studioRotation")->value(),-32+i*29);}
        for(auto size:{QSize(1100,720),QSize(1440,900)}){w.resize(size); QTest::qWait(80); QCOMPARE(w.size(),size); QVERIFY(w.grab().save(output.filePath(QString("studio-tabs-%1x%2.png").arg(size.width()).arg(size.height()))));}
        auto answer=[&](QMessageBox::StandardButton b, std::function<void()> next={}){QTimer::singleShot(0,&w,[=]{auto* msg=qobject_cast<QMessageBox*>(QApplication::activeModalWidget()); if(!msg || msg->objectName()!="studioClosePrompt") qFatal("Expected dirty close prompt"); if(next) next(); msg->button(b)->click();});};
        answer(QMessageBox::Cancel); tabs->tabCloseRequested(0); QCOMPARE(tabs->count(),3); QCOMPARE(tabs->currentIndex(),2);
        answer(QMessageBox::Cancel); QVERIFY(!w.close()); QVERIFY(w.isVisible()); QCOMPARE(tabs->count(),3);
        answer(QMessageBox::Discard); tabs->tabCloseRequested(0); QCOMPARE(tabs->count(),2);
        auto form=[&](bool fail){QTimer::singleShot(0,&w,[&,fail]{auto* d=qobject_cast<QDialog*>(QApplication::activeModalWidget()); if(!d || d->objectName()!="studioWorkDialog") qFatal("Expected work save form"); if(fail) QTimer::singleShot(0,d,[d]{auto* msg=qobject_cast<QMessageBox*>(QApplication::activeModalWidget()); if(!msg || msg->windowTitle()!="保存失败") qFatal("Expected persistence failure"); msg->accept(); QTimer::singleShot(0,d,&QDialog::reject);}); d->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Save)->click();});};
        const auto journal=root.filePath("calendar-journal.json"); QVERIFY(QDir().mkdir(journal)); answer(QMessageBox::Save,[&]{form(true);}); tabs->tabCloseRequested(0); QCOMPARE(tabs->count(),2); tabs->setCurrentIndex(0); QCOMPARE(s->composition(),before[1]); QVERIFY(QDir().rmdir(journal));
        answer(QMessageBox::Save,[&]{form(false);}); tabs->tabCloseRequested(0); QCOMPARE(tabs->count(),1); QCOMPARE(s->composition(),before[2]); JournalStore store(root.path()); QCOMPARE(store.records().size(),1); const auto saved=store.records().first(); QCOMPARE(saved.layers,before[1]); QVERIFY(s->startEdit(saved,StudioPage::Source::Portfolio)); QCOMPARE(tabs->count(),2); QCOMPARE(s->editingId(),saved.id); QCOMPARE(s->composition(),before[1]);
    }
    void workLayersAndRestore() {
        Catalog c(temp.filePath("workCatalog")); JournalStore store(temp.filePath("workStore")); TodayPage page(c); page.bindWorks(&store);
        auto* sheet=page.findChild<EditorialFlatLay*>(); auto* list=page.findChild<QListWidget*>("todayPieceList"); QVERIFY(sheet && list);
        auto draft=page.editWork(); QVERIFY(!draft.layers.isEmpty()); const QString id=draft.layers.first().garmentId;
        QVERIFY(sheet->setGarmentPlacement(id,QRectF(.2,.15,.3,.25),23)); auto moved=page.editWork(); QVERIFY(moved.layers!=draft.layers); QVERIFY(qAbs(moved.layers.first().rotation-23)<.001);
        moved.layers={{id,{321,140},1.24,27,7},{id,{90,311},.6,-41,-2},{"missing-test-id",{120,90},.8,14,3}};
        moved.title="手动构图"; moved.notes=QStringLiteral("这次保留原来的位置。\n").repeated(16); moved.portfolio=true; moved.todayDates={QDate::currentDate()}; moved.calendarDates=moved.todayDates;
        QVERIFY2(store.save(moved),qPrintable(store.error())); page.refreshInventory();
        QVERIFY(page.findChild<WeatherService*>()->manual(2,true)); QCOMPARE(page.editWork().id,moved.id); QVERIFY(page.editWork().layers==moved.layers);
        QCOMPARE(page.findChild<QLabel*>("todaySilhouette")->text(),store.todayWork(QDate::currentDate())->notes);
        QVERIFY(page.findChild<QLabel*>("todayMissing")->text().contains("missing-test-id"));
        QVERIFY(!page.findChild<QLabel*>("todayColorAnalysis")->text().contains("遥相呼应"));
        page.resize(870,620); page.show(); auto* note=page.findChild<QLabel*>("todaySilhouette");
        QTRY_VERIFY(note->height()>=note->heightForWidth(note->width()));
        QCOMPARE(listed(list),QStringList({id,id,"missing-test-id"})); auto* view=sheet->findChild<QGraphicsView*>(); QCOMPARE(view->sceneRect(),QRectF(0,0,480,600));
        auto* tile=view->scene()->items(Qt::AscendingOrder).at(1); QCOMPARE(tile->data(0).toString(),QString("missing-test-id")); QCOMPARE(tile->zValue(),3.); QVERIFY(QLineF(tile->mapToScene(QPointF(78,93)),QPointF(120,90)).length()<.001);
        QSignalSpy calendar(&page,&TodayPage::calendarWorkRequested); page.findChild<QPushButton*>("todayCalendar")->click(); QCOMPARE(calendar.count(),1); QCOMPARE(calendar.first().first().toString(),moved.id);
        page.findChild<QPushButton*>("todayRestoreAutomatic")->click(); QVERIFY(!store.todayWork(QDate::currentDate())); const auto* retained=store.find(moved.id); QVERIFY(retained && retained->portfolio && retained->calendarDates==moved.calendarDates && retained->layers==moved.layers); QVERIFY(page.editWork().id.isEmpty());
    }
    void A_baseline() {
        Catalog c(temp.filePath("A")); QCOMPARE(c.garments.size(),75); auto pool=snapshot("A.generated",c); QVERIFY(pool.size()>1);
        QJsonArray presets; for(const auto& o:c.outfits) presets.append(record(c,o)); evidence.insert("A.catalogPresets",presets);
        QSet<QString> keys; for(const auto& o:pool){ for(const auto& id:o.items) QVERIFY(c.find(id)); const auto k=core(c,o.items); QVERIFY(!k.isEmpty() && !keys.contains(k)); keys.insert(k); }
        c.outfits.clear(); const auto independent=snapshot("A.withoutPresets",c); QCOMPARE(pool.size(),independent.size()); for(int i=0;i<pool.size();++i) QCOMPARE(pool[i].items,independent[i].items);
    }
    void B_addThenC_hide() {
        Catalog c(temp.filePath("BC")); WeatherService service; QVERIFY(service.manual(29,false));
        auto before=snapshot("B.before",c,service.current,"通勤","简约"); QVERIFY(!before.isEmpty()); const auto hidden=before.first().items.value(0); QVERIFY(c.find(hidden));
        TodayPage page(c); auto* uiWeather=page.findChild<WeatherService*>(); auto* uiList=page.findChild<QListWidget*>("todayPieceList"); QVERIFY(uiWeather&&uiList); QVERIFY(uiWeather->manual(29,false));
        for(auto* combo:page.findChildren<QComboBox*>()){if(combo->findText("通勤")>=0)combo->setCurrentText("通勤"); else if(combo->findText("简约")>=0)combo->setCurrentText("简约");}
        QStringList personal;
        for(const auto& cat:QStringList{"上衣","下装","鞋履"}) {
            auto id=add(c,"个人夏日"+cat,cat,"夏","轻薄","棉",{"通勤","简约"}); QVERIFY(!id.isEmpty()); personal<<id;
            auto out=snapshot("B.afterAdd."+cat,c,service.current,"通勤","简约"); QStringList selected;
            for(const auto& o:out) selected.append(o.items); QVERIFY2(selected.contains(id),qPrintable("新增未进入组合: "+id));
            page.refreshInventory(); auto* next=page.findChild<QPushButton*>("todayNextOutfit"); QVERIFY(next); bool visible=false;
            for(int n=0;n<out.size();++n){if(listed(uiList).contains(id)){visible=true;break;}next->click();} QVERIFY(visible); evidence.insert("B.display."+cat,QJsonArray::fromStringList(listed(uiList)));
        }
        evidence.insert("C.hiddenPreviouslyRecommended",hidden); QVERIFY(c.setExamplesHidden(Catalog::Examples::All,true)); QVERIFY(!c.find(hidden)); QVERIFY(c.findArchived(hidden));
        const auto after=snapshot("C.afterHide",c,service.current,"通勤","简约"); QVERIFY(!after.isEmpty());
        for(const auto& o:after){ QVERIFY(!o.items.contains(hidden)); for(const auto& id:o.items) QVERIFY(personal.contains(id)); }
        for(const auto& id:personal) QVERIFY(after.first().items.contains(id)); page.refreshInventory(); QCOMPARE(listed(uiList),after.first().items);
        auto* calendar=page.findChild<QPushButton*>("todayCalendar"); QVERIFY(calendar&&calendar->isEnabled()); QSignalSpy save(&page,&TodayPage::calendarSaveRequested); calendar->click(); QCOMPARE(save.count(),1); QCOMPARE(save.first().at(1).toStringList(),listed(uiList));
    }
    void D_missingRole() {
        Catalog c(temp.filePath("D")); QVERIFY(c.setExamplesHidden(Catalog::Examples::All,true));
        const auto top=add(c,"棉上衣","上衣","四季","适中","棉"); const auto pants=add(c,"长裤","下装","四季","适中","棉"); QVERIFY(!top.isEmpty()&&!pants.isEmpty());
        auto pool=snapshot("D.noShoes",c); QVERIFY(!pool.isEmpty()); for(const auto& o:pool){QVERIFY(o.items.contains(top)&&o.items.contains(pants)); QCOMPARE(o.items.size(),2); QVERIFY(o.reason.contains("鞋"));}
    }
    void E_weather() {
        Catalog c(temp.filePath("E")); QVERIFY(c.setExamplesHidden(Catalog::Examples::All,true));
        auto summer=add(c,"短袖","上衣","夏","轻薄","亚麻"), winter=add(c,"毛衣","上衣","冬","厚实","羊毛"), base=add(c,"贴身打底","上衣","四季","适中","棉",{"内层"});
        auto pants=add(c,"长裤","下装","四季","适中","棉"), shoes=add(c,"休闲鞋","鞋履","四季","适中","布"), boots=add(c,"雨靴","鞋履","四季","适中","橡胶",{"防水"});
        auto coat=add(c,"冬外套","外套","冬","厚实","抓绒"), shell=add(c,"春秋外套","外套","春秋","轻薄","尼龙",{"防风"}), raincoat=add(c,"雨衣","外套","四季","未知","防水面料");
        for(const auto& id:{summer,winter,base,pants,shoes,boots,coat,shell,raincoat}) QVERIFY(!id.isEmpty());
        WeatherService svc; QVERIFY(svc.manual(32,false)); const auto hot=snapshot("E.hot",c,svc.current).value(0); QVERIFY(hot.items.contains(summer)&&!hot.items.contains(winter)); QVERIFY(hot.reason.contains("亚麻"));
        QVERIFY(svc.manual(5,false)); const auto cold=snapshot("E.cold",c,svc.current).value(0); QVERIFY(cold.items.contains(winter)&&cold.items.contains(base)&&cold.items.contains(coat)&&!cold.items.contains(summer)); QVERIFY(cold.reason.contains("羊毛")||cold.reason.contains("保暖"));
        QVERIFY(svc.manual(20,false)); const auto mild=snapshot("E.mild",c,svc.current).value(0); QVERIFY(!mild.items.contains(coat));
        svc.current.dailyMin=9;svc.current.dailyMax=23; auto swing=snapshot("E.swing",c,svc.current).value(0); QVERIFY(swing.items.contains(shell)&&swing.reason.contains("温差"));
        QVERIFY(svc.manual(20,true)); auto rain=snapshot("E.rain",c,svc.current).value(0); QVERIFY(rain.items.contains(boots)&&rain.items.contains(raincoat)&&rain.reason.contains("防水"));
        QVERIFY(svc.manual(20,false));svc.current.windSpeed=32; auto wind=snapshot("E.wind",c,svc.current).value(0); QVERIFY(wind.items.contains(shell)&&wind.reason.contains("防风"));
    }
    void unknownCoreAndWool() {
        Catalog c(temp.filePath("G")); QVERIFY(c.setExamplesHidden(Catalog::Examples::All,true));
        const auto wool=add(c,"上衣甲","上衣","","未知","羊毛"), pants=add(c,"下装甲","下装","","未知",""), shoes=add(c,"鞋甲","鞋履","","未知",""), coat=add(c,"外套甲","外套","","未知","羊毛");
        WeatherService svc;
        for(int t:{20,30}) { QVERIFY(svc.manual(t,false)); auto o=snapshot(QString("G.weak.%1").arg(t),c,svc.current).first(); QVERIFY(o.items.contains(wool)&&o.items.contains(pants)); QVERIFY(o.reason.contains("弱匹配")&&!o.reason.contains("保暖")); }
        auto thin=add(c,"上衣乙","上衣","夏","轻薄","羊毛"); QVERIFY(snapshot("G.thinWool",c,svc.current).first().items.contains(thin));
        QVERIFY(svc.manual(5,true)); auto cold=snapshot("G.freezingRain",c,svc.current).first(); QVERIFY(cold.items.contains(wool)&&cold.items.contains(pants)&&cold.items.contains(shoes)&&!cold.items.contains(thin)); QVERIFY(!cold.name.endsWith("草稿")&&cold.reason.contains("鞋履未确认防水")&&cold.reason.contains("外套保暖依据不足"));
    }
    void completeBeforeFragment() {
        Catalog c(temp.filePath("priority")); QVERIFY(c.setExamplesHidden(Catalog::Examples::All,true));
        auto top=add(c,"贴身打底","上衣","四季","适中","棉"), dress=add(c,"连衣裙","连衣裙","春秋","适中","棉"), shoes=add(c,"鞋","鞋履","四季","未知",""), coat=add(c,"厚外套","外套","冬","厚实","羽绒");
        WeatherService svc; QVERIFY(svc.manual(10,false)); for(const auto& o:snapshot("K.complete",c,svc.current)) QVERIFY(o.items.contains(dress)&&o.items.contains(shoes)&&!o.name.endsWith("草稿"));
        auto pants=add(c,"长裤","下装","四季","适中","棉"); auto layered=evaluateTodayOutfit(c,svc.current,{},{},{top,pants,shoes,coat}); QVERIFY(!layered.name.endsWith("草稿"));
        QVERIFY(svc.manual(34,true)); for(const auto& o:snapshot("K.hotRain",c,svc.current)) QVERIFY(!o.items.contains(coat)&&o.reason.contains("鞋履未确认防水"));
        c.garments.removeIf([&](const Garment& g){return g.id!=coat;}); Garment thick=c.garments.first(); thick.id="heavy-top"; thick.category="上衣"; c.garments.append(thick);
        auto draft=todayOutfits(c,svc.current,{},{}).first(); QVERIFY(draft.reason.contains("上衣（现有候选与天气冲突）")&&draft.reason.contains("鞋履（库存无此类）"));
        Garment one=thick; one.id="jumpsuit"; one.category="下装"; one.subcategory="连体裤"; one.warmth="适中"; one.material="棉"; one.name="短袖连体裤"; Garment shoe; shoe.id="shoe"; shoe.category="鞋履"; c.garments={one,shoe}; auto complete=todayOutfits(c,svc.current,{},{}).first(); QCOMPARE(complete.items,(QStringList{one.id,shoe.id})); QVERIFY(!complete.name.endsWith("草稿"));
    }
    void realFlatLay_data() {
        QTest::addColumn<QStringList>("ids");
        QTest::newRow("01-long-coat-shirt-trousers-loafers")<<QStringList{"exp-goods-487423","top-450259","pants-436604","shoes-11561810700"};
        QTest::newRow("02-trench-substitute-belted-long-coat-dress-bag")<<QStringList{"exp-goods-487423","uniqlo-461505-63","bag-481610"};
        QTest::newRow("03-knit-skirt-scarf")<<QStringList{"exp-goods-486087","skirt-453595","exp-goods-486203"};
        QTest::newRow("04-everyday-top-trousers-cap-bag")<<QStringList{"top-483461","pants-436604","cap-478306","bag-481610"};
        QTest::newRow("05-dress-necklace-earrings")<<QStringList{"exp-zara-00255157","N2241WOMCY_D001","E3366WOMCY_D03S"};
        QTest::newRow("06-ring-bracelet")<<QStringList{"B4241900","B6068115"};
        QTest::newRow("07-coat-many-accessories")<<QStringList{"exp-goods-487423","pants-476209","exp-goods-488440","exp-goods-486760","exp-goods-487802","pack-481359","shoes-11561810700"};
    }
    void realFlatLay() {
        QFETCH(QStringList,ids); const QString fixture=qEnvironmentVariable("CLOSETLAB_REAL_INVENTORY"); if(fixture.isEmpty())QSKIP("Set CLOSETLAB_REAL_INVENTORY to real inventory snapshot");
        Catalog c(fixture); EditorialFlatLay sheet(c); sheet.resize(855,615); sheet.show(); sheet.setOutfit(ids); QApplication::processEvents(); auto* v=sheet.findChild<QGraphicsView*>(); QVERIFY(v); auto* s=v->scene(); QCOMPARE(s->items().size(),ids.size());
        const auto pageRect=s->sceneRect(); QJsonArray pieces; QHash<QString,QPointF> centers;
        QHash<QString,int> visible; QHash<QString,QRectF> bounds;
        QRegion front; const QRect safe=pageRect.adjusted(0,31,0,-25).toAlignedRect();
        for(auto* item:s->items(Qt::DescendingOrder)){const QString id=item->data(0).toString(); auto* g=c.find(id); QVERIFY(g && ids.contains(id)); QVERIFY2(QFileInfo::exists(c.imagePath(*g)),qPrintable(id)); auto* pix=dynamic_cast<QGraphicsPixmapItem*>(item); QVERIFY(pix && !pix->pixmap().isNull()); const QRectF box=item->sceneBoundingRect(); centers[id]=box.center();
            // Measure the painted silhouette on its entire transformed extent (not a clipped screenshot).
            const QRect raster=box.toAlignedRect(); QImage mask(raster.size(),QImage::Format_ARGB32_Premultiplied); mask.fill(Qt::transparent);
            {QPainter p(&mask); p.translate(-raster.topLeft()); p.setWorldTransform(item->sceneTransform(),true); p.drawPixmap(pix->offset(),pix->pixmap());}
            QRegion ink; int total=0, covered=0;
            for(int y=0;y<mask.height();++y){const auto* row=reinterpret_cast<const QRgb*>(mask.constScanLine(y)); int x=0;
                while(x<mask.width()){while(x<mask.width() && qAlpha(row[x])<64)++x; const int start=x;
                    while(x<mask.width() && qAlpha(row[x])>=64){covered+=front.contains(raster.topLeft()+QPoint(x,y)); ++x;}
                    if(x>start){total+=x-start; ink+=QRect(raster.x()+start,raster.y()+y,x-start,1);}}}
            QVERIFY2(total>0 && safe.contains(ink.boundingRect()),qPrintable(id+" contour crosses artwork boundary"));
            QVERIFY2(covered<=total*.12,qPrintable(id+QString(" effective occlusion %1/%2").arg(covered).arg(total)));
            const QRect extent=ink.boundingRect(); const auto core=ink.intersected(extent.adjusted(extent.width()/5,extent.height()/5,-extent.width()/5,-extent.height()/5));
            auto pixels=[](const QRegion& r){int n=0; for(const QRect& rect:r)n+=rect.width()*rect.height(); return n;};
            QVERIFY2(pixels(core & front)<=qMax(2,pixels(core)/50),qPrintable(id+" core obscured"));
            if(QStringList{"B4241900","B6068115","N2241WOMCY_D001","E3366WOMCY_D03S"}.contains(id)) QVERIFY2(covered<=qMax(2,total/50),qPrintable(id+" jewelry obscured"));
            front+=ink; visible[id]=total-covered; bounds[id]=extent;
            const bool card=item->shape().contains(item->boundingRect().adjusted(1,1,-1,-1)); if(id=="exp-goods-486203" || id=="exp-goods-486760")QVERIFY2(card,qPrintable(id));
            QPoint hit(-1,-1); const auto screen=v->mapFromScene(box).boundingRect().intersected(v->viewport()->rect()); for(int y=screen.top();y<=screen.bottom() && hit.x()<0;y+=2)for(int x=screen.left();x<=screen.right();x+=2)if(v->itemAt(x,y)==item){hit={x,y};break;} QVERIFY2(hit.x()>=0,qPrintable(id)); QTest::mouseClick(v->viewport(),Qt::LeftButton,{},hit); QCOMPARE(s->selectedItems(),QList<QGraphicsItem*>{item});
            pieces.append(QJsonObject{{"id",id},{"name",g->name},{"category",g->category},{"subcategory",g->subcategory},{"originalCard",card},{"inkPixels",total},{"occludedPixels",covered},{"bounds",QJsonArray{box.x(),box.y(),box.width(),box.height()}}});
        }
        const auto coat=QStringLiteral("exp-goods-487423");
        if(ids.contains(coat)){
            QVERIFY(bounds[coat].height()>bounds[coat].width()*1.3);
            for(const auto& id:ids){const auto category=c.find(id)->filterCategory();
                if(category=="包袋" || category=="鞋履" || category=="配饰") QVERIFY2(visible[coat]>visible[id],qPrintable(id));}
        }
        if(ids.contains("cap-478306")) QVERIFY(bounds["cap-478306"].center().y()<bounds["bag-481610"].center().y());
        if(ids.contains("exp-zara-00255157")) for(const auto& id:ids.mid(1)) QVERIFY(visible[ids.first()]>visible[id]*2);
        sheet.selectGarment({}); const QString tag=QString::fromLatin1(QTest::currentDataTag()); QVERIFY(sheet.grab().save(output.filePath(tag+".png"))); const auto mode=sheet.layoutMode(); const auto layers=sheet.layers(); QCOMPARE(layers.size(),ids.size()); sheet.setLayers(layers); QCOMPARE(sheet.layers(),layers); const auto studio=s->sceneRect(); const double fit=studio.width()/pageRect.width();
        for(auto* item:s->items()){const auto id=item->data(0).toString(); const auto expected=studio.center()+(centers[id]-pageRect.center())*fit; QVERIFY2(QLineF(item->sceneBoundingRect().center(),expected).length()<5,qPrintable(id));}
        evidence["flatLay."+tag]=QJsonObject{{"mode",mode},{"pieces",pieces}};
    }
    void realCompositionFamilies() {
        const QString fixture=qEnvironmentVariable("CLOSETLAB_REAL_INVENTORY"); if(fixture.isEmpty())QSKIP("Set CLOSETLAB_REAL_INVENTORY");
        Catalog c(fixture); EditorialFlatLay sheet(c); auto* view=sheet.findChild<QGraphicsView*>(); QVERIFY(view);
        QHash<QString,QList<QPointF>> signatures;
        for(const auto& ids:QList<QStringList>{{"top-483461","pants-436604","bag-481610"},{"exp-goods-487423","top-450259","pants-436604","shoes-11561810700"},{"exp-zara-00255157","N2241WOMCY_D001","E3366WOMCY_D03S"},{"B4241900","B6068115"},{"exp-goods-486087","skirt-453595","exp-goods-486203"},{"top-483461"}}){
            for(const auto& id:ids) QVERIFY(c.find(id)); sheet.setOutfit(ids); const auto mode=sheet.layoutMode(); QVERIFY(!mode.isEmpty());
            // Position and area of the dominant piece, plus spread of the rest, independent of IDs and counts.
            QRectF hero, cluster; for(auto* it:view->scene()->items()){const auto r=it->sceneBoundingRect(); cluster|=r; if(r.width()*r.height()>hero.width()*hero.height())hero=r;}
            const auto scene=view->sceneRect(); signatures[mode]<<QPointF(hero.center().x()/scene.width(),cluster.height()/scene.height());
        }
        QVERIFY2(signatures.size()>=3,qPrintable("Only these layout families were exercised: "+signatures.keys().join(", ")));
        const auto keys=signatures.keys(); for(int i=0;i<keys.size();++i)for(int j=0;j<i;++j){qreal separation=0;
            for(auto a:signatures[keys[i]])for(auto b:signatures[keys[j]])separation=qMax(separation,QLineF(a,b).length());
            QVERIFY2(separation>.05,qPrintable(keys[i]+" and "+keys[j]+" have indistinguishable geometry"));}
    }
    void realStudioTransforms_data() {
        QTest::addColumn<QString>("id"); QTest::newRow("top")<<QString("top-483461"); QTest::newRow("long-coat")<<QString("exp-goods-487423"); QTest::newRow("bag")<<QString("bag-481610");
    }
    void realStudioTransforms() {
        QFETCH(QString,id); const QString fixture=qEnvironmentVariable("CLOSETLAB_REAL_INVENTORY"); if(fixture.isEmpty())QSKIP("Set CLOSETLAB_REAL_INVENTORY");
        Catalog c(fixture); const auto* g=c.find(id); QVERIFY(g); const QSize original=QImageReader(c.imagePath(*g)).size(); QVERIFY(original.isValid());
        const auto source=c.canvasPixmap(*g); QVERIFY(!source.isNull()); QTemporaryDir archive; QVERIFY(archive.isValid()); JournalStore store(archive.path());
        StudioPage page(c); page.bindWorks(&store); page.resize(1300,820); page.show(); QApplication::processEvents();
        auto* library=page.findChild<QListWidget*>("studioLibrary"); auto* view=page.findChild<QGraphicsView*>("studioCanvas"); auto* zoom=page.findChild<QSlider*>("studioScale"); auto* rotate=page.findChild<QSlider*>("studioRotation"); auto* add=page.findChild<QPushButton*>("primary"); QVERIFY(library && view && zoom && rotate && add);
        int row=0; while(row<library->count() && library->item(row)->data(Qt::UserRole).toString()!=id)++row; QVERIFY(row<library->count()); library->setCurrentRow(row); QTest::mouseClick(add,Qt::LeftButton);
        auto selected=view->scene()->selectedItems(); QCOMPARE(selected.size(),1); auto* piece=dynamic_cast<GarmentItem*>(selected.first()); QVERIFY(piece); QCOMPARE(piece->garmentId(),id);
        const auto texture=piece->pixmap().toImage(); QCOMPARE(texture,source.toImage()); const auto initial=piece->sceneBoundingRect(); QCOMPARE(piece->scale(),1.);
        const auto oldTexture=c.pixmap(*g,{156,186}); const auto legacy=oldTexture.deviceIndependentSize(); QVERIFY(qAbs(initial.width()-legacy.width())<=2 && qAbs(initial.height()-legacy.height())<=2);
        // Compare actual texture pixels to 3x logical footprint, capped by the real source's longest side.
        const int backing=qMax(texture.width(),texture.height()); QVERIFY2(backing>=qMin(qMax(original.width(),original.height()),qRound(qMax(initial.width(),initial.height())*3))*.90,qPrintable(id+" uses thumbnail-resolution backing"));
        QJsonArray samples; QImage zoomed;
        for(int percent:{100,150,200,300,50,300}){
            zoom->setValue(percent); QApplication::processEvents(); const qreal factor=percent/100.; QCOMPARE(piece->scale(),factor); const QRectF rect=piece->sceneBoundingRect();
            QVERIFY(qAbs(rect.width()-initial.width()*factor)<1 && qAbs(rect.height()-initial.height()*factor)<1); QCOMPARE(piece->pixmap().toImage(),texture);
            const auto screen=view->viewport()->grab().toImage(); QString suffix=QString::number(percent); if(percent==300){if(!zoomed.isNull()){QCOMPARE(screen,zoomed); suffix+="-after-shrink";} else zoomed=screen;}
            QVERIFY(screen.save(output.filePath("studio-"+id+"-"+suffix+".png"))); samples.append(QJsonObject{{"percent",percent},{"sceneWidth",rect.width()},{"sceneHeight",rect.height()}});
        }
        rotate->setValue(21); QCOMPARE(piece->rotation(),21.); const auto before=piece->pos(); QPoint start(-1,-1); const auto r=view->mapFromScene(piece->sceneBoundingRect()).boundingRect().intersected(view->viewport()->rect().adjusted(0,0,-38,-30));
        for(int y=r.top();start.x()<0 && y<=r.bottom();y+=4)for(int x=r.left();x<=r.right();x+=4)if(view->itemAt(x,y)==piece){start={x,y};break;} QVERIFY(start.x()>=0); const QPoint end=start+QPoint(36,28);
        QTest::mousePress(view->viewport(),Qt::LeftButton,{},start); QTest::mouseMove(view->viewport(),(start+end)/2); QTest::mouseMove(view->viewport(),end); QTest::mouseRelease(view->viewport(),Qt::LeftButton,{},end);
        QVERIFY(QLineF(before+view->mapToScene(end)-view->mapToScene(start),piece->pos()).length()<3); const auto layers=page.composition(); QCOMPARE(layers.size(),1); QCOMPARE(layers.first().scale,3.); QCOMPARE(layers.first().rotation,21.); QCOMPARE(layers.first().pos,piece->pos());
        auto* save=page.findChild<QPushButton*>("studioSaveWork"); QVERIFY(save); QTimer::singleShot(0,&page,[]{auto* dlg=qobject_cast<QDialog*>(QApplication::activeModalWidget()); if(!dlg)qFatal("Missing save dialog"); const auto guard=qScopeGuard([&]{if(dlg->isVisible())dlg->reject();}); auto* box=dlg->findChild<QDialogButtonBox*>(); QVERIFY(box && box->button(QDialogButtonBox::Save)); box->button(QDialogButtonBox::Save)->click();}); QTest::mouseClick(save,Qt::LeftButton);
        JournalStore readback(archive.path()); const auto* saved=readback.find(page.editingId()); QVERIFY(saved && saved->layers==layers);
        StudioPage reopened(c); reopened.bindWorks(&readback); QVERIFY(reopened.restoreRecord(*saved)); QVERIFY(reopened.composition()==layers); auto* restoredView=reopened.findChild<QGraphicsView*>("studioCanvas"); QVERIFY(restoredView); auto restored=restoredView->scene()->items(); QCOMPARE(restored.size(),1); auto* restoredPiece=dynamic_cast<GarmentItem*>(restored.first()); QVERIFY(restoredPiece); QCOMPARE(restoredPiece->pixmap().toImage(),texture);
        reopened.resize(page.size()); reopened.show(); QApplication::processEvents(); QVERIFY(reopened.grab().save(output.filePath("studio-"+id+"-restored.png")));
        evidence["studio."+id]=QJsonObject{{"original",QJsonArray{original.width(),original.height()}},{"backing",QJsonArray{texture.width(),texture.height()}},{"legacyBacking",QJsonArray{oldTexture.width(),oldTexture.height()}},{"devicePixelRatio",source.devicePixelRatio()},{"scales",samples},{"savedRotation",layers.first().rotation},{"savedPosition",QJsonArray{piece->pos().x(),piece->pos().y()}}};
    }
    void realInventoryMatrix() {
        const QString fixture=qEnvironmentVariable("CLOSETLAB_REAL_INVENTORY"); if(fixture.isEmpty()) QSKIP("Set CLOSETLAB_REAL_INVENTORY to a read-only copy of the real inventory");
        Catalog c(fixture); QCOMPARE(c.garments.size(),75); TodayPage page(c);
        auto* list=page.findChild<QListWidget*>("todayPieceList"); auto* next=page.findChild<QPushButton*>("todayNextOutfit"); auto* svc=page.findChild<WeatherService*>(); QVERIFY(list && next && svc);
        QComboBox *sc=nullptr,*st=nullptr; for(auto* b:page.findChildren<QComboBox*>()){if(b->findText("通勤")>=0)sc=b; if(b->findText("简约")>=0)st=b;} QVERIFY(sc && st);
        const QStringList jewelry={"耳饰","项链","戒指","手链"}; QJsonObject counts; QJsonArray rows; int total=0;
        auto groups=[&](const QStringList& ids){QStringList ret; for(const auto& id:ids){const auto* g=c.find(id); if(!g)continue; auto group=todayAccessoryGroup(*g); if(!group.isEmpty() && !ret.contains(group))ret<<group;}return ret;};
        for(const auto& scene:QStringList{"日常","通勤","运动","旅行","约会"}) for(const auto& style:QStringList{"不限风格","简约","复古"}) for(int t:{5,20,30}) {
            sc->setCurrentText(scene); st->setCurrentText(style); QVERIFY(svc->manual(t,false)); page.refreshInventory(); const QString filter=style=="不限风格"?QString():style; const auto pool=todayOutfits(c,svc->current,scene,filter); QVERIFY(!pool.isEmpty());
            for(int round=0;round<qMin(3,int(pool.size()));++round){const auto& base=pool[round]; const auto included=listed(list); QCOMPARE(core(c,included),core(c,base.items)); QStringList candidates,cards;
                for(const auto& p:todayAccessories(c,svc->current,base,scene,filter)) candidates<<p.id;
                for(auto* f:page.findChildren<QFrame*>("todayAccessoryCard")) cards<<f->property("garmentId").toString();
                for(const auto& pair:QList<QPair<QString,QStringList>>{{"candidate",groups(candidates)},{"card",groups(cards)},{"included",groups(included)}}){auto gs=pair.second; bool jewel=false,large=false; for(const auto& g:gs){auto k=pair.first+":"+g; counts[k]=counts[k].toInt()+1; jewel|=jewelry.contains(g); large|=!jewelry.contains(g);} for(const auto& k:QStringList{pair.first+":anyJewelry",pair.first+":anyLarge"}) counts[k]=counts[k].toInt()+(k.endsWith("Jewelry")?jewel:large);}
                rows.append(QJsonObject{{"scene",scene},{"style",style},{"temperature",t},{"round",round+1},{"base",QJsonArray::fromStringList(base.items)},{"candidates",QJsonArray::fromStringList(candidates)},{"cards",QJsonArray::fromStringList(cards)},{"included",QJsonArray::fromStringList(included)}}); ++total; next->click(); QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
            }
        }
        evidence["realInventoryMatrix"]=QJsonObject{{"inventory",int(c.garments.size())},{"observations",total},{"counts",counts},{"rows",rows}};
    }
    void releaseOverlay() {
        const auto state=qEnvironmentVariable("CLOSETLAB_OVERLAY_FIXTURE");
        QDir root(temp.filePath("overlay")); QVERIFY(root.mkpath("."));
        if(state.isEmpty()){ Catalog fixture(root.path()); QVERIFY(fixture.garments.size()>=23); const auto pieces=fixture.garments.mid(0,23); for(auto g:pieces){ g.name+=" · 验收"; QVERIFY(fixture.updateGarment(g)); } }
        else QVERIFY(QFile::copy(state,root.filePath("examples.json")));
        QFile f(root.filePath("examples.json")); QVERIFY(f.open(QIODevice::ReadOnly)); const auto edits=QJsonDocument::fromJson(f.readAll()).object()["edits"].toObject(); QCOMPARE(edits.size(),23);
        Catalog c(root.path()); QCOMPARE(c.garments.size(),75); for(auto it=edits.begin();it!=edits.end();++it){auto* g=c.find(it.key()); QVERIFY(g); const auto expected=it.value().toObject(); QCOMPARE(g->category,expected["category"].toString()); QCOMPARE(g->warmth,expected["warmth"].toString()); QCOMPARE(g->subcategory,expected["subcategory"].toString());}
        WeatherService svc; QJsonObject audit;
        for(int t:{10,20,34,-8}) { QVERIFY(svc.manual(t,t==20)); QJsonObject counts; for(const auto& g:c.garments){QString slot; auto fit=todayFit(g,svc.current,&slot); if(slot.isEmpty())continue; auto n=counts[slot].toObject(); if(n.isEmpty()) n=QJsonObject{{"strict",0},{"weak",0},{"styling",0},{"excluded",0}}; const QString key=QStringList{"strict","weak","styling","excluded"}.at(int(fit)); n[key]=n[key].toInt()+1; counts[slot]=n;}
            auto pool=todayOutfits(c,svc.current,"日常",{}); QVERIFY(!pool.isEmpty()); for(const auto& o:pool){QSet<QString> roles;for(const auto& id:o.items){auto* g=c.find(id);QVERIFY(g);QString slot; QVERIFY(todayFit(*g,svc.current,&slot)!=TodayFit::Excluded);roles.insert(slot);} QVERIFY(roles.contains("鞋履")&&(roles.contains("连衣裙")||(roles.contains("上衣")&&roles.contains("下装"))));}
            audit[QString::number(t)]=QJsonObject{{"roleCounts",counts},{"first",record(c,pool.first())}};
        } evidence["releaseOverlay75x23"]=audit;
    }
    void completenessByRole() {
        Catalog c(temp.filePath("H")); c.garments.clear(); Garment a; a.id="a"; a.name="单品"; a.category="上衣"; Garment z=a; z.id="z"; z.warmth="适中"; c.garments={a,z};
        QCOMPARE(snapshot("H.knownThickness",c).first().items,QStringList{"z"});
        c.garments[0].category=c.garments[1].category="鞋履"; QCOMPARE(snapshot("H.irrelevantThickness",c).first().items,QStringList{"a"});
        c.garments[1].material="银"; QCOMPARE(snapshot("H.knownMaterial",c).first().items,QStringList{"z"});
    }
    void groupCoordination() {
        Catalog c(temp.filePath("I")); c.garments.clear(); Garment top; top.id="top"; top.category="上衣"; top.color="蓝"; top.styleTags={"正式","防水"};
        Garment a=top; a.category="下装"; a.id="a"; a.styleTags={"运动","防水"}; Garment z=a; z.id="z"; z.styleTags={"正式"};
        Garment extra=a; extra.id="cap"; extra.category="配饰"; extra.source=Garment::Source::Personal; c.garments={top,a,z,extra};
        auto o=snapshot("I.coordinated",c).first(); QVERIFY(o.items.contains(z.id)&&!o.items.contains(extra.id)); QVERIFY(o.reason.contains("蓝同色呼应")&&o.reason.contains("正式风格呼应"));
        auto conflict=evaluateTodayOutfit(c,{},"日常",{},{top.id,a.id}); QVERIFY(conflict.reason.contains("正式与运动风格冲突")&&!conflict.reason.contains("防水风格"));
        c.garments[0].styleTags={"防水"}; c.garments[1].styleTags={"防风"}; c.garments[2].styleTags={"防水"}; c.garments.removeLast();
        o=snapshot("I.functionalOnly",c).first(); QVERIFY(o.items.contains(a.id)); QVERIFY(!o.reason.contains("风格"));
    }
    void corePaletteAndSummerAccessory() {
        Catalog c(temp.filePath("J")); c.garments.clear(); Garment top; top.id="top"; top.category="上衣"; top.color="深蓝"; top.season="夏"; top.styleTags={"正式","简约"};
        Garment a=top; a.category="下装"; a.id="a"; a.color="红"; Garment z=a; z.id="z"; z.color="浅蓝";
        Garment glove=top; glove.category="配饰"; glove.id="glove"; glove.season="冬"; glove.name="羊毛手套";
        Garment cap=glove; cap.id="cap"; cap.season="夏"; cap.name="帽子"; cap.styleTags={"运动","简约"};
        c.garments={top,a,z,glove,cap}; WeatherService svc; QVERIFY(svc.manual(30,false)); auto o=snapshot("J.corePalette",c,svc.current).first();
        QCOMPARE(o.items,(QStringList{top.id,z.id})); QVERIFY(o.reason.contains("同色系"));
    }
    void editorialNotes_data() {
        QTest::addColumn<QString>("color"); QTest::addColumn<QString>("cut"); QTest::addColumn<QString>("fabric"); QTest::addColumn<QString>("phrase"); QTest::addColumn<QString>("detail");
        QTest::newRow("same-color")<<QString("深蓝")<<QString()<<QString()<<QString("遥相呼应")<<QString("深蓝");
        QTest::newRow("related-colors")<<QString("浅蓝")<<QString()<<QString()<<QString("换了个调子")<<QString("浅蓝");
        QTest::newRow("documented-cut")<<QString("未标注")<<QString("阔腿")<<QString("羊毛")<<QString("先看裤子")<<QString("阔腿");
        QTest::newRow("different-fabrics")<<QString()<<QString()<<QString("亚麻")<<QString("变化留给了面料")<<QString("裤子用亚麻");
        QTest::newRow("unknown")<<QString("未知")<<QString()<<QString("未填写")<<QString("暂不作判断")<<QString("衬衫");
    }
    void editorialNotes() {
        QFETCH(QString,color); QFETCH(QString,cut); QFETCH(QString,fabric); QFETCH(QString,phrase); QFETCH(QString,detail);
        Catalog c(temp.filePath("editorial")); Garment top; top.id="note-top"; top.category="上衣"; top.name="衬衫";
        top.color=color.contains("蓝")?QString("深蓝"):QString(); top.material="棉";
        Garment pants; pants.id="note-pants"; pants.category="下装"; pants.name="裤子"; pants.color=color; pants.subcategory=cut; pants.material=fabric;
        Garment pin; pin.id="note-pin"; pin.category="配饰"; pin.name="胸针"; pin.styleTags={"日常"};
        c.garments={top,pants,pin}; TodayPage page(c);
        auto note=page.findChild<QLabel*>("todayColorAnalysis")->text(); QVERIFY2(note.contains(phrase) && note.contains(detail),qPrintable(note));
        QVERIFY(!note.contains("未知") && !note.contains("未填写") && !note.contains("胸针"));
        if(color=="未知") {
            auto* toggle=page.findChild<QPushButton*>("todayAccessoryToggle"); QVERIFY(toggle); toggle->click();
            QVERIFY(page.findChild<QLabel*>("todayColorAnalysis")->text().contains("胸针"));
        }
        QVERIFY(page.findChild<QLabel*>("todayMissing")->text().contains("鞋履"));
        QVERIFY(page.findChild<WeatherService*>()->manual(2,true));
        QVERIFY(page.findChild<QLabel*>("todayLookReason")->text().contains("未搭配外套"));
    }
    void F_ui() {
        auto baseOnly=[](const Catalog& c,const QStringList& ids){QStringList base; for(const auto& id:ids)if(auto* g=c.find(id); g && todayAccessoryGroup(*g).isEmpty())base<<id;return base;};
        Catalog c(temp.filePath("F")); MainWindow window(c,{},true); window.show(); QVERIFY(QTest::qWaitForWindowExposed(&window));
        auto* page=window.findChild<TodayPage*>(); QVERIFY(page); auto* list=page->findChild<QListWidget*>("todayPieceList"); auto* next=page->findChild<QPushButton*>("todayNextOutfit"); auto* fav=page->findChild<QPushButton*>("todayFavoriteOutfit"); QVERIFY(list&&next&&fav);
        auto pool=snapshot("F.initialPool",c); QVERIFY(pool.size()>1); QCOMPARE(baseOnly(c,listed(list)),pool.first().items);
        auto* view=page->findChild<EditorialFlatLay*>()->findChild<QGraphicsView*>(); QVERIFY(view);
        QHash<QString,QSize> smallPieces;
        for(const auto size:{QSize(1100,720),QSize(1440,900)}) {
            window.resize(size); QTest::qWait(80); QCOMPARE(window.size(),size); auto shot=window.grab(); QCOMPARE(shot.deviceIndependentSize().toSize(),size); QCOMPARE(shot.size(),size*shot.devicePixelRatio());
            const auto suffix=QString("%1x%2").arg(size.width()).arg(size.height()); QVERIFY(shot.save(output.filePath("after-"+suffix+".png")));
            QJsonObject boxes; auto rect=[&](QWidget* w){return QRect(w->mapTo(&window,QPoint()),w->size());};
            for(const auto& id:QStringList{"todayWeatherCard","todayFlatLay","todayAccessorySection","todayNotes","todayLookReason","todayColorAnalysis","todaySilhouette","todaySceneAnalysis","todaySource","todayMissing","todayRegenerate","todayNextOutfit","todayFavoriteOutfit"}){
                auto* w=page->findChild<QWidget*>(id); QVERIFY2(w,qPrintable(id)); const QRect r=rect(w); auto* scroll=page->findChild<QScrollArea*>("todayPageScroll"); QVERIFY(scroll); const bool accessory=id=="todayAccessorySection"; if(accessory){auto* card=page->findChild<QWidget*>("todayFlatLay")->parentWidget(); QVERIFY(r.top()>rect(card).bottom()); QCOMPARE(r.width(),card->width()); scroll->ensureVisible(0,w->mapTo(scroll->widget(),QPoint()).y()+20,0,0);}
                const QPoint probe=accessory?rect(w).topLeft()+QPoint(18,18):r.center(); auto* painted=window.childAt(probe); QVERIFY2(w->isVisible() && (accessory || window.rect().contains(r)) && (painted==w || (painted && w->isAncestorOf(painted))),qPrintable(id)); if(accessory)scroll->verticalScrollBar()->setValue(0);
                if(auto* label=qobject_cast<QLabel*>(w)){ QVERIFY2(!label->text().isEmpty(),qPrintable(id)); QVERIFY2(!label->hasHeightForWidth() || label->height()>=label->heightForWidth(label->width()),qPrintable(id)); }
                boxes.insert(id,QJsonArray{r.x(),r.y(),r.width(),r.height()});
                evidence.insert("F.geometry."+suffix,boxes);
            }
            const QRect flat=rect(page->findChild<QWidget*>("todayFlatLay")), reason=rect(page->findChild<QWidget*>("todayLookReason"));
            auto* notes=page->findChild<QWidget*>("todayNotes"); QVERIFY(!notes->findChild<QScrollArea*>()); QVERIFY(qAbs(flat.height()-qRound(flat.width()*405./500))<=4); QVERIFY(qAbs(3*flat.width()-5*notes->width())<=4);
            const auto* rail=window.findChild<QWidget*>("rail"); QVERIFY(rail); QCOMPARE(rail->width(),220);
            auto* card=page->findChild<QWidget*>("todayFlatLay")->parentWidget();
            auto* accessories=page->findChild<QWidget*>("todayAccessorySection");
            auto gap=[](int end,int start){const int distance=start-end-1; return distance>=12 && distance<=16;};
            QVERIFY(gap(rect(page->findChild<QWidget*>("todayWeatherCard")).bottom(),rect(card).top()));
            QVERIFY(gap(flat.right(),rect(notes).left())); QVERIFY(gap(rect(card).bottom(),rect(accessories).top()));
            auto* edit=page->findChild<QPushButton*>("todayEditOutfit"); auto* calendar=page->findChild<QPushButton*>("todayCalendar");
            QVERIFY(gap(rect(notes).bottom(),rect(list).top())); QVERIFY(gap(rect(list).bottom(),rect(edit).top()));
            QVERIFY(gap(rect(edit).bottom(),rect(next).top())); QVERIFY(gap(rect(next).bottom(),rect(calendar).top()));
            QCOMPARE(edit->width(),notes->width()); QCOMPARE(calendar->width(),notes->width());
            auto* scroller=page->findChild<QScrollArea*>("todayPageScroll"); scroller->verticalScrollBar()->setValue(scroller->verticalScrollBar()->maximum());
            QVERIFY(window.grab().save(output.filePath("accessories-"+suffix+".png"))); scroller->verticalScrollBar()->setValue(0);
            QCOMPARE(baseOnly(c,listed(list)),pool.first().items);
            const auto painted=view->viewport()->grab().toImage(); QJsonObject pieces;
            for(auto* item:view->scene()->items()) {
                const QString id=item->data(0).toString(); item->hide();
                const auto without=view->viewport()->grab().toImage(); item->show(); QRect bounds;
                for(int y=0;y<painted.height();++y) for(int x=0;x<painted.width();++x)
                    if(painted.pixel(x,y)!=without.pixel(x,y)) bounds|=QRect(x,y,1,1);
                QVERIFY(!bounds.isEmpty()); pieces.insert(id,QJsonArray{bounds.width(),bounds.height()});
                if(size.width()==1100) smallPieces.insert(id,bounds.size());
                else { QVERIFY(smallPieces.contains(id)); QVERIFY(bounds.width()>smallPieces[id].width() && bounds.height()>smallPieces[id].height()); }
            }
            QCOMPARE(pieces.size(),listed(list).size()); evidence.insert("F.paintedPieces."+suffix,pieces);
            QList<QRect> sections; for(const auto& id:{"todayColorAnalysis","todaySilhouette","todayLookReason","todaySceneAnalysis","todayMissing","todaySource"}){const QRect r=rect(page->findChild<QWidget*>(id)); QVERIFY(rect(notes).contains(r)); for(const auto& prior:sections) QVERIFY(!prior.intersects(r)); sections<<r;}
            QVERIFY(reason.left()>flat.right()); QVERIFY(window.rect().contains(reason.topLeft())); QVERIFY(window.rect().contains(rect(next))); QVERIFY(window.rect().contains(rect(fav)));
        }
        QSet<QString> seen; QJsonArray cycle; const auto first=listed(list); QTest::mouseClick(fav,Qt::LeftButton); QVERIFY(fav->isChecked());
        for(int i=0;i<pool.size();++i){ const auto ids=listed(list); const auto key=core(c,ids); QVERIFY(!seen.contains(key));seen.insert(key);cycle.append(QJsonArray::fromStringList(ids)); QVERIFY(next->isEnabled()); QTest::mouseClick(next,Qt::LeftButton); }
        evidence.insert("F.clickedCycle",cycle); QCOMPARE(listed(list),first); QVERIFY(fav->isChecked());
        QSettings prefs(QSettings::IniFormat,QSettings::UserScope,"ClosetLab","ClosetLab"); QCOMPARE(prefs.value(fav->property("favoriteKey").toString()).toStringList(),first);
        auto* regen=page->findChild<QPushButton*>("todayRegenerate"); QVERIFY(regen); QTest::mouseClick(regen,Qt::LeftButton); QVERIFY(core(c,listed(list))!=core(c,first)); evidence.insert("F.regenerated",QJsonArray::fromStringList(listed(list)));
        for(int i=0;i<pool.size() && listed(list)!=first;++i) QTest::mouseClick(next,Qt::LeftButton); QCOMPARE(listed(list),first);
        auto* toggle=page->findChild<QPushButton*>("todayPieceListToggle"); QVERIFY(toggle&&list->isVisible()); QTest::mouseClick(toggle,Qt::LeftButton); auto* full=page->findChild<QListWidget*>("todayFullPieceList"); QVERIFY(full&&full->isVisible()); QCOMPARE(listed(full),listed(list)); full->window()->close();
        QComboBox *occasion=nullptr,*style=nullptr; for(auto* combo:page->findChildren<QComboBox*>()){if(combo->findText("通勤")>=0) occasion=combo; if(combo->findText("简约")>=0) style=combo;} QVERIFY(occasion&&style);
        occasion->setCurrentText("通勤");style->setCurrentText("简约"); const auto filtered=snapshot("F.filtered",c,Weather{},"通勤","简约"); QVERIFY(!filtered.isEmpty()); QCOMPARE(baseOnly(c,listed(list)),filtered.first().items);
        occasion->setCurrentIndex(0);style->setCurrentIndex(0); QCOMPARE(listed(list),first);
        auto* sheet=page->findChild<EditorialFlatLay*>(); auto* choices=page->findChild<QComboBox*>("todayReplacementCandidates"); auto* replace=page->findChild<QPushButton*>("todayReplacePiece"); QVERIFY(sheet&&choices&&replace);
        QString old,fresh; for(const auto& id:first){sheet->selectGarment(id); if(replace->isEnabled()&&choices->count()){old=id;fresh=choices->currentData().toString();break;}}
        QVERIFY(c.find(old)&&c.find(fresh)); QCOMPARE(c.find(old)->category,c.find(fresh)->category); QTest::mouseClick(replace,Qt::LeftButton);
        auto expected=first;expected[expected.indexOf(old)]=fresh; QCOMPARE(listed(list),expected); QVERIFY(!fav->isChecked());
        const auto evaluated=evaluateTodayOutfit(c,Weather{},"日常",{},expected); QCOMPARE(evaluated.items,baseOnly(c,expected));
        QCOMPARE(page->findChild<QLabel*>("todayLookReason")->toolTip(),evaluated.reason);
        evidence.insert("F.replaced",record(c,evaluated)); QSignalSpy edit(page,&TodayPage::editRequested); auto* editButton=page->findChild<QPushButton*>("todayEditOutfit"); QVERIFY(editButton); editButton->click(); QCOMPARE(edit.count(),1); QCOMPARE(edit.first().first().toStringList(),expected);
        auto piece=*c.find(fresh); piece.name="更新后单品"; QVERIFY(c.updateGarment(piece)); page->refreshInventory();
        snapshot("F.afterUpdate",c); const auto ids=listed(list); QVERIFY(!ids.isEmpty()); const auto updated=evaluateTodayOutfit(c,Weather{},"日常",{},ids); evidence.insert("F.displayAfterUpdate",record(c,updated));
        QCOMPARE(page->findChild<QLabel*>("todayLookReason")->toolTip(),updated.reason);
        if(ids.contains(fresh)) QCOMPARE(list->item(ids.indexOf(fresh))->text(),piece.name);
        QVERIFY(c.setExamplesHidden(Catalog::Examples::All,true)); page->refreshInventory(); QVERIFY(listed(list).isEmpty()); QVERIFY(!fav->isEnabled()&&!next->isEnabled());
    }
    void accessoryScenarios_data() {
        QTest::addColumn<int>("scenario"); int i=0;
        for(auto label:{"bag-hat-jewelry","only-bag","live-personal-necklace","hide-examples","empty","swap-keeps-base","reopen-favorite"}) QTest::newRow(label)<<++i;
    }
    void accessoryScenarios() {
        QFETCH(int,scenario); const auto root=temp.filePath(QString("accessories-%1").arg(scenario)); Catalog c(root);
        QVERIFY(c.setExamplesHidden(Catalog::Examples::All,true));
        auto make=[&](QString name,QString category){QString sub; if(category=="包袋")sub="托特包"; else if(category=="配饰")sub=name.contains("帽")?"帽子":"首饰"; return add(c,name,category,"四季","适中","棉",{"日常","简约"},sub);};
        const auto top=make("蓝衬衫","上衣"), pants=make("蓝长裤","下装"); QVERIFY(!top.isEmpty()&&!pants.isEmpty());
        QString bag,cap,neck;
        if(scenario!=5) bag=make("棉托特包","包袋");
        if(scenario==1 || scenario==7) {cap=make("棉帽","配饰"); neck=make("银项链","配饰");}
        if(scenario==6) QVERIFY(!make("蓝肩包","包袋").isEmpty());
        if(scenario==4 || scenario==7) QVERIFY(c.setExamplesHidden(Catalog::Examples::Accessories,false));
        auto page=std::make_unique<TodayPage>(c);
        auto cards=[&]{return page->findChildren<QFrame*>("todayAccessoryCard");};
        auto card=[&](QString id)->QFrame*{for(auto* f:cards())if(f->property("garmentId").toString()==id)return f;return nullptr;};
        auto ids=[&]{return listed(page->findChild<QListWidget*>("todayPieceList"));}; const auto base=ids(); QCOMPARE(base,(QStringList{top,pants}));
        if(scenario==1){QCOMPARE(cards().size(),3); QVERIFY(card(bag)&&card(cap)&&card(neck));}
        if(scenario==2){QCOMPARE(cards().size(),1); QVERIFY(card(bag));}
        if(scenario==3){neck=make("个人项链","配饰"); page->refreshInventory(); QVERIFY(card(neck)); QCOMPARE(ids(),base);}
        if(scenario==4){QStringList examples; for(auto* f:cards()){auto id=f->property("garmentId").toString();if(!c.isPersonal(id))examples<<id;} QVERIFY(!examples.isEmpty()); QVERIFY(c.setExamplesHidden(Catalog::Examples::Accessories,true)); page->refreshInventory(); for(const auto& id:examples) QVERIFY(!card(id)&&!c.find(id)); QVERIFY(card(bag));}
        if(scenario==5){QVERIFY(cards().isEmpty()); QVERIFY(page->findChild<QLabel*>("todayAccessoryEmpty")->text().contains("暂无可用配饰"));}
        if(scenario==6){auto* tile=cards().value(0); QVERIFY(tile); const auto old=tile->property("garmentId").toString(); tile->findChild<QPushButton*>("todayAccessoryToggle")->click(); tile=card(old); QVERIFY(tile); tile->findChild<QPushButton*>("todayAccessoryReplace")->click(); const auto fresh=cards().first()->property("garmentId").toString(); QVERIFY(old!=fresh&&c.find(fresh)); QCOMPARE(ids(),base+QStringList{fresh});}
        if(scenario==7){QString example; for(auto* f:cards()){const auto id=f->property("garmentId").toString();if(!c.isPersonal(id)){example=id;break;}} QVERIFY(!example.isEmpty()); QStringList saved=base; for(const auto& id:{neck,bag,example}){QVERIFY(card(id)); card(id)->findChild<QPushButton*>("todayAccessoryToggle")->click();saved<<id;} QCOMPARE(ids(),saved); page->findChild<QPushButton*>("todayFavoriteOutfit")->click(); page.reset(); Catalog reopened(root); page=std::make_unique<TodayPage>(reopened);
            auto restore=[&]{page->findChild<QPushButton*>("todayRestoreFavorite")->click(); auto* list=page->findChild<QListWidget*>("todayFavoriteList"); QVERIFY(list); int row=-1;for(int j=0;j<list->count();++j) if(list->item(j)->data(Qt::UserRole).toStringList()==saved)row=j; QVERIFY(row>=0);list->setCurrentRow(row);page->findChild<QPushButton*>("todayApplyFavorite")->click(); QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);};
            restore(); QCOMPARE(ids(),saved); QVERIFY(reopened.setExamplesHidden(Catalog::Examples::Accessories,true)); page->refreshInventory(); restore(); QCOMPARE(ids(),base+(QStringList{neck,bag})); QVERIFY(!card(example)); page.reset();}
    }
    void cleanupTestCase(){ if(!reportReady)return; QSaveFile file(output.filePath("evidence.json")); QVERIFY(file.open(QIODevice::WriteOnly)); const auto bytes=QJsonDocument(evidence).toJson(); QCOMPARE(file.write(bytes),qint64(bytes.size())); QVERIFY(file.commit()); }
};
QTEST_MAIN(TodayDynamic)
#include "today_dynamic.moc"
