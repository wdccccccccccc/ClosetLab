#include "TodayPage.h"
#include "widgets/EditorialFlatLay.h"
#include "widgets/CityPicker.h"
#include <QComboBox>
#include <QFrame>
#include <QInputDialog>
#include <QPainter>
#include <QPainterPath>
#include <QSet>
#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QGridLayout>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QSettings>
#include <QStackedWidget>
#include <QVBoxLayout>
#include <algorithm>

namespace {
QLabel* text(const QString& value, const char* style = "") {
    auto* label = new QLabel(value);
    label->setTextFormat(Qt::PlainText);
    label->setObjectName(QString::fromLatin1(style));
    label->setWordWrap(true);
    return label;
}
QPushButton* button(const QString& value, const char* id) {
    auto* b = new QPushButton(value);
    b->setObjectName(QString::fromLatin1(id));
    return b;
}
QString info(const Garment& g) {
    QStringList fields{g.category, g.subcategory, "品牌："+(g.brand.isEmpty()?QString("未填写"):g.brand), "颜色："+(g.color.isEmpty()?QString("未填写"):g.color), g.season, g.material, g.warmth};
    fields += g.styleTags;
    fields.removeAll(QString());
    fields.removeDuplicates();
    return fields.join(QStringLiteral(" · "));
}
QPixmap weatherSymbol(const Weather& w, qreal scale) {
    QPixmap image(QSize(80,80)*scale); image.setDevicePixelRatio(scale); image.fill(Qt::transparent);
    QPainter p(&image); p.setRenderHint(QPainter::Antialiasing); p.scale(80./48,80./48); p.setPen(QPen(QColor("#98643e"),2,Qt::SolidLine,Qt::RoundCap));
    if (!w.valid) {p.drawEllipse(QRectF(10,10,28,28)); p.drawText(QRect(10,10,28,28),Qt::AlignCenter,"?"); return image;}
    if (!w.wet() && w.code<0) {p.drawLine(24,10,24,29); p.drawEllipse(QRectF(19,29,10,10)); p.drawRoundedRect(QRectF(21,7,6,25),3,3); return image;}
    if (!w.wet() && w.conditions().windy) {
        for(int y:{15,23,31}) {QPainterPath gust; gust.moveTo(6,y); gust.lineTo(31,y); gust.cubicTo(42,y,38,y-10,33,y-6); p.drawPath(gust);} return image;
    }
    if (!w.wet() && w.code<=1) {
        p.setBrush(QColor("#ebb45c")); p.drawEllipse(QRectF(15,15,18,18)); p.translate(24,24);
        for(int i=0;i<8;++i){p.drawLine(0,-14,0,-18); p.rotate(45);} return image;
    }
    QPainterPath cloud; cloud.moveTo(10,30); cloud.cubicTo(1,29,5,17,13,18); cloud.cubicTo(15,5,32,7,33,19); cloud.cubicTo(45,17,46,31,35,31); cloud.closeSubpath(); p.setBrush(QColor("#d5bba5")); p.drawPath(cloud);
    if(w.code>=95) {QPainterPath bolt; bolt.moveTo(25,32); bolt.lineTo(20,38); bolt.lineTo(25,38); bolt.lineTo(21,44); p.drawPath(bolt);}
    else if ((w.code>=71 && w.code<=77) || w.code==85 || w.code==86) for(int x:{14,23,32}) {p.drawLine(x-2,35,x+2,39); p.drawLine(x+2,35,x-2,39);}
    else if(w.wet()) for(int x:{14,23,32}) p.drawLine(x,35,x-2,40);
    return image;
}
QSettings settings() {
    return QSettings(QSettings::defaultFormat(),QSettings::UserScope,"ClosetLab","ClosetLab");
}
QString fingerprint(const QStringList& ids) {
    return QString::fromLatin1(QCryptographicHash::hash(QJsonDocument(QJsonArray::fromStringList(ids)).toJson(QJsonDocument::Compact),QCryptographicHash::Sha256).toHex());
}
QStringList identity(QStringList ids) { ids.sort(); return ids; }
}

