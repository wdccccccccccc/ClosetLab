#include "Weather.h"
#include <QJsonDocument>
#include <QJsonArray>
#include <QTimeZone>
#include <QJsonObject>
#include <QSettings>
#include <QTimer>
#include <QUrlQuery>
#include <cmath>
#include <algorithm>

bool Weather::wet() const { return valid && (precipitation > 0 || (code >= 51 && code <= 99)); }
QString Weather::description() const {
    if (!valid) return place.isEmpty()?source:place + "  ·  " + source;
    QString fields = QString("%1°C · %2").arg(temperature).arg(wet()?"有降水":"无降水");
    if (code >= 0) fields += QString(" · 体感 %1°C · 降水 %2 mm · WMO %3").arg(feels).arg(precipitation).arg(code);
    if (code >= 0) {
        auto value=[](std::optional<double> n,const QString& unit){return n?QString::number(*n)+unit:QString("未提供");};
        fields+=QString(" · 当地今日最低 %1 / 最高 %2 · 今日最高降水概率 %3 · 10 米风速 %4").arg(value(dailyMin,"°C"),value(dailyMax,"°C"),value(rainProbability,"%"),value(windSpeed," km/h"));
    }
    return QString("%1 · %2\n%3 · %4 (%5)").arg(place,fields,source,observed.toString(Qt::ISODate),timezone.isEmpty()?QString("UTC"):timezone);
}
Weather WeatherService::decode(const QByteArray& data) {
    const auto root=QJsonDocument::fromJson(data).object(), c=root.value("current").toObject();
    Weather w;
    for (auto key : {"temperature_2m","apparent_temperature","precipitation","weather_code"}) if (!c.value(key).isDouble()) return w;
    const auto time=c.value("time").toString();
    // API ISO times are local wall clock values; never interpret them in the desktop time zone.
    const auto wall=QDateTime::fromString(time+"Z",Qt::ISODate);
    if (!wall.isValid()) return w;
    w.timezone=root.value("timezone").toString("UTC");
    const int offset=root.value("utc_offset_seconds").toInt();
    if (offset < -14*3600 || offset > 14*3600) return w;
    const auto instant=wall.addSecs(-offset);
    QTimeZone zone(w.timezone.toUtf8());
    w.observed=zone.isValid()?instant.toTimeZone(zone):instant.toOffsetFromUtc(offset);
    if (zone.isValid() && w.observed.time()!=wall.time()) w.observed=QDateTime(wall.date(),wall.time(),zone);
    if (w.timezone=="UTC" || w.timezone=="GMT") w.observed=w.observed.toUTC();
    auto number=[](QJsonValue v, double lo, double hi)->std::optional<double>{
        if (!v.isDouble() || v.toDouble()<lo || v.toDouble()>hi) return {}; return v.toDouble();
    };
    w.windSpeed=number(c.value("wind_speed_10m"),0,500);
    const auto daily=root.value("daily").toObject();
    const auto dates=daily.value("time").toArray();
    for (int i=0;i<dates.size();++i) if (dates.at(i).toString()==wall.date().toString(Qt::ISODate)) {
        auto field=[&](const char* key){const auto a=daily.value(key).toArray(); return i<a.size()?a.at(i):QJsonValue();};
        w.dailyMin=number(field("temperature_2m_min"),-100,70); w.dailyMax=number(field("temperature_2m_max"),-100,70);
        w.rainProbability=number(field("precipitation_probability_max"),0,100); break;
    }
    w.temperature=c.value("temperature_2m").toDouble(); w.feels=c.value("apparent_temperature").toDouble(); w.precipitation=c.value("precipitation").toDouble(); w.code=c.value("weather_code").toInt(-1);
    w.valid=w.observed.isValid() && w.temperature>=-100 && w.temperature<=70 && w.feels>=-120 && w.feels<=90 && w.precipitation>=0 && w.code>=0 && w.code<=99;
    return w;
}
void WeatherService::cancel() { if (active_) { auto reply=active_; active_.clear(); reply->abort(); } }
void WeatherService::reset() { cancel(); current={}; emit changed(); }
bool WeatherService::manual(double temperature, bool rain) {
    if (!std::isfinite(temperature) || temperature < -70 || temperature > 60) return false;
    cancel(); current={}; current.valid=true; current.temperature=current.feels=temperature; current.precipitation=rain?1:0;
    current.place="手动条件"; current.observed=QDateTime::currentDateTimeUtc(); current.source="用户输入（非实况）"; emit changed(); return true;
}
void WeatherService::request(double lat,double lon,const QString& label) {
    cancel(); current={};
    if (!std::isfinite(lat)||!std::isfinite(lon)||std::abs(lat)>90||std::abs(lon)>180) {current.source="坐标无效，可改用手动条件"; emit changed(); return;}
    const auto a=QString::number(lat,'f',4), b=QString::number(lon,'f',4), key="today/weather/"+a+","+b;
    const auto place=QString("%1 (%2, %3)").arg(label,a,b);
    QUrl url("https://api.open-meteo.com/v1/forecast"); QUrlQuery q; q.addQueryItem("latitude",a); q.addQueryItem("longitude",b); q.addQueryItem("current","temperature_2m,apparent_temperature,precipitation,weather_code,wind_speed_10m"); q.addQueryItem("daily","temperature_2m_min,temperature_2m_max,precipitation_probability_max"); q.addQueryItem("timezone","auto"); q.addQueryItem("forecast_days","1"); q.addQueryItem("wind_speed_unit","kmh"); url.setQuery(q);
    current.place=place; current.source="正在请求 Open-Meteo"; auto* reply=network_.get(QNetworkRequest(url)); active_=reply;
    connect(reply,&QNetworkReply::finished,this,[this,reply,key,place]{
        reply->deleteLater(); if (active_!=reply) return; active_.clear();
        QSettings settings(QSettings::defaultFormat(),QSettings::UserScope,"ClosetLab","ClosetLab");
        QByteArray bytes; if (reply->error()==QNetworkReply::NoError) bytes=reply->readAll();
        current=decode(bytes);
        if (current.valid) {settings.setValue(key,bytes); current.source="Open-Meteo";}
        else {current=decode(settings.value(key).toByteArray()); current.source=current.valid?"Open-Meteo 缓存（请求失败，非实时）":"请求失败，无该地点缓存，可手动设置";}
        if (current.valid && current.observed.secsTo(QDateTime::currentDateTimeUtc())>7200) current.source+=" · 陈旧";
        current.place=place; emit changed();
    });
    QTimer::singleShot(8000,reply,[reply]{if (!reply->isFinished()) reply->abort();}); emit changed();
}

