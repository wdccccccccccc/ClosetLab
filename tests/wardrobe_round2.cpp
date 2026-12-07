#include "pages/WardrobePage.h"
#include <QAction>
#include <QComboBox>
#include <QFile>
#include <QFrame>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLineEdit>
#include <QMap>
#include <QMenu>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTest>
#include <QToolButton>
#include <QUuid>

namespace {
QSet<QString> cards(WardrobePage& page) {
    QSet<QString> result;
    for (auto* card : page.findChildren<QFrame*>("card")) result.insert(card->property("garmentId").toString());
    return result;
}
void verifyPages(WardrobePage& page, const QSet<QString>& expected) {
    auto* prev=page.findChild<QPushButton*>("wardrobePrevious");
    auto* next=page.findChild<QPushButton*>("wardrobeNext");
    auto* size=page.findChild<QComboBox*>("wardrobePageSize");
    QVERIFY(prev && next && size && !prev->isEnabled());
    const int perPage=size->currentData().toInt(); QVERIFY(perPage>0);
    QSet<QString> seen;
    do {
        const auto frames=page.findChildren<QFrame*>("card");
        QCOMPARE(frames.size(),qMin(qsizetype(perPage),expected.size()-seen.size()));
        for (auto* frame : frames) {
            const auto id=frame->property("garmentId").toString();
            QVERIFY2(expected.contains(id) && !seen.contains(id),qPrintable(id)); seen.insert(id);
        }
        QCOMPARE(next->isEnabled(),seen.size()<expected.size());
        if (!next->isEnabled()) break;
        QTest::mouseClick(next,Qt::LeftButton);
    } while (true);
    QCOMPARE(seen,expected);
}
QAction* option(WardrobePage& page,const char* box,const QString& value) {
    auto* button=page.findChild<QToolButton*>(box);
    if (button) for (auto* a : button->menu()->actions()) if (a->text()==value) return a;
    return nullptr;
}
}
class WardrobeRound2 : public QObject {
    Q_OBJECT
private slots:
    void realBrands() {
        QTemporaryDir tmp; QVERIFY(tmp.isValid()); Catalog catalog(tmp.path());
        QFile manifest(QCoreApplication::applicationDirPath()+"/resources/catalog/catalog.json");
        QVERIFY(manifest.open(QIODevice::ReadOnly));
        const auto rows=QJsonDocument::fromJson(manifest.readAll()).object()["garments"].toArray();
        QVERIFY(!rows.isEmpty()); QCOMPARE(rows.size(),catalog.garments.size());
        QMap<QString,int> snapshot;
        for (const auto& row : rows) ++snapshot[row.toObject()["brand"].toString().simplified().toCaseFolded()];
        QMap<QString,QSet<QString>> expected;
        for (const auto& g : catalog.garments) {
            QVERIFY(!catalog.isPersonal(g.id)); QVERIFY2(QFile::exists(catalog.imagePath(g)),qPrintable(g.id));
            expected[g.brand.simplified().toCaseFolded()].insert(g.id);
        }
        QCOMPARE(expected.keys(),snapshot.keys());
        WardrobePage page(catalog); page.resize(1100,720); page.show();
        auto* brand=page.findChild<QComboBox*>("wardrobeBrand"); auto* size=page.findChild<QComboBox*>("wardrobePageSize");
        auto* next=page.findChild<QPushButton*>("wardrobeNext"); auto* prev=page.findChild<QPushButton*>("wardrobePrevious");
        QVERIFY(brand && size && next && prev); size->setCurrentIndex(size->findData(12));
        QCOMPARE(brand->count(),int(expected.size()+1));
        for (int i=1;i<brand->count();++i) {
            brand->setCurrentIndex(i); const auto key=brand->currentData().toString();
            QCOMPARE(expected.value(key).size(),snapshot.value(key));
            QVERIFY(brand->currentText().endsWith(QString("(%1)").arg(snapshot.value(key))));
            verifyPages(page,expected.value(key));
        }
        auto* clear=page.findChild<QPushButton*>("wardrobeClear"); QVERIFY(clear); QTest::mouseClick(clear,Qt::LeftButton);
        QCOMPARE(brand->currentIndex(),0);
        QSet<QString> all; for (const auto& row : rows) all.insert(row.toObject()["id"].toString());
        QCOMPARE(all.size(),rows.size()); verifyPages(page,all);
    }
    void combinedAndLegacy() {
        QTemporaryDir tmp; QVERIFY(tmp.isValid()); const auto legacy=QUuid::createUuid().toString(QUuid::WithoutBraces);
        QFile file(QDir(tmp.path()).filePath("wardrobe.json")); QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(QJsonDocument(QJsonArray{QJsonObject{{"id",legacy},{"name","组合旧项"},{"category","上衣"},{"season","冬"},{"material","羊毛"},{"styleTags","古典"},{"brand","  diOR  "}}}).toJson()); file.close();
        Catalog seed(tmp.path()); QVERIFY(seed.isPersonal(legacy)); QString a,b;
        Garment g; g.name="组合甲"; g.category="上衣"; g.brand="Dior"; g.season="春、夏"; g.material="棉,麻"; g.styleTags={"通勤","简约"};
        QVERIFY(seed.addGarment(g,{},&a)); QVERIFY(seed.isPersonal(a));
        g.name="组合乙"; g.season="秋"; g.material="麻"; g.styleTags={"通勤"}; QVERIFY(seed.addGarment(g,{},&b));
        g.name="无季节样本"; g.brand.clear(); g.season.clear(); QString noSeason; QVERIFY(seed.addGarment(g,{},&noSeason));
        Catalog catalog(tmp.path()); QVERIFY(catalog.isPersonal(a) && catalog.isPersonal(b)); QVERIFY(!catalog.isPersonal("unknown"));
        WardrobePage page(catalog); page.show();
        auto* search=page.findChild<QLineEdit*>("wardrobeSearch"); auto* sort=page.findChild<QComboBox*>("wardrobeSort");
        auto* brand=page.findChild<QComboBox*>("wardrobeBrand"); auto* clear=page.findChild<QPushButton*>("wardrobeClear");
        QVERIFY(search && sort && brand && clear); brand->setCurrentIndex(brand->findData("dior"));
        int diorCount=0; for (const auto& garment : catalog.garments) if (garment.brand.simplified().toCaseFolded()=="dior") ++diorCount;
        QVERIFY(brand->currentText().endsWith(QString("(%1)").arg(diorCount)));
        search->setText("组合 上衣"); sort->setCurrentIndex(1); QCOMPARE(cards(page),(QSet<QString>{a,b,legacy}));
        auto toggle=[&](const char* group,const QString& text){auto* action=option(page,group,text); QVERIFY2(action,qPrintable(text)); action->trigger();};
        toggle("wardrobeSeason","春"); QCOMPARE(cards(page),(QSet<QString>{a}));
        toggle("wardrobeSeason","秋"); QCOMPARE(cards(page),(QSet<QString>{a,b}));
        toggle("wardrobeMaterial","棉"); QCOMPARE(cards(page),(QSet<QString>{a}));
        toggle("wardrobeMaterial","麻"); QCOMPARE(cards(page),(QSet<QString>{a,b}));
        toggle("wardrobeStyle","简约"); QCOMPARE(cards(page),(QSet<QString>{a}));
        toggle("wardrobeStyle","通勤"); QCOMPARE(cards(page),(QSet<QString>{a,b}));
        QTest::mouseClick(clear,Qt::LeftButton); QVERIFY(search->text().isEmpty()); QCOMPARE(sort->currentIndex(),0); QCOMPARE(brand->currentIndex(),0);
        QSet<QString> all, unset;
        for (const auto& garment : catalog.garments) {
            all.insert(garment.id); if (Catalog::values(garment.season).isEmpty()) unset.insert(garment.id);
        }
        verifyPages(page,all);
        QVERIFY(unset.contains(noSeason)); toggle("wardrobeSeason","未设置"); verifyPages(page,unset);
        page.showGarment(legacy); QCOMPARE(cards(page),(QSet<QString>{legacy}));
    }
};
QTEST_MAIN(WardrobeRound2)
#include "wardrobe_round2.moc"