TodayPage::TodayPage(const Catalog& catalog, QWidget* parent)
    : QWidget(parent), catalog_(catalog), weather_(this) {
    setObjectName("todayPage");
    auto* page = new QVBoxLayout(this);
    page->setContentsMargins(18,12,18,12); page->setSpacing(7);
    auto* masthead = new QHBoxLayout;
    masthead->addWidget(text("今日穿搭手记","pageTitle")); masthead->addStretch();
    edition_=text({},"kicker"); masthead->addWidget(edition_); page->addLayout(masthead);
    auto* conditions = new QHBoxLayout;
    auto prefs=settings(); city_=prefs.value("today/city").toString(); latitude_=prefs.value("today/latitude").toDouble(); longitude_=prefs.value("today/longitude").toDouble();
    auto* location=button(city_.isEmpty()?QString("选择城市…"):city_,"todayLocation");
    auto* fetch=button("更新实况","todayFetchWeather"); auto* manual=button("手动条件","todayManualWeather");
    occasion_=new QComboBox; occasion_->addItems({"日常","通勤","运动","旅行","约会"}); style_=new QComboBox; style_->addItems({"不限风格","简约","休闲","复古","运动"});
    conditions->addWidget(location); conditions->addWidget(fetch); conditions->addWidget(manual); conditions->addStretch(); conditions->addWidget(text("场景")); conditions->addWidget(occasion_); conditions->addWidget(text("风格")); conditions->addWidget(style_); page->addLayout(conditions);
    auto* weatherCard=new QFrame; weatherCard->setObjectName("todayWeatherCard"); page->addWidget(weatherCard);
    auto* weatherLayout=new QVBoxLayout(weatherCard); weatherLayout->setContentsMargins(16,8,16,8); weatherLayout->setSpacing(3);
    auto* weatherRow=new QHBoxLayout; weatherLayout->addLayout(weatherRow);
    auto* left=new QVBoxLayout; left->setSpacing(0); weatherRow->addLayout(left,1);
    auto* date=text({},"kicker"); left->addWidget(date);
    auto* headline=new QHBoxLayout; left->addLayout(headline); auto* temp=text({},"todayTemperature"); temp->setWordWrap(false); headline->addWidget(temp);
    auto* status=text({},"todayWeather"); headline->addWidget(status); headline->addStretch();
    auto* metrics=text({},"todayWeatherMetrics"); left->addWidget(metrics);
    auto* icon=text({},"todayWeatherIcon"); weatherRow->addWidget(icon);
    auto* advice=text({},"todayWeatherAdvice"); auto* source=text({},"todayWeatherSource"); weatherLayout->addWidget(advice); weatherLayout->addWidget(source);
    auto updateWeather=[=]{const auto& w=weather_.current; auto val=[&](std::optional<double> n,QString unit){return w.valid && n ? QString::number(*n)+unit : QString("—");};
        date->setText(QDate::currentDate().toString("yyyy年M月d日")+"   /   "+(w.place.isEmpty()?QString("未选城市"):w.place.section(" (",0,0)));
        icon->setPixmap(weatherSymbol(w,devicePixelRatioF())); temp->setText(val(w.temperature,"°C")); status->setText(w.conditionName()+"   ·   体感 "+val(w.feels,"°C"));
        metrics->setText(QString("低温  %1     高温  %2     风速  %3     降水概率  %4").arg(val(w.dailyMin,"°"),val(w.dailyMax,"°"),val(w.windSpeed," km/h"),val(w.rainProbability,"%")));
        advice->setText("穿衣建议  /  "+w.advice()); source->setText("天气来源  /  "+w.source); source->setToolTip(w.description());};
    updateWeather();
    auto choose=[this,location]{QString city=city_; double lat=latitude_,lon=longitude_; if(!CityPicker::choose(this,city,lat,lon)) return;
        city_=city; latitude_=lat; longitude_=lon; location->setText(city); auto s=settings(); s.setValue("today/city",city); s.setValue("today/latitude",lat); s.setValue("today/longitude",lon); weather_.request(lat,lon,city);};
    connect(location,&QPushButton::clicked,this,choose); connect(fetch,&QPushButton::clicked,this,[this,choose]{if(city_.isEmpty()) choose(); else weather_.request(latitude_,longitude_,city_);});
    connect(manual,&QPushButton::clicked,this,[this]{bool ok=false; double t=QInputDialog::getDouble(this,"手动天气","体感温度 (°C)",20,-70,60,1,&ok); if(!ok)return; auto rain=QInputDialog::getItem(this,"手动天气","降水",{"无降水","有降水"},0,false,&ok); if(ok)weather_.manual(t,rain=="有降水");});

    auto* card = new QFrame; card->setObjectName("card"); page->addWidget(card,1);
    auto* row = new QHBoxLayout(card); row->setContentsMargins(10,10,12,10); row->setSpacing(12);
    flatLay_=new EditorialFlatLay(catalog_); flatLay_->setObjectName("todayFlatLay"); row->addWidget(flatLay_,5);
    notes_=new QStackedWidget; notes_->setObjectName("todayNotes"); row->addWidget(notes_,5);
    auto* overview=new QWidget; auto* summary=new QVBoxLayout(overview); summary->setContentsMargins(0,0,0,0); summary->setSpacing(4); notes_->addWidget(overview);
    summary->addWidget(text("LOOK NOTES   /   搭配档案","kicker")); name_=text({},"sectionTitle"); summary->addWidget(name_);
    auto* grid=new QGridLayout; grid->setHorizontalSpacing(12); grid->setVerticalSpacing(3); grid->setColumnStretch(0,1); grid->setColumnStretch(1,1); summary->addLayout(grid);
    auto entry=[&](int n,const QString& title,const char* id){grid->addWidget(text(title,"kicker"),2*(n/2),n%2); auto* label=text({},id); grid->addWidget(label,2*(n/2)+1,n%2,Qt::AlignTop); return label;};
    colorAnalysis_=entry(0,"色彩","todayColorAnalysis"); shape_=entry(1,"廓形","todaySilhouette"); reason_=entry(2,"天气","todayLookReason"); scene_=entry(3,"场景","todaySceneAnalysis");
    missing_=text({},"todayMissing"); origin_=text({},"todaySource"); summary->addWidget(missing_); summary->addWidget(origin_); summary->addStretch(); summary->addWidget(text("点选平铺单品，查看资料或替换。","muted"));
    auto* inspector=new QWidget; auto* inspect=new QVBoxLayout(inspector); inspect->setContentsMargins(0,0,0,0); notes_->addWidget(inspector);
    auto* head=new QHBoxLayout; head->addWidget(text("ITEM NOTES   /   单品档案","kicker"),1); auto* close=button("返回搭配档案","todayClearSelection"); head->addWidget(close); inspect->addLayout(head);
    pieceImage_=text({},"todayPieceImage"); pieceImage_->setAlignment(Qt::AlignCenter); inspect->addWidget(pieceImage_);
    pieceName_=text({},"todayPieceName"); pieceInfo_=text({},"todayPieceInfo"); inspect->addWidget(pieceName_); inspect->addWidget(pieceInfo_);
    auto* swap=new QHBoxLayout; candidates_=new QComboBox; candidates_->setObjectName("todayReplacementCandidates"); candidates_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon); swap->addWidget(candidates_,1);
    replace_=button("替换","todayReplacePiece"); swap->addWidget(replace_); inspect->addLayout(swap);
    auto* open=button("在衣橱中查看","todayOpenPiece"); inspect->addWidget(open);
    auto* accFavorite=button("收藏配饰","todayFavoriteAccessory"); accFavorite->setCheckable(true); inspect->addWidget(accFavorite); inspect->addStretch();
    connect(accFavorite,&QPushButton::clicked,this,[this,accFavorite](bool on){auto s=settings(); auto saved=s.value("today/favoriteAccessoryIds").toStringList(); saved.removeAll(selected_); if(on)saved<<selected_; s.setValue("today/favoriteAccessoryIds",saved); accFavorite->setText(on?"已收藏配饰":"收藏配饰");});
    pieces_=new QListWidget; pieces_->setObjectName("todayPieceList"); pieces_->setViewMode(QListView::IconMode); pieces_->setMovement(QListView::Static); pieces_->setIconSize(QSize(32,32)); pieces_->setFixedHeight(74); pieces_->hide(); page->addWidget(pieces_);
    auto* nav=new QHBoxLayout; page->addLayout(nav); choices_=new QComboBox; choices_->setObjectName("todayOutfitIndex"); nav->addWidget(choices_,1); next_=button("换一套","todayNextOutfit"); nav->addWidget(next_); auto* regen=button("重新生成","todayRegenerate"); nav->addWidget(regen);
    contents_=button("单品清单","todayPieceListToggle"); contents_->setCheckable(true); nav->addWidget(contents_); favorite_=button("收藏","todayFavoriteOutfit"); favorite_->setCheckable(true); nav->addWidget(favorite_);
    edit_=button("编辑搭配","todayEditOutfit"); nav->addWidget(edit_); calendar_=button("保存到日历…","todayCalendar"); nav->addWidget(calendar_);
    connect(contents_,&QPushButton::toggled,pieces_,&QWidget::setVisible);
    connect(pieces_,&QListWidget::itemClicked,this,[this](QListWidgetItem* item){flatLay_->selectGarment(item->data(Qt::UserRole).toString());});
    connect(flatLay_,&EditorialFlatLay::selectionChanged,this,&TodayPage::showPiece);
    connect(close,&QPushButton::clicked,this,[this]{flatLay_->selectGarment({}); showPiece({});});
    connect(open,&QPushButton::clicked,this,[this]{if(catalog_.find(selected_))emit viewGarmentRequested(selected_);});
    connect(replace_,&QPushButton::clicked,this,[this]{const QString candidate=candidates_->currentData().toString(); const int pos=ids_.indexOf(selected_); const auto* old=catalog_.find(selected_); const auto* fresh=catalog_.find(candidate);
        if(pos<0 || !old || !fresh || old->category!=fresh->category || ids_.contains(candidate)) return;
        ids_[pos]=candidate; displayed_=evaluateTodayOutfit(catalog_,weather_.current,occasion_->currentText(),styleFilter(),ids_); refresh(); flatLay_->selectGarment(candidate); showPiece(candidate);});
    connect(next_,&QPushButton::clicked,this,[this]{for(int step=1;step<=looks_.size();++step){int n=(current_+step)%looks_.size(); if(identity(looks_[n].items)!=identity(ids_)){loadLook(n);break;}}});
    connect(regen,&QPushButton::clicked,this,[this]{auto previous=identity(ids_); int last=current_; rebuild(false); if(identity(ids_)==previous || last>=0){for(int step=1;step<=looks_.size();++step){int n=(last+step)%looks_.size(); if(identity(looks_[n].items)!=previous){loadLook(n);break;}}}});
    connect(choices_,&QComboBox::activated,this,&TodayPage::loadLook);
    connect(favorite_,&QPushButton::clicked,this,[this](bool on){auto s=settings(); const auto keys=favorite_->property("favoriteKeys").toStringList(); if(on)s.setValue(keys.first(),ids_); else for(const QString& key:keys)s.remove(key); favorite_->setText(on?"已收藏":"收藏");});
    connect(edit_,&QPushButton::clicked,this,[this]{if(!ids_.isEmpty())emit editRequested(ids_);});
    connect(calendar_,&QPushButton::clicked,this,[this]{if(calendar_->isEnabled())emit calendarSaveRequested(name_->text(),ids_);});
    connect(occasion_,&QComboBox::currentIndexChanged,this,[this]{rebuild(false);}); connect(style_,&QComboBox::currentIndexChanged,this,[this]{rebuild(false);});
    connect(&weather_,&WeatherService::changed,this,[this,updateWeather]{updateWeather(); rebuild(false);});
    rebuild(false); if(!city_.isEmpty())weather_.request(latitude_,longitude_,city_);
}

