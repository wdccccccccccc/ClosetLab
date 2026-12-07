#include "TodayPage.h"
#include "widgets/EditorialFlatLay.h"
#include <QComboBox>
#include <QFrame>
#include <QInputDialog>
#include "widgets/CityPicker.h"
#include <QPainter>
#include <QMap>
#include <QPainterPath>
#include <QSignalBlocker>
#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QScrollArea>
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
bool hasWeatherPiece(const Catalog& catalog,const QStringList& ids,const Weather& weather) {
    return weather.valid && std::any_of(ids.cbegin(),ids.cend(),[&](const QString& id){const auto* g=catalog.find(id); return g && catalog.isPersonal(id) && (g->category=="上衣" || g->category=="连衣裙" || g->category=="外套" || g->category=="下装" || (g->category=="鞋履" && weather.conditions().rain));});
}
QPixmap weatherSymbol(const Weather& w, qreal scale) {
    QPixmap image(QSize(48,48)*scale); image.setDevicePixelRatio(scale); image.fill(Qt::transparent);
    QPainter p(&image); p.setRenderHint(QPainter::Antialiasing); p.setPen(QPen(QColor("#476478"),2,Qt::SolidLine,Qt::RoundCap));
    if (!w.valid) {p.drawEllipse(QRectF(10,10,28,28)); p.drawText(QRect(10,10,28,28),Qt::AlignCenter,"?"); return image;}
    if (!w.wet() && w.code<0) {p.drawLine(24,10,24,29); p.drawEllipse(QRectF(19,29,10,10)); p.drawRoundedRect(QRectF(21,7,6,25),3,3); return image;}
    if (!w.wet() && w.conditions().windy) {
        for(int y:{15,23,31}) {QPainterPath gust; gust.moveTo(6,y); gust.lineTo(31,y); gust.cubicTo(42,y,38,y-10,33,y-6); p.drawPath(gust);} return image;
    }
    if (!w.wet() && w.code<=1) {
        p.setBrush(QColor("#ebb45c")); p.drawEllipse(QRectF(15,15,18,18)); p.translate(24,24);
        for(int i=0;i<8;++i){p.drawLine(0,-14,0,-18); p.rotate(45);} return image;
    }
    QPainterPath cloud; cloud.moveTo(10,30); cloud.cubicTo(1,29,5,17,13,18); cloud.cubicTo(15,5,32,7,33,19); cloud.cubicTo(45,17,46,31,35,31); cloud.closeSubpath(); p.setBrush(QColor("#c7d8e1")); p.drawPath(cloud);
    if(w.code>=95) {QPainterPath bolt; bolt.moveTo(25,32); bolt.lineTo(20,38); bolt.lineTo(25,38); bolt.lineTo(21,44); p.drawPath(bolt);}
    else if ((w.code>=71 && w.code<=77) || w.code==85 || w.code==86) for(int x:{14,23,32}) {p.drawLine(x-2,35,x+2,39); p.drawLine(x+2,35,x-2,39);}
    else if(w.wet()) for(int x:{14,23,32}) p.drawLine(x,35,x-2,40);
    return image;
}
QPixmap metricIcon(int kind, qreal scale) {
    QPixmap icon(QSize(20,20)*scale); icon.setDevicePixelRatio(scale); icon.fill(Qt::transparent);
    QPainter p(&icon); p.setRenderHint(QPainter::Antialiasing); p.setPen(QPen(QColor("#516e78"),1.6,Qt::SolidLine,Qt::RoundCap));
    if (kind==0) {p.drawRoundedRect(QRectF(8,2,4,12),2,2); p.setBrush(QColor("#d99f68")); p.drawEllipse(QRectF(7,12,6,6));}
    else if (kind==1) {for (int y:{7,12,16}) {QPainterPath path; path.moveTo(2,y); path.lineTo(13,y); path.cubicTo(18,y,17,y-5,14,y-4); p.drawPath(path);}}
    else {QPainterPath drop; drop.moveTo(10,2); drop.cubicTo(8,6,4,10,4,13); drop.cubicTo(4,20,16,20,16,13); drop.cubicTo(16,10,12,6,10,2); p.setBrush(QColor("#c7d8e1")); p.drawPath(drop);}
    return icon;
}
const char* favoriteKey = "today/favoriteAccessoryIds";
QSettings accessorySettings() {
    return QSettings(QSettings::defaultFormat(), QSettings::UserScope,
                     QStringLiteral("ClosetLab"), QStringLiteral("ClosetLab"));
}
}

