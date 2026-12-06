#pragma once
#include "Catalog.h"
#include <QDateTime>
#include <QNetworkAccessManager>
#include <QPointer>
#include <QNetworkReply>
#include <optional>

struct Weather {
    bool valid = false;
    double temperature = 0, feels = 0, precipitation = 0;
    std::optional<double> dailyMin, dailyMax, rainProbability, windSpeed;
    QString timezone;
    int code = -1;
    QDateTime observed;
    QString place, source = "未选择地点或手动天气";
    bool wet() const;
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
Outfit todayPersonalOutfit(const Catalog&, const Weather&, const QString& scene, const QString& style, int variant = 0);
