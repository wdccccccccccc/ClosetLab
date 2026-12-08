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
DressingConditions Weather::conditions() const {
    const bool likely=valid && rainProbability.value_or(0)>=60;
    return {valid && feels>=25, valid && feels<=14, valid && feels<=8,
            valid && dailyMin && dailyMax && *dailyMax-*dailyMin>=10,
            valid && windSpeed.value_or(0)>=25, likely, wet() || likely};
}
QString Weather::advice() const {
    if (!valid) return "暂不按天气筛选，选好城市或输入手动条件后再推荐。";
    const auto c=conditions();
    QStringList parts{c.freezing?"低温宜三层叠穿":c.cold?"优先保暖衣物和外套":c.hot?"优先轻薄透气单品":"优先适中厚度或春秋单品"};
    if (c.rain) parts<<(wet()?"选防水外套和鞋履":"降水概率较高，备防水外套和鞋履");
    if (c.windy) parts<<"外层注意防风";
    if (c.swing) parts<<"温差大，外层宜方便穿脱";
    return parts.join("，")+"。";
}
QString Weather::conditionName() const {
    if (!valid) return "天气不可用";
    if (code>=95) return "雷暴";
    if ((code>=71 && code<=77) || code==85 || code==86) return "降雪";
    if (wet()) return "有降水";
    if (code<0) return "无降水";
    if (code<=1) return "晴朗";
    if (code==2) return "多云";
    if (code==3) return "阴天";
    if (code==45 || code==48) return "有雾";
    return "无降水";
}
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
        auto fresh=[](const Weather& w){const auto age=w.observed.secsTo(QDateTime::currentDateTimeUtc()); return w.valid && age>=-900 && age<=7200;};
        if (fresh(current)) {settings.setValue(key,bytes); current.source="Open-Meteo";}
        else {
            current=decode(settings.value(key).toByteArray());
            if (fresh(current)) current.source="Open-Meteo 缓存（两小时内，非实时）";
            else {const bool expired=current.valid; current={}; current.source=expired?"该地点缓存已过期，暂停天气推荐，可手动设置":"请求失败，无该地点缓存，可手动设置";}
        }
        current.place=place; emit changed();
    });
    QTimer::singleShot(8000,reply,[reply]{if (!reply->isFinished()) reply->abort();}); emit changed();
}

QString todayAccessoryGroup(const Garment& g) {
    const QString category=g.category.trimmed();
    if (category=="包袋" || category=="包" || category=="包包") return "包袋";
    if (category!="配饰" && category!="饰品" && category!="首饰") return {};
    static const QList<QPair<QString,QStringList>> groups{
        {"包袋",{"包袋","背包","手袋","挎包","肩包","提包","托特包","手拿包"}},
        {"帽子",{"帽"}}, {"项链",{"项链","颈链","锁骨链","吊坠"}}, {"耳饰",{"耳环","耳钉","耳坠","耳夹","耳饰"}},
        {"手链",{"手链","手镯","手环","腕链"}}, {"戒指",{"戒指","指环"}}, {"手表",{"手表","腕表"}},
        {"围巾",{"围巾","丝巾","披肩"}}, {"手套",{"手套"}}, {"腰带",{"腰带","皮带","腰链"}},
        {"眼镜",{"眼镜","墨镜"}}, {"发饰",{"发饰","发夹","发箍","发带","头绳"}}, {"胸针",{"胸针","胸花"}}};
    for (const auto& text:QStringList{g.subcategory,g.name}) for (const auto& group:groups)
        for (const auto& term:group.second) if (text.contains(term)) return group.first;
    if (category=="首饰" || g.subcategory.contains("首饰") || g.name.contains("首饰")) return "首饰";
    return "其他配饰";
}