TodayPage::TodayPage(const Catalog& catalog, QWidget* parent)
    : QWidget(parent), catalog_(catalog), weather_(this) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    auto* scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto* body = new QWidget;
    auto* page = new QVBoxLayout(body);
    page->setContentsMargins(20, 14, 20, 16);
    page->setSpacing(8);
    auto* masthead = new QHBoxLayout;
    masthead->addWidget(text(QStringLiteral("今日穿搭手记"), "pageTitle"));
    masthead->addStretch();
    masthead->addWidget(text(QStringLiteral("THE DAILY EDIT"), "kicker"));
    edition_ = text({}, "kicker");
    masthead->addWidget(edition_);
    page->addLayout(masthead);
    auto* conditions = new QHBoxLayout;
    auto settings=accessorySettings(); city_=settings.value("today/city").toString(); latitude_=settings.value("today/latitude").toDouble(); longitude_=settings.value("today/longitude").toDouble();
    auto* location=button(city_.isEmpty()?QString("选择城市…"):city_,"todayLocation");
    auto* fetch=button("更新实况","todayFetchWeather"); auto* manual=button("手动条件","todayManualWeather");
    occasion_=new QComboBox; occasion_->addItems({"日常","通勤","运动","旅行","约会"}); style_=new QComboBox; style_->addItems({"不限风格","简约","休闲","复古","运动"});
    conditions->addWidget(location); conditions->addWidget(fetch); conditions->addWidget(manual); conditions->addStretch(); conditions->addWidget(text("场景")); conditions->addWidget(occasion_); conditions->addWidget(text("风格")); conditions->addWidget(style_); page->addLayout(conditions);
    auto* weatherCard=new QFrame; weatherCard->setObjectName("todayWeatherCard");
    weatherCard->setStyleSheet("QFrame#todayWeatherCard{background:#edf2ef;border:1px solid #cdd8d2;border-radius:9px;} QLabel{background:transparent;color:#314d50;} QLabel#todayTemperature{font-size:36px;font-weight:bold;} QLabel#todayWeather{font-size:16px;font-weight:bold;} QLabel#todayWeatherSource{font-size:12px;color:#586863;} QLabel#todayWeatherAdvice{font-weight:bold;color:#314c43;}");
    auto* weatherLayout=new QVBoxLayout(weatherCard); weatherLayout->setContentsMargins(16,9,16,9); weatherLayout->setSpacing(5);
    auto* weatherRow=new QHBoxLayout; weatherLayout->addLayout(weatherRow);
    auto* icon=text({},"todayWeatherIcon"); auto* temp=text({},"todayTemperature"); temp->setWordWrap(false); weatherRow->addWidget(icon); weatherRow->addWidget(temp);
    auto* cityColumn=new QVBoxLayout; cityColumn->setSpacing(0); auto* cityStatus=text({},"todayWeather"); auto* range=text({}); cityColumn->addWidget(cityStatus); cityColumn->addWidget(range); weatherRow->addLayout(cityColumn,1);
    auto* source=text({},"todayWeatherSource"); weatherRow->addWidget(source);
    auto* metrics=new QHBoxLayout; weatherLayout->addLayout(metrics); QLabel* values[3];
    for(int i=0;i<3;++i){auto* glyph=text({}); glyph->setPixmap(metricIcon(i,devicePixelRatioF())); metrics->addWidget(glyph); values[i]=text({}); metrics->addWidget(values[i]); metrics->addSpacing(14);} metrics->addStretch();
    auto* advice=text({},"todayWeatherAdvice"); weatherLayout->addWidget(advice); page->addWidget(weatherCard);
    auto updateWeather=[=]{const auto& w=weather_.current; auto val=[&](std::optional<double> n,QString unit){return w.valid && n ? QString::number(*n)+unit : QString("—");};
        icon->setPixmap(weatherSymbol(w,devicePixelRatioF())); temp->setText(val(w.temperature,"°C"));
        cityStatus->setText((w.place.isEmpty()?QString("未选城市"):w.place.section(" (",0,0))+"  /  "+w.conditionName());
        range->setText("最高 "+val(w.dailyMax,"°")+"   最低 "+val(w.dailyMin,"°")); source->setText(w.source=="Open-Meteo"?QString("实况 · Open-Meteo"):w.source); source->setToolTip(w.description());
        values[0]->setText("体感  "+val(w.feels,"°C")); values[1]->setText("风速  "+val(w.windSpeed," km/h")); values[2]->setText("今日降水概率  "+val(w.rainProbability,"%")); advice->setText(w.advice());};
    updateWeather();
    auto choose=[this,location]{QString city=city_; double lat=latitude_,lon=longitude_; if(!CityPicker::choose(this,city,lat,lon)) return;
        city_=city; latitude_=lat; longitude_=lon; location->setText(city); auto s=accessorySettings(); s.setValue("today/city",city); s.setValue("today/latitude",lat); s.setValue("today/longitude",lon); weather_.request(lat,lon,city);};
    connect(location,&QPushButton::clicked,this,choose); connect(fetch,&QPushButton::clicked,this,[this,choose]{if(city_.isEmpty()) choose(); else weather_.request(latitude_,longitude_,city_);});
    connect(manual,&QPushButton::clicked,this,[this]{bool ok=false; double t=QInputDialog::getDouble(this,"手动天气","体感温度 (°C)",20,-70,60,1,&ok); if(!ok)return; auto rain=QInputDialog::getItem(this,"手动天气","降水",{"无降水","有降水"},0,false,&ok); if(ok)weather_.manual(t,rain=="有降水");});
    auto* card = new QFrame;
    card->setObjectName(QStringLiteral("card"));
    auto* row = new QHBoxLayout(card);
    row->setContentsMargins(12, 12, 16, 12);
    row->setSpacing(16);
    flatLay_ = new EditorialFlatLay(catalog_);
    flatLay_->setObjectName(QStringLiteral("todayFlatLay"));
    row->addWidget(flatLay_, 5);
    auto* details = new QVBoxLayout;
    notes_ = new QStackedWidget;
    auto* overview = new QWidget;
    auto* summary = new QVBoxLayout(overview);
    summary->setContentsMargins(0,0,0,0);
    summary->addWidget(text(QStringLiteral("LOOK NOTES   /   搭配档案"), "kicker"));
    name_ = text({}, "sectionTitle"); tags_ = text({}, "kicker"); scene_ = text({}, "muted"); reason_ = text({}, "todayLookReason");
    for (auto* label : {name_, tags_, scene_}) summary->addWidget(label);
    auto* analysis=new QScrollArea; analysis->setObjectName("todayAnalysis"); analysis->setWidgetResizable(true); analysis->setFrameShape(QFrame::NoFrame); analysis->setMinimumHeight(120);
    auto* sections=new QWidget; auto* analysisLayout=new QVBoxLayout(sections); analysisLayout->setContentsMargins(0,2,8,4);
    analysisLayout->addWidget(text("搭配依据","kicker")); analysisLayout->addWidget(reason_);
    analysisLayout->addWidget(text("色彩分析","kicker")); colorAnalysis_=text({},"todayColorAnalysis"); analysisLayout->addWidget(colorAnalysis_);
    analysisLayout->addWidget(text("天气规则","kicker")); analysisLayout->addWidget(text("体感 ≤14°C 优先保暖，≤8°C 查找三层；≥25°C 优先轻薄。昼夜温差 ≥10°C 备可穿脱外层；风速 ≥25 km/h 查找防风依据；有降水或降水概率 ≥60% 查找防水鞋和外套。缺少适用单品时留空。","todayRuleHint"));
    analysisLayout->addStretch(); analysis->setWidget(sections); summary->addWidget(analysis,1);
    summary->addWidget(text(QStringLiteral("点选平铺单品，查看或替换。"), "muted"));
    notes_->addWidget(overview);
    auto* inspector = new QWidget;
    auto* inspect = new QVBoxLayout(inspector);
    inspect->setContentsMargins(0,0,0,0);
    auto* head = new QHBoxLayout;
    head->addWidget(text(QStringLiteral("ITEM NOTES   /   单品档案"), "kicker"),1);
    auto* close = button(QStringLiteral("清空选择"), "todayClearSelection"); head->addWidget(close); inspect->addLayout(head);
    pieceImage_ = text({}, "todayPieceImage"); pieceImage_->setAlignment(Qt::AlignCenter); inspect->addWidget(pieceImage_);
    pieceName_ = text({}, "todayPieceName"); pieceInfo_ = text({}, "todayPieceInfo");
    inspect->addWidget(pieceName_); inspect->addWidget(pieceInfo_);
    auto* swap = new QHBoxLayout;
    candidates_ = new QComboBox; candidates_->setObjectName(QStringLiteral("todayReplacementCandidates"));
    candidates_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    swap->addWidget(candidates_,1); replace_ = button(QStringLiteral("替换"), "todayReplacePiece"); swap->addWidget(replace_); inspect->addLayout(swap);
    auto* open = button(QStringLiteral("在衣橱中查看"), "todayOpenPiece"); inspect->addWidget(open);
    notes_->addWidget(inspector); details->addWidget(notes_,1);
    edit_ = button(QStringLiteral("编辑这套搭配"), "todayEditOutfit"); details->addWidget(edit_);
    auto* actions = new QHBoxLayout;
    next_ = button(QStringLiteral("换一套"), "todayNextOutfit"); favorite_ = button({}, "todayFavoriteOutfit"); favorite_->setCheckable(true);
    contents_ = button(QStringLiteral("单品清单"), "todayPieceListToggle"); contents_->setCheckable(true);
    for (auto* b : {next_, favorite_, contents_}) actions->addWidget(b);
    details->addLayout(actions); row->addLayout(details,3); page->addWidget(card,1);
    pieces_ = new QListWidget; pieces_->setObjectName(QStringLiteral("todayPieceList")); pieces_->setViewMode(QListView::IconMode);
    pieces_->setMovement(QListView::Static); pieces_->setResizeMode(QListView::Adjust); pieces_->setIconSize(QSize(40,40)); pieces_->setFixedHeight(82); contents_->setChecked(true); details->insertWidget(1,pieces_);
    calendar_=button("保存到日历…","todayCalendar"); details->addWidget(calendar_); connect(calendar_,&QPushButton::clicked,this,[this]{if(current_<0 && !ids_.isEmpty()) emit calendarSaveRequested(name_->text(),ids_);});
    connect(contents_, &QPushButton::toggled, pieces_, &QWidget::setVisible);
    connect(pieces_, &QListWidget::itemClicked, this, [this](QListWidgetItem* item){flatLay_->selectGarment(item->data(Qt::UserRole).toString());});
    connect(flatLay_, &EditorialFlatLay::selectionChanged, this, &TodayPage::showPiece);
    connect(close, &QPushButton::clicked, this, [this]{flatLay_->selectGarment({}); showPiece({});});
    connect(open, &QPushButton::clicked, this, [this]{if (catalog_.find(selected_)) emit viewGarmentRequested(selected_);});
    connect(replace_, &QPushButton::clicked, this, [this]{
        const QString candidate = candidates_->currentData().toString();
        int pos = ids_.indexOf(selected_);
        const auto* old = catalog_.find(selected_); const auto* fresh = catalog_.find(candidate);
        if (pos < 0 || !old || !fresh || old->category != fresh->category || ids_.contains(candidate) || (current_<0 && !catalog_.isPersonal(candidate))) return;
        ids_[pos] = candidate; refresh(); flatLay_->selectGarment(candidate); showPiece(candidate);
    });
    connect(next_, &QPushButton::clicked, this, [this]{if(current_<0){++variant_; loadLook(-1);} else if (!catalog_.outfits.isEmpty()) loadLook((current_+1)%catalog_.outfits.size());});
    connect(favorite_, &QPushButton::clicked, this, [this](bool checked){
        auto settings=accessorySettings(); const auto key=favorite_->property("favoriteKey").toString();
        if (checked) settings.setValue(key,ids_); else settings.remove(key);
        favorite_->setText(checked ? QStringLiteral("已收藏") : QStringLiteral("收藏"));
    });
    connect(edit_, &QPushButton::clicked, this, [this]{if (!ids_.isEmpty()) emit editRequested(ids_);});

    auto* accCard = new QFrame; accCard->setObjectName(QStringLiteral("card")); auto* acc = new QVBoxLayout(accCard);
    acc->setContentsMargins(14,10,14,10); acc->setSpacing(5);
    accTitle_=text({},"sectionTitle"); acc->addWidget(accTitle_);
    auto* accRow = new QHBoxLayout; accImage_ = text({}, "todayAccessoryImage"); accImage_->setFixedSize(76,72); accImage_->setAlignment(Qt::AlignCenter); accRow->addWidget(accImage_);
    auto* copy = new QVBoxLayout; accName_ = text({}, "todayAccessoryName"); accReason_ = text({}, "todayAccessoryReason"); accInfo_ = text({}, "todayAccessoryInfo");
    for (auto* label : {accName_,accReason_,accInfo_}) copy->addWidget(label);
    accRow->addLayout(copy,1); acc->addLayout(accRow);
    auto* shortcuts = new QHBoxLayout; shortcuts->addStretch(); accNext_ = button(QStringLiteral("换一件"), "todayNextAccessory"); accView_ = button(QStringLiteral("查看详情"), "todayViewAccessory"); accView_->setCheckable(true);
    accOpen_ = button(QStringLiteral("前往衣橱"), "todayOpenAccessory"); accFavorite_ = button({}, "todayFavoriteAccessory"); accFavorite_->setCheckable(true);
    for (auto* b : {accNext_, accView_, accOpen_, accFavorite_}) shortcuts->addWidget(b);
    acc->addLayout(shortcuts); page->addWidget(accCard);
    connect(accView_, &QPushButton::toggled, accInfo_, &QWidget::setVisible);
    connect(accOpen_, &QPushButton::clicked, this, [this]{if (catalog_.find(accessory_)) emit viewGarmentRequested(accessory_);});
    connect(accNext_, &QPushButton::clicked, this, [this]{refreshAccessories(true);});
    connect(accFavorite_, &QPushButton::clicked, this, [this](bool on){
        if (!catalog_.find(accessory_)) return;
        auto settings = accessorySettings(); auto saved = settings.value(favoriteKey).toStringList(); saved.removeAll(accessory_);
        if (on) saved.append(accessory_);
        settings.setValue(favoriteKey,saved); accFavorite_->setText(on ? QStringLiteral("已收藏配饰") : QStringLiteral("收藏配饰"));
    });
    alternatives_ = new QHBoxLayout; page->addLayout(alternatives_);
    scroll->setWidget(body); root->addWidget(scroll);
    auto rebuild=[this]{ variant_=0; auto outfit=todayPersonalOutfit(catalog_,weather_.current,occasion_->currentText(),style_->currentText());
        const bool suitable=weather_.current.valid?hasWeatherPiece(catalog_,outfit.items,weather_.current):!outfit.items.isEmpty();
        loadLook(suitable || catalog_.outfits.isEmpty() ? -1 : qMax(0,current_)); };
    connect(occasion_,&QComboBox::currentIndexChanged,this,rebuild); connect(style_,&QComboBox::currentIndexChanged,this,rebuild);
    connect(&weather_,&WeatherService::changed,this,[this,rebuild,updateWeather]{updateWeather(); if(weather_.current.valid) rebuild(); else refreshInventory();});
    loadLook(catalog_.outfits.isEmpty() ? -1 : 0);
    if(!city_.isEmpty()) weather_.request(latitude_,longitude_,city_);
}

