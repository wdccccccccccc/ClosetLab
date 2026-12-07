#include "data/Weather.h"
#include "pages/TodayPage.h"
#include <QLabel>
#include <QListWidget>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QInputDialog>
#include <QTimer>
#include <QPushButton>
#include <QtTest>
#include <QTemporaryDir>
#include <QNetworkProxy>
#include <QSettings>
#include <QTcpServer>
#include <limits>

class TodayRound2 : public QObject {
    Q_OBJECT
    QTemporaryDir settingsDir_;
private slots:
    void initTestCase(){QVERIFY(settingsDir_.isValid()); QSettings::setDefaultFormat(QSettings::IniFormat); QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,settingsDir_.path());}
    void invalidConditions() {
        WeatherService service;
        QVERIFY(!service.current.valid);
        QVERIFY(!WeatherService::decode("{}").valid);
        QVERIFY(!WeatherService::decode(R"({"current":{"time":"bad","temperature_2m":4,"apparent_temperature":4,"precipitation":0,"weather_code":0}})").valid);
        const auto real=WeatherService::decode(R"({"current":{"time":"2026-05-01T12:00","temperature_2m":20,"apparent_temperature":21,"precipitation":0,"weather_code":63}})");
        QVERIFY(real.valid); QVERIFY(real.wet()); QCOMPARE(real.observed.timeSpec(),Qt::UTC);
        QVERIFY(!real.windSpeed && !real.dailyMin && !real.dailyMax && !real.rainProbability); QVERIFY(real.description().contains("风速 未提供"));
        const auto mixed=WeatherService::decode(R"({"timezone":"Asia/Shanghai","utc_offset_seconds":28800,"current":{"time":"2026-05-01T00:15","temperature_2m":19,"apparent_temperature":20,"precipitation":0,"weather_code":0,"wind_speed_10m":0},"daily":{"time":["2026-04-30","2026-05-01"],"temperature_2m_min":[12,0],"temperature_2m_max":[20,null],"precipitation_probability_max":[85]}})");
        QVERIFY(mixed.valid && mixed.dailyMin && mixed.windSpeed); QCOMPARE(*mixed.dailyMin,0.0); QCOMPARE(*mixed.windSpeed,0.0); QVERIFY(!mixed.dailyMax && !mixed.rainProbability); QCOMPARE(mixed.observed.toUTC().date(),QDate(2026,4,30));
        QVERIFY(service.manual(31,false)); QVERIFY(!service.manual(std::numeric_limits<double>::quiet_NaN(),true)); QVERIFY(!service.manual(100,true));
        QCOMPARE(service.current.temperature,31.0); QVERIFY(!service.current.wet()); QVERIFY(service.current.description().contains("非实况"));
        service.request(91,0,"无效"); QVERIFY(!service.current.valid); QVERIFY(service.current.source.contains("无效"));
        QVERIFY(service.manual(10,true)); QVERIFY(service.current.wet());
    }
    void entryAndRefresh() {
        QTemporaryDir dir; Catalog catalog(dir.path()); catalog.outfits.clear();
        Garment demo; demo.id="demo"; demo.name="示例"; demo.category="上衣"; catalog.garments<<demo;
        Outfit example; example.name="编辑示例"; example.items={demo.id}; catalog.outfits<<example;
        Garment g; g.name="短袖"; g.category="上衣"; g.warmth="轻薄"; g.color="蓝"; QString id; QVERIFY(catalog.addGarment(g,{},&id));
        TodayPage today(catalog); auto* pieces=today.findChild<QListWidget*>("todayPieceList"); QVERIFY(pieces && pieces->count()==1); QCOMPARE(pieces->item(0)->data(Qt::UserRole).toString(),demo.id);
        QVERIFY(!today.findChild<QWidget*>("todayReferencePhoto")); auto* manual=today.findChild<QPushButton*>("todayManualWeather"); QVERIFY(manual);
        QTimer::singleShot(0,[]{auto* dialog=qobject_cast<QInputDialog*>(QApplication::activeModalWidget()); QVERIFY(dialog); dialog->setDoubleValue(30); dialog->accept(); QTimer::singleShot(0,[]{auto* d=qobject_cast<QInputDialog*>(QApplication::activeModalWidget()); QVERIFY(d); d->accept();});}); manual->click();
        QCOMPARE(pieces->count(),1); QCOMPARE(pieces->item(0)->data(Qt::UserRole).toString(),id); QVERIFY(today.findChild<QLabel*>("todayColorAnalysis")->text().contains("蓝"));
        catalog.outfits.clear(); TodayPage personal(catalog); auto* list=personal.findChild<QListWidget*>("todayPieceList"); QCOMPARE(list->count(),1); QCOMPARE(list->item(0)->data(Qt::UserRole).toString(),id);
    }
    void offlineFallback() {
        QTemporaryDir dir; QVERIFY(dir.isValid());
        QSettings::setDefaultFormat(QSettings::IniFormat); QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,dir.path());
        QSettings settings(QSettings::IniFormat,QSettings::UserScope,"ClosetLab","ClosetLab");
        settings.setValue("today/weather/1.0000,2.0000",QByteArray(R"({"current":{"time":"2020-05-01T12:00","temperature_2m":20,"apparent_temperature":21,"precipitation":0,"weather_code":0,"wind_speed_10m":30},"daily":{"time":["2020-05-01"],"temperature_2m_min":[10],"temperature_2m_max":[23],"precipitation_probability_max":[0]}})")); settings.sync();
        QTcpServer silentProxy; QVERIFY(silentProxy.listen(QHostAddress::LocalHost));
        auto previous=QNetworkProxy::applicationProxy(); QNetworkProxy::setApplicationProxy(QNetworkProxy(QNetworkProxy::HttpProxy,"127.0.0.1",silentProxy.serverPort()));
        WeatherService service; service.request(1,2,"缓存地点");
        QTRY_VERIFY_WITH_TIMEOUT(service.current.source.contains("缓存"),10000);
        QVERIFY(!service.current.valid); QVERIFY(service.current.source.contains("过期"));
        silentProxy.close(); const QString key="today/weather/1.0000,2.0000"; QByteArray recent=settings.value(key).toByteArray(); const auto now=QDateTime::currentDateTimeUtc(); recent.replace("2020-05-01T12:00",now.toString("yyyy-MM-ddTHH:mm").toUtf8()); recent.replace("2020-05-01",now.date().toString(Qt::ISODate).toUtf8()); settings.setValue(key,recent); settings.sync(); service.request(1,2,"新鲜缓存");
        QTRY_VERIFY_WITH_TIMEOUT(service.current.valid,10000); QVERIFY(service.current.source.contains("非实时")); QVERIFY(service.current.windSpeed && *service.current.windSpeed==30);
        service.request(2,1,"另一地点");
        QTRY_VERIFY_WITH_TIMEOUT(service.current.source.contains("无该地点缓存"),10000); QVERIFY(!service.current.valid);
        service.request(1,2,"被取消"); QVERIFY(service.manual(30,false)); QCoreApplication::processEvents(); QVERIFY(service.current.source.contains("用户输入")); QCOMPARE(service.current.temperature,30.0);
        QNetworkProxy::setApplicationProxy(previous);
    }
    void weatherCardScenarios() {
        QTemporaryDir dir; Catalog catalog(dir.path()); TodayPage today(catalog); today.resize(880,720); today.show();
        auto* card=today.findChild<QFrame*>("todayWeatherCard"); auto* service=today.findChild<WeatherService*>(); QVERIFY(card && service);
        auto* advice=card->findChild<QLabel*>("todayWeatherAdvice"); auto* temp=card->findChild<QLabel*>("todayTemperature"); auto* source=card->findChild<QLabel*>("todayWeatherSource"); QVERIFY(advice && temp && source);
        auto capture=[&](QString name){QCoreApplication::processEvents(); const auto shot=card->grab(); QVERIFY(!shot.isNull()); const QString folder=qEnvironmentVariable("CLOSETLAB_WEATHER_SHOTS"); if (!folder.isEmpty()){QDir out(folder); QVERIFY(out.mkpath(".")); QVERIFY(shot.save(out.filePath("weather-"+name+".png")));}};
        Weather w; w.valid=true; w.place="杭州"; w.source="Open-Meteo"; w.code=0; w.temperature=31; w.feels=33; w.dailyMax=34; w.dailyMin=26; w.windSpeed=8; w.rainProbability=5;
        auto set=[&]{service->current=w; emit service->changed();}; set(); QVERIFY(advice->text().contains("轻薄")); QVERIFY(!advice->text().contains("外套")); QCOMPARE(temp->text(),QString("31°C")); capture("sunny");
        w.feels=8; w.temperature=7; w.dailyMax=9; w.dailyMin=2; w.code=3; set(); QVERIFY(advice->text().contains("三层")); QVERIFY(!advice->text().contains("轻薄")); capture("cold");
        w.feels=19; w.temperature=18; w.code=63; w.dailyMax=21; w.dailyMin=16; w.rainProbability=80; w.windSpeed=25; w.source="Open-Meteo 缓存（两小时内，非实时）"; set(); QVERIFY(advice->text().contains("防水") && advice->text().contains("防风")); QVERIFY(source->text().contains("非实时")); capture("rain-cache");
        w={}; w.place="杭州"; w.source="请求失败，无该地点缓存，可手动设置"; set(); QCOMPARE(temp->text(),QString("—")); QVERIFY(advice->text().contains("暂不按天气")); capture("offline");
        QVERIFY(service->manual(25,false)); QVERIFY(advice->text().contains("轻薄")); QVERIFY(source->text().contains("非实况")); capture("manual");
    }
    void refuseUnsupportedLayers() {
        QTemporaryDir dir; Catalog wardrobe(dir.path()); Garment g; g.name="无属性外套"; g.category="外套"; g.styleTags={"通勤","简约"}; QString id; QVERIFY(wardrobe.addGarment(g,{},&id));
        WeatherService service; service.manual(5,true); service.current.windSpeed=30;
        const auto rejected=todayPersonalOutfit(wardrobe,service.current,"通勤","简约",7); QVERIFY(!rejected.items.contains(id)); QVERIFY(rejected.reason.contains("依据不足")); QVERIFY(rejected.reason.contains("外套"));
    }
    void weatherChangesItems() {
        QTemporaryDir dir; QVERIFY(dir.isValid()); Catalog catalog(dir.path()); WeatherService service;
        Garment demo; demo.id="example-only"; demo.name="示例雨衣"; demo.category="外套"; demo.styleTags={"防水"}; catalog.garments.append(demo);
        auto choose=[&]{return todayPersonalOutfit(catalog,service.current,"通勤","简约");};
        QVERIFY(choose().items.isEmpty()); QVERIFY(choose().reason.contains("缺少：上衣、下装、鞋履"));
        auto add=[&](QString name,QString cat,QString season,QString fabric,QStringList tags={}) {Garment g;g.name=name;g.category=cat;g.season=season;g.material=fabric;g.styleTags=tags;g.color="蓝";QString id;catalog.addGarment(g,{},&id);return id;};
        const auto linen=add("短袖","上衣","夏","亚麻"), wool=add("毛衣","上衣","冬","羊毛"), trousers=add("裤子","下装","四季","棉"), shoes=add("通勤鞋","鞋履","四季","皮革",{"通勤","简约"}), boots=add("雨靴","鞋履","四季","橡胶",{"防水"}), coat=add("外套","外套","冬","抓绒");
        const auto shell=add("防风外套","外套","春秋","尼龙",{"防风"}), base=add("打底衫","上衣","四季","棉"), raincoat=add("雨衣","外套","四季","防水面料");
        Garment spare; spare.name="轻便外套"; spare.category="外套"; spare.warmth="轻薄"; QString carry; QVERIFY(catalog.addGarment(spare,{},&carry));
        const auto regular=add("春秋上衣","上衣","春秋","棉"), unknown=add("未记录面料的外套","外套","","",{"通勤","简约"});
        for (const auto& id : {linen,wool,trousers,shoes,boots,coat,shell,base,raincoat,carry,regular,unknown}) QVERIFY(!id.isEmpty());
        service.manual(32,false); const auto hot=choose(); QVERIFY(hot.items.contains(linen)); QVERIFY(hot.items.contains(shoes)); QVERIFY(!hot.items.contains(coat)); QCOMPARE(hot.items,choose().items); QVERIFY(hot.reason.contains("材质：亚麻"));
        service.manual(20,false); QVERIFY(choose().items.contains(regular)); QVERIFY(!choose().items.contains(coat)); service.current.windSpeed=26; QVERIFY(choose().items.contains(shell)); QVERIFY(!choose().items.contains(unknown)); QVERIFY(choose().reason.contains("风速"));
        service.current.windSpeed.reset(); service.current.dailyMin=9; QVERIFY(!choose().items.contains(coat)); service.current.dailyMax=22; QVERIFY(choose().items.contains(carry)); QVERIFY(choose().reason.contains("温差"));
        service.manual(20,false); service.current.rainProbability=75; QVERIFY(!service.current.wet()); QVERIFY(choose().items.contains(boots));
        service.manual(6,false); const auto cold=choose(); QVERIFY(cold.items.contains(wool)); QVERIFY(cold.items.contains(base)); QVERIFY(cold.reason.contains("三层")); QVERIFY(cold.items.contains(coat)); QVERIFY(!cold.reason.contains("防水"));
        service.manual(20,true); const auto rain=choose(); QVERIFY(rain.items.contains(boots)); QVERIFY(rain.items.contains(raincoat)); QVERIFY(!rain.items.contains(shoes)); QVERIFY(rain.reason.contains("防水标签")); QVERIFY(!rain.items.contains(demo.id));
    }
};
QTEST_MAIN(TodayRound2)
#include "today_round2.moc"
