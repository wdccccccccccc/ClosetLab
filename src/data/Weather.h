#pragma once
#include "Catalog.h"
#include <QDateTime>
#include <QNetworkAccessManager>
#include <QPointer>
#include <QNetworkReply>
#include <optional>

struct DressingConditions {
    bool hot, cold, freezing, swing, windy, rainLikely, rain;
};
struct Weather {
    bool valid = false;
    double temperature = 0, feels = 0, precipitation = 0;
    std::optional<double> dailyMin, dailyMax, rainProbability, windSpeed;
    QString timezone;
    int code = -1;
    QDateTime observed;
    QString place, source = "未选择地点或手动天气";
    bool wet() const;
    DressingConditions conditions() const;
    QString advice() const;
    QString conditionName() const;
    QString description() const;
};
class WeatherService : public QObject {
    Q_OBJECT
public:
    explicit WeatherService(QObject* parent = nullptr) : QObject(parent) {}
    ~WeatherService() override { cancel(); }
    Weather current;
    void request(double lat, double lon, const QString& label);
    bool manual(double temperature, bool rain);
    void reset();
    static Weather decode(const QByteArray& data);
signals:
    void changed();
private:
    QNetworkAccessManager network_;
    QPointer<QNetworkReply> active_;
    void cancel();
};
QString todayAccessoryGroup(const Garment&);
struct AccessoryPick { QString id, group, reason; int score; };
using TodayAccessory = AccessoryPick;
QList<AccessoryPick> todayAccessories(const Catalog&, const Weather&, const Outfit& base, const QString& scene, const QString& style);
enum class TodayFit { Strict, Weak, Styling, Excluded };
TodayFit todayFit(const Garment&, const Weather&, QString* normalizedRole=nullptr);
QList<Outfit> todayOutfits(const Catalog&, const Weather&, const QString& scene, const QString& style);
Outfit evaluateTodayOutfit(const Catalog&, const Weather&, const QString& scene, const QString& style, const QStringList& ids);
Outfit todayPersonalOutfit(const Catalog&, const Weather&, const QString& scene, const QString& style, int variant = 0);