Outfit todayPersonalOutfit(const Catalog& catalog,const Weather& w,const QString& scene,const QString& style,int variant) {
    Outfit o; o.name="我的今日搭配"; o.scene=scene; if (!style.isEmpty()) o.tags<<style;
    const bool hot=w.valid && w.feels>=25, cold=w.valid && w.feels<=14;
    QStringList categories{"上衣","下装","鞋履"}, missing, notes, colors;
    const bool swing=w.valid && w.dailyMin && w.dailyMax && *w.dailyMax-*w.dailyMin>=10;
    const bool windy=w.valid && w.windSpeed && *w.windSpeed>=25;
    if(swing) notes<<QString("今日温差 %1°C，建议携带可穿脱的外层。").arg(*w.dailyMax-*w.dailyMin);
    if(windy) notes<<QString("当前风速 %1 km/h，考虑增加外层。").arg(*w.windSpeed);
    const bool rainLikely=w.valid && w.rainProbability && *w.rainProbability>=60;
    if(rainLikely) notes<<QString("当日最高降水概率 %1%，优先考虑有雨天适用依据的单品。").arg(*w.rainProbability);
    if (cold || w.wet() || swing || windy || rainLikely) categories<<"外套";
    categories<<"包袋"<<"配饰";
    for (const auto& slot:categories) {
        struct Choice {const Garment* g; int score; QStringList why;}; QList<Choice> list;
        for (const auto& g:catalog.garments) {
            if (!catalog.isPersonal(g.id)||g.category!=slot) continue;
            Choice c{&g,0,{}};
            auto add=[&](int score,const QString& reason){c.score+=score;c.why<<reason;};
            if ((hot&&g.season.contains("夏"))||(cold&&g.season.contains("冬"))) add(8,"季节："+g.season);
            if (w.valid && !hot && !cold && (g.season.contains("春")||g.season.contains("秋"))) add(5,"温和天气："+g.season);
            if ((hot&&g.season.contains("冬"))||(cold&&g.season.contains("夏"))) c.score-=8;
            const bool warm=g.material.contains("羊毛")||g.material.contains("羽绒")||g.material.contains("抓绒"), airy=g.material.contains("麻")||g.material.contains("棉");
            if ((cold&&warm)||(hot&&airy)) add(5,"材质："+g.material);
            if (hot&&warm) c.score-=5;
            if ((w.wet() || rainLikely) && (g.styleTags.contains("防水") || g.material=="防水面料" || g.subcategory=="雨靴" || g.subcategory=="雨衣")) add(20,"雨天依据："+(g.styleTags.contains("防水")?QString("防水标签"):g.material=="防水面料"?g.material:g.subcategory));
            if (g.styleTags.contains(scene)) add(4,"场景："+scene);
            if (g.styleTags.contains(style)) add(3,"风格："+style);
            if (!g.color.isEmpty() && colors.contains(g.color)) add(2,"同色："+g.color);
            list<<c;
        }
        if (list.isEmpty()) {if (slot!="配饰" && slot!="包袋") missing<<slot; continue;}
        std::sort(list.begin(),list.end(),[](const Choice& a,const Choice& b){return a.score!=b.score?a.score>b.score:a.g->id<b.g->id;});
        const auto& pick=list.at(qMax(0,variant)%list.size()); o.items<<pick.g->id; colors<<pick.g->color;
        notes<<slot+" · "+pick.g->name+"："+(pick.why.isEmpty()?QString("满足类别，无额外匹配标签"):pick.why.join("、"));
    }
    if (!missing.isEmpty()) {o.name=o.items.isEmpty()?"个人衣橱尚无法组搭":"我的搭配草稿"; notes.prepend("缺少："+missing.join("、"));}
    if (!w.valid) notes<<"天气未知，未按气温或降雨排序。";
    o.reason=notes.join("\n"); return o;
}
