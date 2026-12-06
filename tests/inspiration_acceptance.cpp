#include "MainWindow.h"
#include "data/Catalog.h"
#include "data/LookCatalog.h"
#include <QtTest>
#include <QApplication>
#include <QAbstractButton>
#include <QButtonGroup>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDialog>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QPainter>
#include <QProcess>
#include <QRegularExpression>
#include <QScrollArea>
#include <QSettings>
#include <QStackedWidget>
#include <QTemporaryDir>
#include <QTextEdit>
#include <QTimer>

namespace {
struct Theme { QString id, title, style, season, scene; QColor color; };
const QList<Theme> themes{
    {"commute", "通勤", "简约", "春季", "办公", QColor("#72959e")},
    {"casual", "休闲", "简约", "夏季", "周末", QColor("#b58f64")},
    {"layers", "秋冬叠穿", "层次", "冬季", "办公", QColor("#8b778e")},
    {"accents", "丰富配饰", "装饰", "春季", "周末", QColor("#af735e")},
    {"missing", "缺图测试", "装饰", "秋季", "展览", QColor("#81705d")},
    {"retired", "下架测试", "简约", "秋季", "展览", QColor("#857568")}
};
QString outputDir, childMode, childRoot;
void settingsRoot(const QString& path) {
    QSettings::setDefaultFormat(QSettings::IniFormat);
    for (auto scope : {QSettings::UserScope, QSettings::SystemScope})
        QSettings::setPath(QSettings::IniFormat, scope, path);
}

bool fixture(const QString& path, bool withdraw = false) {
    QDir root(path);
    if (!root.mkpath("images")) return false;
    QJsonArray looks;
    for (const auto& t : themes) {
        const QString image = "images/" + t.id + ".png";
        QString hash(64, '0');
        if (t.id != "missing") {
            QImage sheet(600,800,QImage::Format_RGB32);
            sheet.fill(t.color);
            QPainter p(&sheet);
            for (int i=0;i<4;++i) p.fillRect(40+i*130,150,130,400,t.color.lighter(65+i*30));
            p.fillRect(0,585,600,180,Qt::white);
            p.setFont(QFont("Sans Serif",23,QFont::Bold));
            p.drawText(QRect(0,590,600,170), Qt::AlignCenter,
                       t.title + "\n测试色卡 · 非正式照片\nTEST SWATCH / NOT A PHOTO");
            p.end();
            if (!sheet.save(root.filePath(image),"PNG")) return false;
            QFile f(root.filePath(image));
            if (!f.open(QIODevice::ReadOnly)) return false;
            hash = QString::fromLatin1(QCryptographicHash::hash(f.readAll(),QCryptographicHash::Sha256).toHex());
        }
        QJsonArray items;
        const QStringList names = t.id == "accents" ? QStringList{"测试衬衫","测试围巾","测试腰带","测试手链"} :
            t.id == "layers" ? QStringList{"测试衬衫","测试外套","测试针织衫"} : QStringList{"测试衬衫","测试直筒裤"};
        for (int i=0;i<names.size();++i)
            items.append(QJsonObject{{"id",t.id+"-"+QString::number(i)}, {"name",names[i]},
                {"category",i==0 || t.id=="layers" ? "上装" : t.id=="accents" ? "配饰" : "下装"},
                {"subcategory",names[i].mid(2)}, {"color","岩灰"}, {"material","棉麻"},
                {"role",i ? "可选" : "必需"}, {"wearing","测试穿法"}});
        QJsonObject rights{{"status","test"},{"web","deny"},{"online","deny"},{"cache","allow"},
            {"display","allow"},{"process","allow"},{"distribute","allow"},{"evidence","generated-test-swatch"},
            {"territory","全球"},{"expires","perpetual"},{"portraitEvidence","no-person"}};
        looks.append(QJsonObject{{"id",t.id},{"title",t.title},{"image",image},{"sha256",hash},
            {"description","测试说明："+t.title},{"wearing","测试整套穿法："+t.title},
            {"photographer","测试绘图员"},{"publisher","测试出版方"},{"source","https://example.invalid/"+t.id},
            {"attribution","专用验收色卡"},{"styles",QJsonArray{t.style}},{"seasons",QJsonArray{t.season}},
            {"scenes",QJsonArray{t.scene}},{"items",items},{"rights",rights},
            {"review",t.id=="retired" || (withdraw && t.id=="commute") ? "withdrawn" : "test"}});
    }
    QFile f(root.filePath("manifest.json"));
    const auto json = QJsonDocument(QJsonObject{{"schemaVersion",1},{"looks",looks}}).toJson();
    return f.open(QIODevice::WriteOnly|QIODevice::Truncate) && f.write(json)==json.size() && f.flush();
}

QWidget* visible(QWidget* page,const QString& name) {
    for (auto* w : page->findChildren<QWidget*>(name)) if (w->isVisible()) return w;
    return nullptr;
}
bool click(QWidget* page,const QString& name) {
    auto* w=visible(page,name);
    if (!w || !w->isEnabled()) return false;
    for (auto* parent=w->parentWidget();parent;parent=parent->parentWidget())
        if (auto* area=qobject_cast<QScrollArea*>(parent)) area->ensureWidgetVisible(w);
    QTest::mouseClick(w,Qt::LeftButton);
    QCoreApplication::processEvents();
    return true;
}
QString text(QWidget* page) {
    QStringList result;
    for (auto* w : page->findChildren<QLabel*>()) if (w->isVisible()) result << w->text();
    for (auto* w : page->findChildren<QTextEdit*>()) if (w->isVisible()) result << w->toPlainText();
    for (auto* w : page->findChildren<QAbstractButton*>()) if (w->isVisible()) result << w->text();
    return result.join('\n');
}
QStackedWidget* stack(MainWindow& w) {
    return w.centralWidget()->findChild<QStackedWidget*>(QString(),Qt::FindDirectChildrenOnly);
}
QWidget* navigate(MainWindow& w,int index) {
    auto* pages=stack(w);
    auto* rail=w.findChild<QWidget*>("rail");
    auto* group=rail ? rail->findChild<QButtonGroup*>() : nullptr;
    if (!pages || !group || !group->button(index)) return nullptr;
    QTest::mouseClick(group->button(index),Qt::LeftButton);
    QCoreApplication::processEvents();
    return pages->currentIndex()==index ? pages->currentWidget() : nullptr;
}
bool capture(QWidget& w,const QString& file) {
    QCoreApplication::processEvents();
    auto image=w.grab();
    return !image.isNull() && image.save(QDir(outputDir).filePath(file+".png"));
}
QStringList cards(QWidget* page) {
    QStringList result;
    for (const auto& t : themes) if (visible(page,"inspirationCard_"+t.id)) result << t.id;
    return result;
}
bool choose(QWidget* page,const QString& name,const QString& value) {
    auto* combo=qobject_cast<QComboBox*>(visible(page,name));
    if (!combo) return false;
    int i=combo->findText(value);
    if (i<0) return false;
    combo->setFocus();
    QTest::keyClick(combo,Qt::Key_Home);
    for (int j=0;j<i;++j) QTest::keyClick(combo,Qt::Key_Down);
    QCoreApplication::processEvents();
    return combo->currentText()==value;
}
}