QString TodayPage::styleFilter() const { return style_->currentIndex()?style_->currentText():QString(); }
void TodayPage::refreshInventory() { rebuild(true); }
void TodayPage::rebuild(bool preserve) {
    const bool hadLook=current_>=0 && current_<looks_.size();
    const auto base=hadLook?identity(looks_[current_].items):QStringList(); const auto edited=ids_;
    looks_=todayOutfits(catalog_,weather_.current,occasion_->currentText(),styleFilter());
    QSet<QStringList> seen; looks_.erase(std::remove_if(looks_.begin(),looks_.end(),[&](const Outfit& o){auto key=identity(o.items); if(seen.contains(key))return true; seen.insert(key); return false;}),looks_.end());
    choices_->clear(); int pick=looks_.isEmpty()?-1:0; bool found=false;
    for(int n=0;n<looks_.size();++n){choices_->addItem(QString("方案 %1 · %2").arg(n+1).arg(looks_[n].name)); if(preserve && hadLook && identity(looks_[n].items)==base){pick=n;found=true;}}
    loadLook(pick);
    if(found && identity(edited)!=base && std::all_of(edited.cbegin(),edited.cend(),[this](const QString& id){return catalog_.find(id)!=nullptr;})) {
        ids_=edited; displayed_=evaluateTodayOutfit(catalog_,weather_.current,occasion_->currentText(),styleFilter(),ids_); refresh();
    }
}
void TodayPage::loadLook(int index) {
    current_=index>=0 && index<looks_.size()?index:-1; choices_->setCurrentIndex(current_);
    displayed_=current_>=0?looks_[current_]:evaluateTodayOutfit(catalog_,weather_.current,occasion_->currentText(),styleFilter(),{}); ids_=displayed_.items; refresh();
}
void TodayPage::showPiece(const QString& id) {
    const auto* g=ids_.contains(id)?catalog_.find(id):nullptr; selected_=g?id:QString(); notes_->setCurrentIndex(g?1:0); candidates_->clear(); if(!g){pieces_->clearSelection();return;}
    pieceName_->setText(g->name); pieceInfo_->setText(info(*g)); pieceImage_->setPixmap(catalog_.pixmap(*g,QSize(120,84)));
    for(const auto& item:catalog_.garments) if(item.category==g->category && !ids_.contains(item.id)) candidates_->addItem(item.name,item.id);
    const bool can=candidates_->count()>0; if(!can)candidates_->addItem("暂无其他同类单品"); candidates_->setEnabled(can); replace_->setEnabled(can);
    auto* fav=findChild<QPushButton*>("todayFavoriteAccessory"); fav->setVisible(g->category=="配饰"); bool saved=settings().value("today/favoriteAccessoryIds").toStringList().contains(id); fav->setChecked(saved); fav->setText(saved?"已收藏配饰":"收藏配饰");
    for(int i=0;i<pieces_->count();++i)if(pieces_->item(i)->data(Qt::UserRole)==id)pieces_->setCurrentRow(i);
}
void TodayPage::refresh() {
    pieces_->clear(); showPiece({}); flatLay_->setOutfit(ids_,displayed_.tags,displayed_.scene); flatLay_->selectGarment({});
    QStringList colors, fits, matches; int unknown=0, personal=0;
    for(const QString& id:ids_) if(const auto* g=catalog_.find(id)) {
        if(catalog_.isPersonal(id))++personal;
        if(g->color.trimmed().isEmpty())++unknown; else colors<<g->color.trimmed();
        QStringList traits=g->styleTags; traits<<g->subcategory<<g->name;
        for(const auto& word:QStringList{"宽松","修身","直筒","阔腿","收腰","短款","长款","紧身","廓形"}) if(traits.join(' ').contains(word)) fits<<word;
        if(g->styleTags.contains(occasion_->currentText()))matches<<g->name;
        auto* entry=new QListWidgetItem(QIcon(catalog_.pixmap(*g,QSize(64,64))),g->name,pieces_); entry->setData(Qt::UserRole,id); entry->setToolTip(info(*g));
    }
    const auto fullColors=colors; colors.removeDuplicates(); fits.removeDuplicates();
    colorAnalysis_->setText(colors.isEmpty()?QString("未记录颜色，无法判断。"):colors.mid(0,3).join("、")+(colors.size()>3?QString("等 %1 色").arg(colors.size()):QString())+(fullColors.size()>colors.size()?" · 同色呼应":"")+(unknown?"（部分未填）":""));
    shape_->setText(fits.isEmpty()?QString("未记录版型，无法判断。"):"版型线索："+fits.mid(0,3).join("、"));
    scene_->setText(matches.isEmpty()?occasion_->currentText()+" · 未找到对应单品标签。":occasion_->currentText()+" · "+matches.first()+"有对应标签。");
    QString weatherLine, missingLine;
    for(auto line:displayed_.reason.split('\n',Qt::SkipEmptyParts)){line=line.trimmed(); if(line.startsWith("缺少："))missingLine=line; else if(weatherLine.isEmpty())weatherLine=line.startsWith("天气：")?line.mid(3):line;}
    reason_->setText(weatherLine.isEmpty()?(weather_.current.valid?QString("体感 %1°C；单品适配依据未提供。").arg(weather_.current.feels):QString("天气未知，暂不判断适配。")):weatherLine); reason_->setToolTip(displayed_.reason);
    missing_->setText(missingLine.isEmpty()?(ids_.isEmpty()?QString("缺少：暂无可用单品"):QString("缺少：无（必需类别已覆盖）")):missingLine); missing_->setToolTip(displayed_.reason);
    origin_->setText(QString("来源：%1").arg(ids_.isEmpty()?QString("暂无组合"):personal==ids_.size()?QString("个人衣橱"):personal?QString("个人衣橱 %1 件 · 内置示例 %2 件").arg(personal).arg(ids_.size()-personal):QString("内置示例衣物")));
    name_->setText(ids_.isEmpty()?QString("暂无可用搭配"):displayed_.name); edition_->setText(QString("THE DAILY EDIT   /   %1 套").arg(looks_.size()));
    QStringList keys{"today/outfits/ids/"+fingerprint(identity(ids_))}; const auto hash=fingerprint(ids_); keys<<"today/outfits/personal/"+hash<<"today/outfits/example/"+hash;
    auto prefs=settings(); for(const auto& key:prefs.allKeys()) if(key.startsWith("today/outfits/") && !keys.contains(key) && identity(prefs.value(key).toStringList())==identity(ids_)) keys<<key;
    favorite_->setProperty("favoriteKeys",keys); favorite_->setProperty("favoriteKey",keys.first()); favorite_->setChecked(!ids_.isEmpty() && std::any_of(keys.cbegin(),keys.cend(),[&](const QString& key){return prefs.contains(key);})); favorite_->setText(favorite_->isChecked()?"已收藏":"收藏");
    favorite_->setEnabled(!ids_.isEmpty()); edit_->setEnabled(!ids_.isEmpty()); contents_->setEnabled(!ids_.isEmpty()); calendar_->setEnabled(!ids_.isEmpty()); calendar_->setToolTip("将当前组合作为搭配存档，不记为实际穿着。");
    next_->setEnabled(std::any_of(looks_.cbegin(),looks_.cend(),[this](const Outfit& o){return identity(o.items)!=identity(ids_);}));
}
