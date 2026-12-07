#include "pages/WardrobePage.h"
#include "pages/TodayPage.h"
#include <QApplication>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QSettings>
#include <QSignalSpy>
#include <QDir>
#include <QFile>
#include <QFrame>
#include <QMenu>
#include <QMessageBox>
#include <QTimer>
#include <QPushButton>
#include <QTemporaryDir>
#include <QToolButton>
#include <QDebug>

#define CHECK(x) do { if (!(x)) { qCritical() << __LINE__ << #x; return 1; } } while(false)

int main(int argc,char** argv) {
    QApplication app(argc,argv); QTemporaryDir root; CHECK(root.isValid());
    Catalog c(root.path()); using E=Catalog::Examples;
    const int total=c.exampleCount(E::All), clothing=c.exampleCount(E::Clothing), accessory=c.exampleCount(E::Accessories);
    CHECK(total==c.garments.size() && total==clothing+accessory && clothing && accessory);
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,root.path());
    QSettings::setPath(QSettings::IniFormat,QSettings::SystemScope,root.path());
    WardrobePage baseline(c);
    auto* baselineFilter=baseline.findChild<QPushButton*>("wardrobeIncomplete"); CHECK(baselineFilter);
    QSet<QString> expectedMissing;
    for (const auto& item:c.garments) {
        const bool noWarmth=item.category=="包袋" || (item.category=="配饰" && item.subcategory!="围巾" && item.subcategory!="帽子" && item.subcategory!="手套");
        if (item.subcategory.isEmpty() || item.brand.isEmpty() || item.color.isEmpty() || item.season.isEmpty() || item.material.isEmpty() || item.styleTags.isEmpty() || (!noWarmth && item.warmth=="未知")) expectedMissing.insert(item.id);
    }
    baselineFilter->click();
    CHECK(baselineFilter->text()==QString("待完善 (%1)").arg(expectedMissing.size()));
    QSet<QString> found;
    do {
        for (auto* card:baseline.findChildren<QFrame*>("card")) found.insert(card->property("garmentId").toString());
        auto* next=baseline.findChild<QPushButton*>("wardrobeNext"); CHECK(next);
        if (!next->isEnabled()) break;
        next->click();
    } while(true);
    CHECK(found==expectedMissing);
    qInfo()<<"baseline examples/incomplete"<<total<<expectedMissing.size();
    const int outfits=c.outfits.size(); CHECK(outfits>0);
    int sub=0, brand=0, color=0, season=0, style=0, material=0, warmth=0;
    for(const auto& g:c.garments) { CHECK(g.source==Garment::Source::Example); sub+=g.subcategory.isEmpty(); brand+=g.brand.isEmpty(); color+=g.color.isEmpty(); season+=g.season.isEmpty(); style+=g.styleTags.isEmpty(); material+=g.material.isEmpty(); warmth+=g.warmth=="未知"; }
    qInfo()<<"examples/clothing/accessories"<<total<<clothing<<accessory<<"missing subcategory/brand/color/season/style/material/warmth"<<sub<<brand<<color<<season<<style<<material<<warmth;
    const QString example=c.garments.first().id; const Garment* stable=c.find(example);
    Garment g; g.category="上衣"; g.name="自录"; g.season="冬"; QString personal;
    QImage photo(90,30,QImage::Format_ARGB32); photo.fill(Qt::white); photo.setPixelColor(45,15,Qt::red);
    const auto path=root.filePath("white.png"); CHECK(photo.save(path));
    CHECK(c.addGarment(g,path,&personal)); CHECK(c.find(example)==stable);
    const auto frame=c.pixmap(*c.find(personal),{96,96}).toImage(); CHECK(frame.width()>frame.height()*2);
    CHECK(frame.pixelColor(0,0).alpha()==0 && frame.pixelColor(frame.width()/3,frame.height()/2)==QColor(Qt::white));
    auto edit=*c.find(personal); edit.season="春，秋、春"; edit.material="棉、麻"; edit.styleTags={"休闲","运动"}; edit.warmth="轻薄"; edit.source=Garment::Source::Example;
    CHECK(c.updateGarment(edit)); CHECK(c.isPersonal(personal)); CHECK(QFile::exists(root.filePath("wardrobe.json.bak")));
    Garment ex=*stable; ex.material="手动标注"; CHECK(c.updateGarment(ex)); CHECK(c.find(example)==stable);
    Catalog loaded(root.path()); CHECK(loaded.find(example)->material=="手动标注"); auto* p=loaded.find(personal);
    CHECK(p && p->source==Garment::Source::Personal && p->warmth=="轻薄" && p->season=="春、秋" && p->material=="棉、麻" && p->styleTags==edit.styleTags);
    WardrobePage page(loaded); auto toggle=[&](const char* group,const QString& value){auto* b=page.findChild<QToolButton*>(group); if(!b) return false; for(auto* a:b->menu()->actions()) if(a->data()==value && a->property("count").toInt()>0){a->trigger();return true;} return false;};
    CHECK(toggle("wardrobeSource","个人") && toggle("wardrobeSeason","秋") && toggle("wardrobeSeason","春") && toggle("wardrobeWarmth","轻薄"));
    const auto cards=page.findChildren<QFrame*>("card"); CHECK(cards.size()==1 && cards.first()->property("garmentId")==personal);
    auto* pending=page.findChild<QPushButton*>("wardrobeIncomplete"); CHECK(pending);
    pending->click(); CHECK(pending->text()=="待完善 (1)" && page.findChildren<QFrame*>("card").size()==1);
    TodayPage today(loaded); QObject::connect(&page,&WardrobePage::inventoryChanged,&today,&TodayPage::refreshInventory);
    for (auto* combo:today.findChildren<QComboBox*>()) if (combo->findText("通勤")>=0) combo->setCurrentText("通勤");
    auto* reason=today.findChild<QLabel*>("todayLookReason"); CHECK(reason); auto* pieces=today.findChild<QListWidget*>("todayPieceList"); CHECK(pieces);
    auto displayed=[&]{ QStringList ids; for(int i=0;i<pieces->count();++i) ids<<pieces->item(i)->data(Qt::UserRole).toString(); return ids; };
    const auto before=displayed(); CHECK(before.contains(personal));
    QSignalSpy changed(&page,&WardrobePage::inventoryChanged);
    auto* editButton=page.findChild<QPushButton*>("wardrobeEdit"); CHECK(editButton);
    QTimer::singleShot(0,[]{ auto* dlg=QApplication::activeModalWidget(); if (!dlg) return;
        dlg->findChild<QComboBox*>("garmentCategory")->setCurrentText("下装");
        dlg->findChild<QComboBox*>("garmentSubcategory")->setCurrentText("长裤");
        dlg->findChild<QLineEdit*>("garmentBrand")->setText("测试品牌");
        dlg->findChild<QLineEdit*>("garmentColor")->setText("蓝");
        dlg->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Save)->click(); });
    editButton->click(); const auto after=displayed(); CHECK(changed.count()==1 && after!=before && after.contains(personal));
    const auto refreshed=todayOutfits(loaded,Weather{},"通勤",{}); CHECK(!refreshed.isEmpty() && refreshed.first().items==after && reason->toolTip()==refreshed.first().reason);
    CHECK(loaded.find(personal)->category=="下装" && loaded.find(personal)->material=="棉、麻" && loaded.find(personal)->warmth=="轻薄");
    CHECK(pending->isChecked() && pending->text()=="待完善 (0)" && page.findChildren<QFrame*>("card").isEmpty());
    auto* clear=page.findChild<QPushButton*>("wardrobeClear"); CHECK(clear); clear->click();
    bool restoredCount=false; for(auto* label:page.findChildren<QLabel*>()) restoredCount|=label->text().contains(QString("%1 / %1 件").arg(loaded.garments.size()));
    CHECK(!pending->isChecked() && restoredCount);
    Garment jewelry=*loaded.find(personal); jewelry.category="配饰"; jewelry.subcategory="首饰"; jewelry.warmth="未知";
    CHECK(loaded.updateGarment(jewelry)); clear->click(); CHECK(toggle("wardrobeSource","个人"));
    CHECK(pending->text()=="待完善 (0)" && toggle("wardrobeWarmth","不适用") && page.findChildren<QFrame*>("card").size()==1);
    auto* management=page.findChild<QToolButton*>("wardrobeExamples"); CHECK(management);
    for(int i=0;i<3;++i) {
        bool correct=false; int expected=i==0?clothing:i==1?accessory:total;
        QTimer::singleShot(0,[&]{ if(auto* box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) { correct=box->text().contains(QString(" %1 件").arg(expected)); box->button(QMessageBox::Cancel)->click(); } });
        management->menu()->actions().at(i)->trigger(); CHECK(correct && loaded.exampleCount(E::All)==total);
    }
    CHECK(c.setExamplesHidden(E::Clothing,true)); CHECK(c.exampleCount(E::All)==accessory);
    for(const auto& o:c.outfits) for(const auto& id:o.items) CHECK(c.find(id));
    CHECK(c.setExamplesHidden(E::Accessories,true)); CHECK(c.garments.size()==1 && c.find(personal)==c.findArchived(personal));
    CHECK(!c.find(example) && stable==c.findArchived(example) && c.outfits.isEmpty());
    Catalog hidden(root.path()); CHECK(hidden.exampleCount(E::All,true)==total && hidden.garments.size()==1 && hidden.isPersonal(personal));
    CHECK(hidden.setExamplesHidden(E::All,false) && hidden.setExamplesHidden(E::All,false)); Catalog restored(root.path());
    CHECK(restored.garments.size()==total+1 && restored.outfits.size()==outfits && restored.find(example)->material=="手动标注");
    QSet<QString> ids; for(const auto& item:restored.garments) ids.insert(item.id); CHECK(ids.size()==restored.garments.size());
    QFile broken(root.filePath("wardrobe.json")); CHECK(broken.open(QIODevice::WriteOnly)); CHECK(broken.write("invalid")==7); broken.close();
    CHECK(!restored.updateGarment(edit)); CHECK(broken.open(QIODevice::ReadOnly)); CHECK(broken.readAll()=="invalid");
    return 0;
}
