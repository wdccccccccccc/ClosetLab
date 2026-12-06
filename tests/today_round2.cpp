#include "data/Weather.h"
#include "pages/TodayPage.h"
#include <QLabel>
#include <QListWidget>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QFile>
#include <QtTest>
#include <QTemporaryDir>
#include <QNetworkProxy>
#include <QSettings>
#include <QTcpServer>
#include <limits>

class TodayRound2 : public QObject {
    Q_OBJECT
private slots:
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
    void researchReference() {
        const auto path=QFINDTESTDATA("../.local-looks/research.json"); if(path.isEmpty()) QSKIP("未安装本地研究素材");
        QFile file(path); QVERIFY(file.open(QIODevice::ReadOnly)); const auto rows=QJsonDocument::fromJson(file.readAll()).array(); QVERIFY(!rows.isEmpty()); const auto row=rows.first().toObject();
        Look look; look.review="local-research"; look.rights.status="unverified"; look.title=row["title"].toString(); look.image=QFileInfo(path).dir().filePath(row["image"].toString()); look.source=row["file"].toString();
        QTemporaryDir dir; Catalog catalog(dir.path()); TodayPage today(catalog); today.setReference(look);
        auto* photo=today.findChild<QLabel*>("todayReferencePhoto"); QVERIFY(photo && !photo->isHidden() && !photo->pixmap().isNull());
        bool marked=false; for(auto* label:today.findChildren<QLabel*>()) if(label->text().contains("权利待核验") && label->text().contains("非个人穿搭") && !label->styleSheet().isEmpty()) marked=true;
        QVERIFY(marked); QCOMPARE(today.findChild<QListWidget*>("todayPieceList")->count(),0);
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
        QVERIFY(service.current.valid); QVERIFY(service.current.source.contains("陈旧"));
        const auto& cached=service.current; QVERIFY(cached.windSpeed && cached.dailyMax && cached.dailyMin && cached.rainProbability); QCOMPARE(*cached.windSpeed,30.0); QCOMPARE(*cached.dailyMax-*cached.dailyMin,13.0); QCOMPARE(*cached.rainProbability,0.0);
        silentProxy.close(); service.request(2,1,"另一地点");
        QTRY_VERIFY_WITH_TIMEOUT(service.current.source.contains("无该地点缓存"),10000); QVERIFY(!service.current.valid);
        service.request(1,2,"被取消"); QVERIFY(service.manual(30,false)); QCoreApplication::processEvents(); QVERIFY(service.current.source.contains("用户输入")); QCOMPARE(service.current.temperature,30.0);
        QNetworkProxy::setApplicationProxy(previous);
    }
    void weatherChangesItems() {
        QTemporaryDir dir; QVERIFY(dir.isValid()); Catalog catalog(dir.path()); WeatherService service;
        Garment demo; demo.id="example-only"; demo.name="示例雨衣"; demo.category="外套"; demo.styleTags={"防水"}; catalog.garments.append(demo);
        auto choose=[&]{return todayPersonalOutfit(catalog,service.current,"通勤","简约");};
        QVERIFY(choose().items.isEmpty()); QVERIFY(choose().reason.contains("缺少：上衣、下装、鞋履"));
        auto add=[&](QString name,QString cat,QString season,QString fabric,QStringList tags={}) {Garment g;g.name=name;g.category=cat;g.season=season;g.material=fabric;g.styleTags=tags;g.color="蓝";QString id;catalog.addGarment(g,{},&id);return id;};
        const auto linen=add("短袖","上衣","夏","亚麻"), wool=add("毛衣","上衣","冬","羊毛"), trousers=add("裤子","下装","四季","棉"), shoes=add("通勤鞋","鞋履","四季","皮革",{"通勤","简约"}), boots=add("雨靴","鞋履","四季","橡胶",{"防水"}), coat=add("外套","外套","冬","抓绒");
        for (const auto& id : {linen,wool,trousers,shoes,boots,coat}) QVERIFY(!id.isEmpty());
        service.manual(32,false); const auto hot=choose(); QVERIFY(hot.items.contains(linen)); QVERIFY(hot.items.contains(shoes)); QVERIFY(!hot.items.contains(coat)); QCOMPARE(hot.items,choose().items); QVERIFY(hot.reason.contains("材质：亚麻"));
        service.manual(20,false); QVERIFY(!choose().items.contains(coat)); service.current.windSpeed=26; QVERIFY(choose().items.contains(coat)); QVERIFY(choose().reason.contains("风速"));
        service.current.windSpeed.reset(); service.current.dailyMin=9; QVERIFY(!choose().items.contains(coat)); service.current.dailyMax=22; QVERIFY(choose().items.contains(coat)); QVERIFY(choose().reason.contains("温差"));
        service.manual(20,false); service.current.rainProbability=75; QVERIFY(!service.current.wet()); QVERIFY(choose().items.contains(boots));
        service.manual(6,false); const auto cold=choose(); QVERIFY(cold.items.contains(wool)); QVERIFY(cold.items.contains(coat)); QVERIFY(!cold.reason.contains("防水"));
        service.manual(20,true); const auto rain=choose(); QVERIFY(rain.items.contains(boots)); QVERIFY(!rain.items.contains(shoes)); QVERIFY(rain.reason.contains("防水标签")); QVERIFY(!rain.items.contains(demo.id));
    }
};
QTEST_MAIN(TodayRound2)
#include "today_round2.moc"