void TodayPage::showPiece(const QString& id) {
    const auto* garment = ids_.contains(id) ? catalog_.find(id) : nullptr;
    selected_ = garment ? id : QString();
    notes_->setCurrentIndex(garment ? 1 : 0);
    candidates_->clear();
    if (!garment) { pieces_->clearSelection(); return; }
    pieceName_->setText(garment->name); pieceInfo_->setText(info(*garment)); pieceImage_->setPixmap(catalog_.pixmap(*garment,QSize(140,96)));
    for (const auto& g : catalog_.garments) if ((current_>=0 || catalog_.isPersonal(g.id)) && g.category == garment->category && !ids_.contains(g.id)) candidates_->addItem(g.name,g.id);
    bool canReplace = candidates_->count() > 0;
    if (!canReplace) candidates_->addItem(QStringLiteral("暂无其他同类单品"));
    candidates_->setEnabled(canReplace); replace_->setEnabled(canReplace);
    for (int i=0;i<pieces_->count();++i) if (pieces_->item(i)->data(Qt::UserRole)==id) pieces_->setCurrentRow(i);
}

void TodayPage::loadLook(int index) {
    current_ = index; originalIds_.clear(); ids_.clear();
    accessory_.clear(); seenAccessories_.clear(); refreshInventory();
}