namespace {
QString role(const Garment& g) {
    if (g.category=="连体" || g.category=="连体裤" || g.category=="连体衣" || ((g.category=="上衣" || g.category=="下装") && ((g.name+g.subcategory).contains("连体裤") || g.subcategory=="连体衣"))) return "连衣裙";
    return g.category;
}
bool baseGarment(const Garment& g) {
    static const QStringList roles{"上衣","下装","连衣裙","鞋履","外套"}; return roles.contains(role(g));
}
bool underlayer(const Garment& g) {
    const QString type=g.name+g.subcategory;
    return role(g)=="上衣" && (type.contains("打底") || type.contains("贴身") || type.contains("内衣") || g.styleTags.contains("内层"));
}
struct Choice { const Garment* g; int score; QStringList why; int tier=0; };
bool known(const QString& s) { return !s.trimmed().isEmpty() && s!="未知" && s!="未标注"; }
bool styleTag(const QString& tag) {
    static const QStringList styles{"简约","休闲","复古","运动","正式","商务","通勤","优雅","街头","极繁"};
    return styles.contains(tag);
}
std::optional<Choice> assess(const Garment& g,const Weather& w,const QString& scene,const QString& style) {
    const auto [hot,cold,freezing,swing,windy,rainLikely,rain]=w.conditions();
    const auto slot=role(g);
    const QString type=g.name+g.subcategory;
    const bool insulated=g.warmth=="厚实" || g.material.contains("羽绒") || g.material.contains("抓绒") || type.contains("羽绒") || type.contains("抓绒") || type.contains("棉服");
    const bool light=g.warmth=="轻薄", medium=g.warmth=="适中";
    const bool summer=g.season.contains("夏") || g.material.contains("麻") || type.contains("短袖");
    const bool winter=g.season.contains("冬"), mild=g.season.contains("春") || g.season.contains("秋"), all=g.season.contains("四季");
    const bool shell=g.styleTags.contains("防风") || g.material.contains("防风") || type.contains("防风");
    const bool waterproof=g.styleTags.contains("防水") || g.material.contains("防水") || type.contains("雨衣") || type.contains("雨靴");
    if (!baseGarment(g)) return {};
    const bool clothing=slot!="鞋履";
    const bool exposed=type.contains("短裤") || type.contains("短裙") || type.contains("吊带") || type.contains("无袖") || type.contains("凉鞋") || type.contains("拖鞋");
    if ((hot && clothing && insulated) || (freezing && !underlayer(g) && (exposed || (summer && light && !winter && !all)))) return {};
    Choice c{&g,g.source==Garment::Source::Personal?28:0,{}};
    if (w.valid && clothing) {
        const bool suited=hot?(summer || light || all):cold?(insulated || winter || (slot=="下装" && all) || underlayer(g)):
            (!insulated && (all || mild || medium || light || summer));
        if (!suited) {
            const bool weak=!known(g.season) && !known(g.warmth);
            c.tier=weak?1:2; c.why<<slot+(weak?"季节与厚薄未标注，仅弱匹配":cold && slot=="上衣"?"作内搭，需搭配保暖外层":"作造型回退，天气适配有限");
        }
    }
    if (rain && (slot=="外套" || slot=="鞋履") && !waterproof) { c.tier=qMax(c.tier,1); c.why<<slot+"未确认防水"; }
    if (slot=="外套" && windy && !shell) { c.tier=qMax(c.tier,1); c.why<<"外套未确认防风"; }
    if (slot=="外套" && cold && !insulated) { c.tier=qMax(c.tier,1); c.why<<"外套保暖依据不足"; }
    if (slot=="外套" && swing && !cold && !light && !medium && !shell) c.tier=qMax(c.tier,1);
    c.score+=known(g.material)+known(g.color)+std::any_of(g.styleTags.begin(),g.styleTags.end(),styleTag);
    if (clothing) c.score+=known(g.season)+known(g.warmth);
    if ((hot && summer) || (cold && winter) || (w.valid && !hot && !cold && mild)) c.score+=8;
    if ((cold && insulated) || (hot && light) || (w.valid && !hot && !cold && medium) || (swing && light && slot=="外套")) c.score+=10;
    if ((hot && g.material.contains("麻")) || (cold && insulated && !g.material.isEmpty())) { c.score+=5; c.why<<"材质："+g.material; }
    if (windy && shell && slot=="外套") { c.score+=8; c.why<<"防风标注"; }
    if (rain && waterproof && (slot=="鞋履" || slot=="外套")) { c.score+=10; c.why<<(g.styleTags.contains("防水")?QString("防水标签"):QString("雨具或防水材质标注")); }
    // Category cues are weaker than explicit tags and never become asserted outfit tags.
    const auto cue=[&](const QString& preference) {
        static const std::map<QString,QStringList> terms{
            {"通勤",{"衬衫","西裤","西装","乐福鞋"}}, {"旅行",{"休闲鞋"}},
            {"运动",{"网球","跑步","运动","训练"}}, {"约会",{"连衣裙","半身裙","缎面"}},
            {"休闲",{"休闲","牛仔","T 恤","卫衣"}}, {"复古",{"灯芯绒","格纹","复古"}}, {"简约",{"纯色","素色"}}
        };
        const auto it=terms.find(preference);
        if (it!=terms.end()) for (const auto& term:it->second) if (type.contains(term)) return 2;
        return 0;
    };
    c.score+=!scene.isEmpty() && g.styleTags.contains(scene)?7:cue(scene);
    c.score+=!style.isEmpty() && g.styleTags.contains(style)?6:cue(style);
    return c;
}

struct Coordination { int color=0, style=0; bool conflict=false; QString colorWhy, styleWhy; };
Coordination coordinate(const Garment& g,const QList<const Garment*>& selected) {
    Coordination fit;
    const auto neutral=[](const QString& s){return s.contains("黑") || s.contains("白") || s.contains("灰") || s.contains("米色");};
    const auto formal=[](const QString& t){return t=="正式" || t=="商务" || t=="通勤";};
    for (const auto* p:selected) {
        if (known(g.color) && known(p->color)) {
            constexpr QStringView hues=u"红橙黄绿青蓝紫棕粉";
            const bool sameHue=std::any_of(hues.begin(),hues.end(),[&](QChar hue){return g.color.contains(hue) && p->color.contains(hue);});
            int n=g.color==p->color?3:sameHue?2:neutral(g.color)||neutral(p->color)?1:0;
            if (n>fit.color) { fit.color=n; fit.colorWhy=n==3?g.color+"同色呼应":n==2?p->color+"与"+g.color+"同色系":p->color+"与"+g.color+"中性色搭配"; }
        }
        QString shared, clash;
        for (const auto& a:g.styleTags) if (styleTag(a)) for (const auto& b:p->styleTags) if (styleTag(b)) {
            if (a==b) shared=a;
            if ((a=="运动" && formal(b)) || (b=="运动" && formal(a)) || (a=="简约" && b=="极繁") || (b=="简约" && a=="极繁")) clash=b+"与"+a;
        }
        if (!shared.isEmpty()) { fit.style+=4; if (!fit.conflict) fit.styleWhy=shared+"风格呼应"; }
        if (!clash.isEmpty()) { fit.style-=6; fit.conflict=true; fit.styleWhy=clash+"风格冲突"; }
    }
    return fit;
}
struct Rated { Outfit outfit; int score=0, fallback=0, styling=0; bool complete=false; QStringList core; };
Rated evaluate(const Catalog& catalog,const QList<const Garment*>& selected,const Weather& w,const QString& scene,const QString& style) {
    Rated result; auto& o=result.outfit; o.scene=scene.isEmpty()?QString("日常"):scene;
    const auto c=w.conditions(); QStringList covered, evidence, missing, requested{"上衣","下装","鞋履"};
    int tops=0;
    int personal=0; QString anchor, colorWhy, styleWhy; QList<const Garment*> earlier;
    for (const auto* g:selected) {
        o.items<<g->id; personal+=g->source==Garment::Source::Personal;
        const auto slot=role(*g); covered<<slot; if (slot=="连衣裙") covered<<"上衣"<<"下装";
        tops+=slot=="上衣" || slot=="连衣裙";
        if (slot=="连衣裙" || slot=="上衣" || slot=="下装") { result.core<<g->id; if (anchor.isEmpty()) anchor=g->name; }
        const auto match=assess(*g,w,scene,style);
        if (match) {
            result.fallback+=match->tier>0; result.styling+=match->tier==2;
            const auto fit=coordinate(*g,earlier);
            result.score+=match->score+(slot=="下装"?4:1)*fit.color+fit.style; evidence.append(match->why);
            if (colorWhy.isEmpty()) colorWhy=fit.colorWhy;
            if (styleWhy.isEmpty() || fit.conflict) styleWhy=fit.styleWhy;
        } else evidence<<g->name+"与天气明确冲突";
        earlier<<g;
        for (const auto& tag:g->styleTags) if (tag==scene || tag==style) o.tags<<tag;
    }
    for (const auto& slot:requested) if (!covered.contains(slot)) {
        bool stock=false, feasible=false;
        for(const auto& g:catalog.garments) if(role(g)==slot || (slot!="鞋履" && role(g)=="连衣裙")) { stock=true; feasible|=assess(g,w,scene,style).has_value(); }
        missing<<slot+(feasible?"（未选入）":stock?"（现有候选与天气冲突）":"（库存无此类）");
    }
    result.complete=missing.isEmpty();
    result.score-=200*missing.size(); result.core.sort();
    o.tags.removeDuplicates();
    if (personal) o.tags<<QString("个人 %1 件").arg(personal);
    if (selected.size()>personal) o.tags<<QString("内置示例 %1 件").arg(selected.size()-personal);
    if (selected.isEmpty()) o.tags<<"暂无可用候选";
    o.name=(anchor.isEmpty()?o.scene:anchor)+ (missing.isEmpty()?"搭配":"搭配草稿");
    QStringList notes{w.valid?QString("体感 %1°C").arg(w.feels):QString("天气未知，未按天气排序")};
    if (c.freezing) notes<<"低温宜三层";
    if (c.swing) notes<<QString("温差 %1°C").arg(*w.dailyMax-*w.dailyMin);
    if (c.windy) notes<<QString("风速 %1 km/h").arg(*w.windSpeed);
    if (c.rain) notes<<(w.wet()?QString("有降水"):QString("降水概率 %1%").arg(*w.rainProbability));
    evidence.removeDuplicates(); notes.append(evidence); if (!colorWhy.isEmpty()) notes<<colorWhy; if (!styleWhy.isEmpty()) notes<<styleWhy; o.reason=notes.join(" · ");
    if (!missing.isEmpty()) o.reason+="\n缺少："+missing.join("、");
    QStringList protection;
    if ((c.cold || c.rain || c.windy || c.swing) && !covered.contains("外套")) protection<<"未搭配外套";
    if (c.freezing && (tops<2 || !covered.contains("外套"))) protection<<"未形成三层叠穿";
    if (!protection.isEmpty()) o.reason+="\n天气防护："+protection.join("、");
    return result;
}

QList<Outfit> recommend(const Catalog& catalog,const Weather& w,const QString& scene,const QString& style) {
    std::map<QString,QList<Choice>> options;
    for (const auto& g:catalog.garments) {
        if (auto choice=assess(g,w,scene,style)) {
            options[role(g)].append(*choice);
            if (underlayer(g)) options["内层"].append(*choice);
        }
    }
    for (auto& entry:options) std::sort(entry.second.begin(),entry.second.end(),[](const Choice& a,const Choice& b){return a.tier!=b.tier?a.tier<b.tier:a.score!=b.score?a.score>b.score:a.g->id<b.g->id;});
    using Pieces=QList<const Garment*>;
    QList<Pieces> cores; const auto tops=options["上衣"].mid(0,12), bottoms=options["下装"].mid(0,12);
    for (const auto& top:tops) {
        if (bottoms.isEmpty()) cores.append(Pieces{top.g});
        for (const auto& bottom:bottoms) cores.append(Pieces{top.g,bottom.g});
    }
    if (tops.isEmpty()) for (const auto& bottom:bottoms) cores.append(Pieces{bottom.g});
    for (const auto& dress:options["连衣裙"].mid(0,12)) cores.append(Pieces{dress.g});
    if (cores.isEmpty()) cores.append(Pieces{});
    const auto c=w.conditions(); QStringList extras{"鞋履"};
    if (c.cold) extras<<"内层";
    if (c.cold || c.swing || c.windy || c.rain) extras<<"外套";
    QList<Rated> ranked;
    for (auto pieces:cores) {
        for (const auto& slot:extras) {
            const Choice* best=nullptr; int bestScore=0;
            for (const auto& choice:options[slot]) {
                if (pieces.contains(choice.g) || (slot=="内层" && std::any_of(pieces.begin(),pieces.end(),[](const Garment* p){return underlayer(*p);}))) continue;
                const auto fit=coordinate(*choice.g,pieces);
                const int score=choice.score+fit.color+fit.style;
                if (!best || choice.tier<best->tier || (choice.tier==best->tier && score>bestScore)) {best=&choice;bestScore=score;}
            }
            if (best) pieces<<best->g;
        }
        ranked<<evaluate(catalog,pieces,w,scene,style);
    }
    if (std::any_of(ranked.begin(),ranked.end(),[](const Rated& x){return x.complete;}))
        ranked.removeIf([](const Rated& x){return !x.complete;});
    QList<Outfit> results; std::map<QString,int> uses;
    while (!ranked.isEmpty() && results.size()<8) {
        auto adjusted=[&](const Rated& x){int s=x.score; for (const auto& id:x.core) s-=uses[id]*10; return s;};
        auto best=std::max_element(ranked.begin(),ranked.end(),[&](const Rated& a,const Rated& b){return a.styling!=b.styling?a.styling>b.styling:a.fallback!=b.fallback?a.fallback>b.fallback:adjusted(a)<adjusted(b);});
        results<<best->outfit; for (const auto& id:best->core) ++uses[id]; ranked.erase(best);
    }
    return results;
}
}