class InspirationAcceptance : public QObject {
    Q_OBJECT
    QTemporaryDir tmp;
    QString root() const { return tmp.filePath("looks"); }
    void child(const QString& mode) {
        QProcess p;
        p.setProcessChannelMode(QProcess::MergedChannels);
        p.start(QCoreApplication::applicationFilePath(),{outputDir,"--child",mode,tmp.path()});
        QVERIFY2(p.waitForStarted(),qPrintable(p.errorString()));
        QVERIFY2(p.waitForFinished(30000),qPrintable(p.errorString()));
        QCOMPARE(p.exitStatus(),QProcess::NormalExit);
        QVERIFY2(p.exitCode()==0,p.readAll().constData());
    }
private slots:
    void initTestCase() {
        QVERIFY(tmp.isValid());
        settingsRoot(QDir(childMode.isEmpty()?tmp.path():childRoot).filePath("settings"));
        if (childMode.isEmpty()) QVERIFY(fixture(root()));
    }
    void browse() {
        Catalog c(tmp.filePath("wardrobe")); c.garments.clear(); c.outfits.clear();
        MainWindow w(c,root(),true); w.show();
        auto* page=navigate(w,5); QVERIFY(page);
        QVERIFY(click(page,"inspirationDiscover"));
        QCOMPARE(cards(page),QStringList({"commute","casual","layers","accents","missing"}));
        QVERIFY(capture(w,"01-discovery"));
        QVERIFY(choose(page,"inspirationStyle","简约"));
        QCOMPARE(cards(page),QStringList({"commute","casual"}));
        QVERIFY(choose(page,"inspirationSeason","春季"));
        QCOMPARE(cards(page),QStringList{"commute"});
        QVERIFY(choose(page,"inspirationScene","周末"));
        QVERIFY(cards(page).isEmpty()); QVERIFY(capture(w,"02-no-results"));
        QVERIFY(click(page,"inspirationClear")); QCOMPARE(cards(page).size(),5);
        QVERIFY(choose(page,"inspirationScene","办公"));
        QCOMPARE(cards(page),QStringList({"commute","layers"}));
        QVERIFY(click(page,"inspirationClear"));
        QVERIFY(click(page,"inspirationCard_commute"));
        auto* title=qobject_cast<QLabel*>(visible(page,"inspirationDetailTitle"));
        QVERIFY(title); QVERIFY(title->text().contains("通勤"));
        const auto detail=text(page);
        for (const auto& label:QStringList{"测试说明：通勤","测试整套穿法：通勤","测试衬衫","测试直筒裤",
            "棉麻","岩灰","必需","可选","简约","春季","办公","测试穿法","测试绘图员","测试出版方","https://example.invalid/commute","专用验收色卡"})
            QVERIFY2(detail.contains(label),qPrintable("详情缺少："+label));
        QVERIFY(capture(w,"03-detail"));
        bool enlarged=false;
        QTimer::singleShot(100,&w,[&]{
            for (auto* widget:QApplication::topLevelWidgets()) {
                auto* dialog=qobject_cast<QDialog*>(widget);
                if (!dialog || !dialog->isVisible()) continue;
                const QImage frame=dialog->grab().toImage();
                int swatchSamples=0;
                for(int y=0;y<frame.height();y+=8) for(int x=0;x<frame.width();x+=8)
                    if(frame.pixelColor(x,y)==themes.front().color) ++swatchSamples;
                enlarged=swatchSamples>100 && capture(*dialog,"04-enlarged");
                dialog->reject();
            }
        });
        QVERIFY(click(page,"inspirationEnlarge")); QTRY_VERIFY(enlarged);
        QMetaMethod transfer;
        for(int i=0;i<page->metaObject()->methodCount();++i) {
            auto m=page->metaObject()->method(i);
            if(m.methodType()==QMetaMethod::Signal && m.parameterCount()==1 &&
               m.parameterMetaType(0)==QMetaType::fromType<LookTransfer>()) transfer=m;
        }
        QVERIFY(transfer.isValid()); QSignalSpy spy(page,transfer); QVERIFY(spy.isValid());
        auto* transferButton=qobject_cast<QAbstractButton*>(visible(page,"inspirationTransfer"));
        QVERIFY(transferButton); QCOMPARE(transferButton->text(),QStringLiteral("用我的衣服搭一套"));
        QVERIFY(click(page,"inspirationTransfer")); QCOMPARE(spy.size(),1);
        QVERIFY(capture(w,"03b-detail-metadata"));
        const auto payload=spy.takeFirst().front().value<LookTransfer>();
        QCOMPARE(payload.lookId,QString("commute")); QCOMPARE(payload.itemIds,QStringList({"commute-0","commute-1"}));
        QVERIFY(c.garments.isEmpty()); QVERIFY(c.outfits.isEmpty());
        QVERIFY(click(page,"inspirationDetailFav")); QVERIFY(click(page,"inspirationBack"));
        QVERIFY(click(page,"inspirationFavorites")); QCOMPARE(cards(page),QStringList{"commute"});
        QVERIFY(click(page,"inspirationFav_commute")); QVERIFY(cards(page).isEmpty());
        QVERIFY(click(page,"inspirationDiscover")); QVERIFY(click(page,"inspirationCard_missing"));
        QVERIFY(text(page).contains(QRegularExpression("图片不可用|图片缺失|图片暂缺|无法加载图片")));
        QVERIFY(capture(w,"05-missing"));
    }
    void production() {
        Catalog c(tmp.filePath("empty-wardrobe")); c.garments.clear(); c.outfits.clear();
        MainWindow w(c,root(),false); w.show(); QVERIFY(stack(w)); QCOMPARE(stack(w)->currentIndex(),0);
        for(int i=0;i<5;++i) QVERIFY(navigate(w,i));
        auto* page=navigate(w,5); QVERIFY(page);
        QVERIFY(cards(page).isEmpty()); QVERIFY(text(page).contains(QRegularExpression("待准备|筹备|暂无|尚无|待上架|尚未配置")));
        QVERIFY(capture(w,"06-production-empty"));
    }
    void persistence() {
        child("save"); if(QTest::currentTestFailed()) return;
        child("restart"); if(QTest::currentTestFailed()) return;
        QVERIFY(fixture(root(),true));
        child("withdraw"); if(QTest::currentTestFailed()) return;
        child("removed");
    }
    void childSession() {
        if(childMode.isEmpty()) QSKIP("仅在独立进程运行");
        Catalog c(QDir(childRoot).filePath("wardrobe")); c.garments.clear(); c.outfits.clear();
        MainWindow w(c,QDir(childRoot).filePath("looks"),true); w.show();
        auto* page=navigate(w,5); QVERIFY(page);
        if(childMode=="save") {
            QVERIFY(click(page,"inspirationFav_commute"));
            QVERIFY(!visible(page,"inspirationDetailTitle"));
        } else if(childMode=="withdraw" || childMode=="removed") QVERIFY(!visible(page,"inspirationCard_commute"));
        QVERIFY(click(page,"inspirationFavorites"));
        if(childMode=="removed") { QVERIFY(cards(page).isEmpty()); QVERIFY(!visible(page,"inspirationFav_commute")); return; }
        if(childMode=="withdraw") {
            QVERIFY(text(page).contains(QRegularExpression("下架|不可用|撤回")));
            QVERIFY(capture(w,"08-withdrawn"));
            QVERIFY(click(page,"inspirationFav_commute")); QVERIFY(!visible(page,"inspirationFav_commute"));
        } else {
            QCOMPARE(cards(page),QStringList{"commute"});
            if(childMode=="restart") QVERIFY(capture(w,"07-favorites-restart"));
        }
    }
};

int main(int argc,char** argv) {
    QApplication app(argc,argv);
    const auto args=app.arguments();
    if(args.size()!=2 && !(args.size()==5 && args[2]=="--child")) {
        qCritical("Usage: inspiration_acceptance <screenshot-directory>"); return 2;
    }
    outputDir=QDir(args[1]).absolutePath(); if(!QDir().mkpath(outputDir)) return 2;
    if(args.size()==5) { childMode=args[3]; childRoot=args[4]; }
    app.setOrganizationName("ClosetLabAcceptance"); app.setApplicationName("InspirationAcceptance");
    app.setStyle("Fusion"); QFile style(":/styles/main.qss");
    if(style.open(QIODevice::ReadOnly)) app.setStyleSheet(QString::fromUtf8(style.readAll()));
    qRegisterMetaType<LookTransfer>();
    InspirationAcceptance suite;
    QStringList tests{args.front()};
    if(childMode.isEmpty()) tests << "-o" << QDir(outputDir).filePath("qt-test.txt,txt") << "browse" << "production" << "persistence";
    else tests << "childSession";
    return QTest::qExec(&suite,tests);
}
#include "inspiration_acceptance.moc"