void TodayPage::refreshInventory() {
    if (current_ >= catalog_.outfits.size()) { current_=catalog_.outfits.isEmpty()?-1:0; originalIds_.clear(); ids_.clear(); }
    personal_=todayPersonalOutfit(catalog_,weather_.current,occasion_->currentText(),style_->currentIndex()?style_->currentText():QString(),variant_);
    const QStringList source = current_<0 ? personal_.items : current_ < catalog_.outfits.size() ? catalog_.outfits.at(current_).items : QStringList();
    if (source != originalIds_) { originalIds_=source; ids_=source; }
    ids_.erase(std::remove_if(ids_.begin(),ids_.end(),[this](const QString& id){return !catalog_.find(id);}),ids_.end());
    refresh();
}

void TodayPage::refresh() {
    pieces_->clear(); showPiece({});
    while (auto* item = alternatives_->takeAt(0)) { if (auto* w=item->widget()) {w->hide();w->deleteLater();} delete item; }
    const bool available = current_ < catalog_.outfits.size();
    auto fingerprint=QCryptographicHash::hash(QJsonDocument(QJsonArray::fromStringList(ids_)).toJson(QJsonDocument::Compact),QCryptographicHash::Sha256).toHex();
    const auto key=QString("today/outfits/%1/%2").arg(current_<0?"personal":"example",QString::fromLatin1(fingerprint)); favorite_->setProperty("favoriteKey",key);
    favorite_->setEnabled(!ids_.isEmpty()); favorite_->setChecked(!ids_.isEmpty() && accessorySettings().contains(key)); favorite_->setText(favorite_->isChecked()?QStringLiteral("已收藏"):QStringLiteral("收藏")); calendar_->setEnabled(current_<0 && !ids_.isEmpty());
    edit_->setEnabled(!ids_.isEmpty()); contents_->setEnabled(!ids_.isEmpty()); next_->setEnabled(current_>=0?catalog_.outfits.size()>1:todayPersonalOutfit(catalog_,weather_.current,occasion_->currentText(),style_->currentIndex()?style_->currentText():QString(),variant_+1).items!=originalIds_);
    const bool weatherMatched=hasWeatherPiece(catalog_,ids_,weather_.current);
    edition_->setText(current_<0?(weatherMatched && ids_==originalIds_?QString("个人衣橱 · 天气推荐"):QString("个人衣橱")):QStringLiteral("示例  %1 / %2").arg(available?current_+1:0).arg(catalog_.outfits.size()));
    if (available) {
        const auto& o = current_<0 ? personal_ : catalog_.outfits.at(current_); name_->setText(o.name); tags_->setText(o.tags.join(QStringLiteral("   /   "))); scene_->setText(o.scene);
        QStringList names; QMap<QString,QStringList> palette; int unknown=0;
        for (const auto& id: ids_) if (const auto* g=catalog_.find(id)) {
            if(!g->color.trimmed().isEmpty()) palette[g->color.trimmed()]<<g->name; else ++unknown;
            names << g->name; auto* entry = new QListWidgetItem(QIcon(catalog_.pixmap(*g,QSize(72,72))),g->name,pieces_); entry->setData(Qt::UserRole,id); entry->setToolTip(info(*g));
        }
        QString reason=o.reason.isEmpty()?QStringLiteral("尚未填写搭配理由。"):o.reason;
        if (current_>=0 && weather_.current.valid && !hasWeatherPiece(catalog_,personal_.items,weather_.current))
            reason=QString("未找到适用的个人搭配，以下为示例而非天气推荐。\n%1\n%2").arg(personal_.reason.section('\n',0,0),reason);
        if (ids_!=originalIds_) {
            QStringList lines;
            if(current_<0) for(const auto& line:o.reason.split('\n')) if(line.startsWith("缺少：") || line.startsWith("天气未知")) lines<<line;
            lines<<QStringLiteral("手动调整：%1").arg(names.join(QStringLiteral("、"))); reason=lines.join('\n');
        }
        QStringList colorLines; int most=0; for(const auto& members:palette) most=qMax(most,int(members.size()));
        for(auto it=palette.cbegin();it!=palette.cend();++it) {const QString role=it.value().size()==most?QString("主色"):QString("点缀色"); colorLines<<QString("%1 · %2：%3%4").arg(role,it.key(),it.value().join("、"),it.value().size()>1?QString("（同色呼应）"):QString());}
        if(unknown) colorLines<<QString("%1 件未填写颜色，不参与分析。").arg(unknown);
        colorAnalysis_->setText(colorLines.isEmpty()?QString("暂无已记录的颜色。"):colorLines.join('\n'));
        reason_->setText(reason);
        flatLay_->setOutfit(ids_,o.tags,o.scene);
    } else {
        name_->setText(QStringLiteral("尚无搭配")); colorAnalysis_->clear(); tags_->clear(); scene_->clear(); reason_->setText(QStringLiteral("添加衣物和搭配后，可在这里查看。")); flatLay_->setOutfit({});
    }
    flatLay_->selectGarment({});
    if(current_>=0){auto* mine=button("我的搭配","todayPersonal"); alternatives_->addWidget(mine); connect(mine,&QPushButton::clicked,this,[this]{loadLook(-1);});}
    if (!catalog_.outfits.isEmpty()) alternatives_->addWidget(text(QStringLiteral("浏览示例"),"kicker"));
    for (int n=0; n<catalog_.outfits.size(); ++n) {
        if(n==current_) continue; auto* b=button(catalog_.outfits.at(n).name,"todayAlternative"); b->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred); alternatives_->addWidget(b,1); connect(b,&QPushButton::clicked,this,[this,n]{loadLook(n);});
    }
    refreshAccessories();
}