TodayFit todayFit(const Garment& g,const Weather& w,QString* normalizedRole) {
    if (normalizedRole) *normalizedRole=baseGarment(g)?role(g):QString();
    const auto candidate=assess(g,w,{},{});
    return !candidate?TodayFit::Excluded:candidate->tier==2?TodayFit::Styling:candidate->tier==1?TodayFit::Weak:TodayFit::Strict;
}

QList<AccessoryPick> todayAccessories(const Catalog& catalog,const Weather& w,const Outfit& base,const QString& scene,const QString& style) {
    QList<const Garment*> pieces;
    QSet<QString> baseCategories; QStringList contexts;
    for (const auto& id:base.items) {
        const auto it=std::find_if(catalog.garments.cbegin(),catalog.garments.cend(),[&](const Garment& g){return g.id==id;});
        if (it==catalog.garments.cend()) return {};
        if (!baseGarment(*it) || pieces.contains(&*it)) continue;
        pieces<<&*it; baseCategories.insert(role(*it)); contexts.append(it->styleTags);
    }
    if (!baseCategories.contains("连衣裙") && !(baseCategories.contains("上衣") && baseCategories.contains("下装"))) return {};
    contexts.append(scene); contexts.append(style);
    QString tops;
    for (const auto* p:pieces) if (role(*p)=="上衣" || role(*p)=="连衣裙") tops+=p->name+" "+p->subcategory+" ";
    const bool highNeck=tops.contains("高领") || tops.contains("立领") || tops.contains("连帽");
    const bool openNeck=!highNeck && (tops.contains("V领",Qt::CaseInsensitive) || tops.contains("吊带") || tops.contains("一字领") || tops.contains("背心") || tops.contains("方领"));
    const bool bareWrist=!baseCategories.contains("外套") && (tops.contains("吊带") || tops.contains("背心") || tops.contains("短袖") || tops.contains("无袖") || tops.contains("T 恤"));
    const bool athletic=scene=="运动" || style=="运动";
    const auto c=w.conditions(); QList<AccessoryPick> result;
    for (const auto& g:catalog.garments) {
        const QString group=todayAccessoryGroup(g), type=g.name+" "+g.subcategory;
        if (group.isEmpty() || group=="其他配饰" || g.id.trimmed().isEmpty() || base.items.contains(g.id)) continue;
        const bool wearable=group=="帽子" || group=="手套" || group=="围巾";
        const bool warm=wearable && (g.warmth=="厚实" || g.material.contains("羊毛") || g.material.contains("羊绒") || g.material.contains("抓绒") || type.contains("保暖") || type.contains("毛线") || type.contains("冬手套") || type.contains("毛帽"));
        const bool summer=g.season.contains("夏"), winter=g.season.contains("冬"), all=g.season.contains("四季");
        const bool sunHat=group=="帽子" && (type.contains("草帽") || type.contains("遮阳") || type.contains("防晒"));
        if ((c.hot && (warm || (winter && !summer && !all))) || (c.cold && (sunHat || (summer && !winter && !all)))) continue;
        const auto fit=coordinate(g,pieces);
        const auto formal=[](const QString& s){return s=="通勤" || s=="商务" || s=="正式";};
        if (fit.conflict || ((formal(scene) || formal(style)) && g.styleTags.contains("运动")) ||
            ((scene=="运动" || style=="运动") && std::any_of(g.styleTags.begin(),g.styleTags.end(),formal)) ||
            (style=="简约" && g.styleTags.contains("极繁")) || (style=="极繁" && g.styleTags.contains("简约"))) continue;
        int score=0; QStringList why;
        auto add=[&](int n,const QString& reason){score+=n; why<<reason;};
        const bool jewelry=group=="项链" || group=="耳饰" || group=="手链" || group=="戒指" || group=="首饰";
        if (jewelry) {
            if (athletic || (group=="项链" && highNeck)) continue;
            if (group=="项链" && openNeck) add(7,"敞开的领口留出了项链的位置");
            else if (group=="耳饰" && highNeck) add(6,"领口已有层次，用耳饰点缀");
            else if (group=="手链" && bareWrist && !c.cold) add(6,"露腕上装适合手链");
            else if (scene=="约会") add(5,"约会搭配可用"+group+"作点缀");
            else if ((group=="耳饰" || group=="戒指") && (scene=="通勤" || scene=="日常" || style=="简约")) add(4,"不叠加衣物层次，用"+group+"点缀");
        } else if (group=="包袋" && (scene=="通勤" || scene=="旅行" || scene=="日常")) {
            add(scene=="日常"?4:6,scene+"外出可搭配随身包袋");
        } else if (group=="帽子" && !c.cold && (scene=="旅行" || athletic)) add(5,"户外行程可选帽子");
        if (fit.style>0) add(5,fit.styleWhy);
        for (const auto& pref:QStringList{scene,style}) if (!pref.isEmpty() && g.styleTags.contains(pref)) add(4,"已标注："+pref);
        for (const auto& label:QStringList{"日常","旅行","约会","聚会","户外"})
            if (contexts.contains(label) && label!=scene && g.styleTags.contains(label)) { add(4,label+"场景呼应"); break; }
        for (const auto& material:Catalog::values(g.material)) {
            if (known(material) && std::any_of(pieces.begin(),pieces.end(),[&](const Garment* p){return Catalog::values(p->material).contains(material);})) {
                add(4,"相同材质："+material); break;
            }
        }
        if (w.valid && ((c.hot && summer) || (c.cold && winter) || (!c.hot && !c.cold && (g.season.contains("春") || g.season.contains("秋"))))) add(3,"季节标注："+g.season);
        if (c.hot && (sunHat || (wearable && g.warmth=="轻薄"))) add(3,sunHat?QString("款式：")+g.name:QString("厚薄：轻薄"));
        if (c.cold && warm) add(4,"保暖依据："+QStringList{g.name,g.material,g.warmth}.join(" "));
        if (c.rain && (g.styleTags.contains("防水") || g.material.contains("防水") || type.contains("防水"))) add(4,"防水标注");
        static const QList<QPair<QString,QStringList>> cues{{"通勤",{"托特","公文包"}}, {"旅行",{"双肩包","斜挎包"}}, {"运动",{"棒球帽","运动"}}, {"复古",{"贝雷帽","格纹"}}, {"优雅",{"珍珠","丝巾"}}, {"简约",{"纯色","素色"}}};
        for (const auto& cue:cues) if (contexts.contains(cue.first)) {
            for (const auto& term:cue.second) if (type.contains(term) || g.material.contains(term)) { add(3,term+"款式与"+cue.first+"相配"); break; }
        }
        if (score==0) continue; // 颜色和个人来源不能单独证明适配。
        if (fit.color) add(fit.color*2,fit.colorWhy);
        if (score<4) continue;
        if (g.source==Garment::Source::Personal) score+=100;
        why.removeDuplicates(); result.append(AccessoryPick{g.id,group,why.mid(0,2).join(" · "),score});
    }
    const auto rotation=qHash(base.items.join('|')+scene+style+QDate::currentDate().toString(Qt::ISODate),0);
    std::sort(result.begin(),result.end(),[rotation](const AccessoryPick& a,const AccessoryPick& b){
        if (a.score!=b.score) return a.score>b.score;
        const auto ha=qHash(a.id,rotation), hb=qHash(b.id,rotation);
        return ha!=hb?ha<hb:a.id<b.id;
    });
    return result;
}