void TodayPage::refreshAccessories(bool rotate) {
    accTitle_->setText(current_<0?"Today's Accessories   /   我的配饰":"Example Accessories   /   示例配饰");
    struct Match { QString id, reason; int score; };
    QList<Match> ranked;
    QStringList themes, colors, seasons;
    if (current_ < catalog_.outfits.size()) {
        const auto& o = current_<0 ? personal_ : catalog_.outfits.at(current_); themes=o.tags; themes.append(o.scene);
    }
    for (const auto& id : ids_) if (const auto* g=catalog_.find(id)) {
        if (g->category == QStringLiteral("配饰")) continue;
        themes += g->styleTags; colors << g->color; seasons << g->season;
    }
    for (const auto& g : catalog_.garments) {
        if (g.category != QStringLiteral("配饰") || (current_<0 && !catalog_.isPersonal(g.id))) continue;
        int score = 0; QStringList reasons, common;
        if (ids_.contains(g.id)) { score+=10; reasons << QStringLiteral("已收录在本套搭配中"); }
        for (const auto& tag : g.styleTags) if (!tag.isEmpty() && themes.contains(tag) && !common.contains(tag)) common << tag;
        if (!common.isEmpty()) {score+=4; reasons << QStringLiteral("呼应搭配标签「%1」").arg(common.join(QStringLiteral("、")));}
        if (!g.color.isEmpty() && colors.contains(g.color)) {score+=2; reasons << QStringLiteral("与搭配单品同为%1").arg(g.color);}
        if (!g.season.isEmpty() && seasons.contains(g.season)) {++score; reasons << QStringLiteral("同标为%1").arg(g.season);}
        ranked.append(Match{g.id, reasons.isEmpty()?QStringLiteral("未找到相同的搭配标签、颜色或季节。"):reasons.join(QStringLiteral("；")), score});
    }
    std::stable_sort(ranked.begin(),ranked.end(),[](const Match& a,const Match& b){return a.score>b.score;});
    const Match* pick = ranked.isEmpty()?nullptr:&ranked.first();
    if (rotate && ranked.size()>1) {
        auto next = std::find_if(ranked.cbegin(), ranked.cend(), [this](const Match& m){return m.id!=accessory_ && !seenAccessories_.contains(m.id);});
        if (next==ranked.cend()) {
            seenAccessories_.clear(); seenAccessories_.insert(accessory_);
            next=std::find_if(ranked.cbegin(),ranked.cend(),[this](const Match& m){return m.id!=accessory_;});
        }
        if (next!=ranked.cend()) pick=&*next;
    } else { seenAccessories_.clear(); }
    accessory_=pick?pick->id:QString();
    const auto* g=pick?catalog_.find(accessory_):nullptr;
    accNext_->setEnabled(ranked.size()>1); accNext_->setText(ranked.size()==1?QStringLiteral("仅此一件"):QStringLiteral("换一件"));
    accFavorite_->setEnabled(g!=nullptr); accOpen_->setEnabled(g!=nullptr); accView_->setEnabled(g!=nullptr); accView_->setChecked(false); accInfo_->hide();
    bool saved = g && accessorySettings().value(favoriteKey).toStringList().contains(accessory_); accFavorite_->setChecked(saved); accFavorite_->setText(saved?QStringLiteral("已收藏配饰"):QStringLiteral("收藏配饰"));
    accName_->setProperty("garmentId",accessory_); accReason_->setToolTip(current_<0?"来自个人衣橱":"示例浏览");
    if (!g) { accName_->setText(current_<0?QStringLiteral("个人衣橱中暂无配饰"):QStringLiteral("暂无可浏览配饰")); accReason_->setText(QStringLiteral("包袋与配饰是两个独立类别。")); accImage_->clear(); accInfo_->clear(); return; }
    seenAccessories_.insert(g->id); accName_->setText(g->name); accReason_->setText(pick->reason); accInfo_->setText(info(*g)); accImage_->setPixmap(catalog_.pixmap(*g,accImage_->size()));
}