QList<Outfit> todayOutfits(const Catalog& catalog,const Weather& w,const QString& scene,const QString& style) {
    return recommend(catalog,w,scene,style);
}
Outfit evaluateTodayOutfit(const Catalog& catalog,const Weather& w,const QString& scene,const QString& style,const QStringList& ids) {
    QList<const Garment*> pieces; QSet<QString> seen;
    for (const auto& id:ids) {
        if (seen.contains(id)) continue;
        const auto it=std::find_if(catalog.garments.cbegin(),catalog.garments.cend(),[&](const Garment& g){return g.id==id;});
        if (it!=catalog.garments.cend() && baseGarment(*it)) { pieces<<&*it; seen.insert(id); }
    }
    return evaluate(catalog,pieces,w,scene,style).outfit;
}
Outfit todayPersonalOutfit(const Catalog& catalog,const Weather& w,const QString& scene,const QString& style,int variant) {
    Outfit o; o.name="我的今日搭配"; o.scene=scene; if (!style.isEmpty()) o.tags<<style;
    const auto [hot,cold,freezing,swing,windy,rainLikely,rain]=w.conditions();
    QStringList categories{"上衣","下装","鞋履"}, missing, notes, colors;
    if(swing) notes<<QString("今日温差 %1°C，建议携带可穿脱的外层。").arg(*w.dailyMax-*w.dailyMin);
    if(windy) notes<<QString("当前风速 %1 km/h，考虑增加外层。").arg(*w.windSpeed);
    if(rainLikely) notes<<QString("当日最高降水概率 %1%，优先考虑有雨天适用依据的单品。").arg(*w.rainProbability);
    if (freezing) categories.prepend("内层");
    if (cold || rain || swing || windy) categories<<"外套";
    if (w.valid) notes<<QString("体感 %1°C · %2").arg(w.feels).arg(cold?QString("寒冷，优先保暖"):hot?QString("炎热，优先轻薄透气"):QString("温和，优先适中厚度或春秋单品"));
    if (freezing) notes<<"低温三层：贴身内层、保暖中层、防护外层分别选取，不重复使用单品。";
    for (const auto& slot:categories) {
        struct Choice {const Garment* g; int score; QStringList why;}; QList<Choice> list;
        for (const auto& g:catalog.garments) {
            if (!catalog.isPersonal(g.id) || o.items.contains(g.id) || g.category!=(slot=="内层" ? QString("上衣") : slot)) continue;
            const auto type=g.name+" "+g.subcategory;
            const bool thick=g.warmth=="厚实", light=g.warmth=="轻薄", medium=g.warmth=="适中";
            const bool insulated=thick || g.material.contains("羽绒") || g.material.contains("羊毛") || g.material.contains("抓绒") || type.contains("棉服");
            const bool summer=light || g.season.contains("夏") || g.material.contains("麻") || type.contains("短袖");
            const bool shell=g.styleTags.contains("防风") || g.material.contains("防风") || type.contains("风衣") || type.contains("冲锋衣");
            const bool waterproof=g.styleTags.contains("防水") || g.material.contains("防水") || type.contains("雨衣") || type.contains("雨靴");
            if (slot=="内层" && !(type.contains("打底") || type.contains("内衣") || type.contains("贴身") || g.styleTags.contains("内层"))) continue;
            if (slot=="上衣" || slot=="下装" || slot=="外套") {
                if (hot && (thick || insulated || (!summer && !g.season.contains("四季") && slot!="外套"))) continue;
                if (cold && slot!="外套" && (light || (!insulated && !g.season.contains("冬") && !(slot=="下装" && g.season.contains("四季"))))) continue;
                if (freezing && slot=="上衣" && !insulated) continue;
                if (w.valid && !hot && !cold && slot!="外套" && (thick || (g.season.contains("冬") && !g.season.contains("春") && !g.season.contains("秋")) || (!medium && !light && !summer && !g.season.contains("四季") && !g.season.contains("春") && !g.season.contains("秋")))) continue;
            }
            if (rain && (slot=="外套" || slot=="鞋履") && !waterproof) continue;
            if (slot=="外套" && ((windy && !shell) || (cold && !insulated && !(freezing && shell)) || (swing && !cold && !light && !medium && !shell))) continue;
            Choice c{&g,0,{}};
            auto add=[&](int score,const QString& reason){c.score+=score;c.why<<reason;};
            if ((hot&&g.season.contains("夏"))||(cold&&g.season.contains("冬"))) add(8,"季节："+g.season);
            if (w.valid && !hot && !cold && (g.season.contains("春")||g.season.contains("秋"))) add(5,"温和天气："+g.season);
            if ((hot&&g.season.contains("冬"))||(cold&&g.season.contains("夏"))) c.score-=8;
            const bool warm=g.material.contains("羊毛")||g.material.contains("羽绒")||g.material.contains("抓绒"), airy=g.material.contains("麻")||g.material.contains("棉");
            if ((cold&&warm)||(hot&&airy)) add(5,"材质："+g.material);
            if (hot&&warm) c.score-=5;
            if ((hot && light) || (cold && thick) || (!hot && !cold && medium) || (swing && slot=="外套" && light)) add(9,"厚薄："+g.warmth);
            if (windy && shell) add(12,"防风依据："+(g.styleTags.contains("防风")?QString("防风标签"):g.material+" "+type));
            if (rain && waterproof) add(20,"雨天依据："+(g.styleTags.contains("防水")?QString("防水标签"):g.material+" "+type));
            if (g.styleTags.contains(scene)) add(4,"场景："+scene);
            if (g.styleTags.contains(style)) add(3,"风格："+style);
            if (!g.color.isEmpty() && colors.contains(g.color)) add(2,"同色："+g.color);
            list<<c;
        }
        if (list.isEmpty()) {missing<<slot; continue;}
        std::sort(list.begin(),list.end(),[](const Choice& a,const Choice& b){return a.score!=b.score?a.score>b.score:a.g->id<b.g->id;});
        int tied=1; while(tied<list.size() && list.at(tied).score==list.first().score) ++tied;
        const auto& pick=list.at(qMax(0,variant)%tied); o.items<<pick.g->id; colors<<pick.g->color;
        const QString layer=freezing && slot=="上衣"?QString("中层"):slot=="外套"?QString("外层"):slot;
        notes<<layer+" · "+pick.g->name+"："+(pick.why.isEmpty()?QString("满足类别，无额外匹配标签"):pick.why.join("、"));
    }
    if (!freezing && (missing.contains("上衣") || missing.contains("下装"))) {
        QList<const Garment*> dresses;
        for(const auto& g:catalog.garments) if(catalog.isPersonal(g.id) && g.category=="连衣裙") {
            const bool thick=g.warmth=="厚实" || g.material.contains("羊毛"), light=g.warmth=="轻薄" || g.season.contains("夏") || g.material.contains("麻");
            if(!w.valid || (hot && light && !thick) || (cold && !light && (thick || g.season.contains("冬"))) || (!hot && !cold && !thick && (g.warmth=="适中" || light || g.season.contains("四季") || g.season.contains("春") || g.season.contains("秋")))) dresses<<&g;
        }
        if(!dresses.isEmpty()) {std::sort(dresses.begin(),dresses.end(),[](const Garment* a,const Garment* b){return a->id<b->id;}); const auto* dress=dresses.at(qMax(0,variant)%dresses.size());
            for(const auto& id:QStringList(o.items)) {const auto* g=catalog.find(id); if(g && (g->category=="上衣" || g->category=="下装")) o.items.removeAll(id);}
            notes.erase(std::remove_if(notes.begin(),notes.end(),[](const QString& s){return s.startsWith("上衣 ·") || s.startsWith("下装 ·");}),notes.end());
            missing.removeAll("上衣"); missing.removeAll("下装"); o.items.prepend(dress->id); notes<<"连衣裙 · "+dress->name+"：一件替代上下装 · "+dress->season+" "+dress->warmth;
        }
    }
    if (!missing.isEmpty()) {o.name=o.items.isEmpty()?"个人衣橱尚无法组搭":"我的搭配草稿"; notes.prepend("缺少："+missing.join("、")+"（库存不足或适用依据不足，未强行补齐）");}
    if (!w.valid) notes<<"天气未知，未按气温或降雨排序。";
    o.reason=notes.join("\n"); return o;
}
