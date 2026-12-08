#include "TodayPage.h"
#include "widgets/EditorialFlatLay.h"
#include "widgets/CityPicker.h"
#include <QComboBox>
#include <QFrame>
#include <QTimer>
#include <QMessageBox>
#include <QDialog>
#include <QScrollArea>
#include <QScrollBar>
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
class LookCard final : public QFrame {
public:
    LookCard() { setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed); }
    void fitContents() {
        auto* notes=findChild<QStackedWidget*>("todayNotes");
        if(!notes || !notes->currentWidget()) return;
        const int imageWidth=qRound((width()-34)*5./8);
        const int column=qMax(1,width()-34-imageWidth);
        auto* sidebar=notes->parentWidget()->layout();
        int needed=notes->currentWidget()->layout()->totalHeightForWidth(column);
        for(int i=1;i<sidebar->count();++i) needed+=sidebar->spacing()+sidebar->itemAt(i)->sizeHint().height();
        setFixedHeight(20+qMax(qRound(imageWidth*405./500),needed));
    }
    void resizeEvent(QResizeEvent* event) override { QFrame::resizeEvent(event); fitContents(); }
};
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
    QPixmap image(QSize(38,38)*scale); image.setDevicePixelRatio(scale); image.fill(Qt::transparent);
    QPainter p(&image); p.setRenderHint(QPainter::Antialiasing); p.scale(38./48,38./48); p.setPen(QPen(QColor("#98643e"),2,Qt::SolidLine,Qt::RoundCap));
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
QString recorded(QString value) {
    value=value.trimmed();
    return QStringList{"未知","未标注","未填写","不详","无","—"}.contains(value)?QString():value;
}
QString lookNote(const QList<const Garment*>& pieces) {
    auto name=[](const Garment* g){return g->name.isEmpty()?g->category:g->name;};
    for(int i=0;i<pieces.size();++i) for(int j=i+1;j<pieces.size();++j) {
        const auto *a=pieces[i], *b=pieces[j]; const auto x=recorded(a->color), y=recorded(b->color);
        if(x.isEmpty() || y.isEmpty()) continue;
        if(x==y) return QString("%1与%2都用了%3，两件遥相呼应。").arg(name(a),name(b),x);
        for(QChar hue:QStringLiteral("红橙黄绿青蓝紫棕粉")) if(x.contains(hue) && y.contains(hue))
            return QString("从%1的%2到%3的%4，同一色系换了个调子。").arg(name(a),x,name(b),y);
    }
    for(const auto* g:pieces) {
        if(!QStringList{"上衣","下装","连衣裙","外套"}.contains(g->category)) continue;
        const auto traits=g->styleTags.join(' ')+' '+g->subcategory+' '+g->name;
        for(const auto& cut:QStringList{"直筒","阔腿","收腰","短款","长款","宽松","修身","紧身"})
            if(traits.contains(cut)) return QString("先看%1，%2的线条是这一身的重点。").arg(name(g),cut);
    }
    for(int i=0;i<pieces.size();++i) for(int j=i+1;j<pieces.size();++j) {
        const auto *a=pieces[i], *b=pieces[j]; const auto x=recorded(a->material), y=recorded(b->material);
        if(!x.isEmpty() && !y.isEmpty() && x!=y)
            return QString("%1用%2，%3用%4；变化留给了面料。").arg(name(a),x,name(b),y);
    }
    for(const auto* g:pieces) if(!todayAccessoryGroup(*g).isEmpty()) return QString("把目光移到配饰：%1点了题。").arg(name(g));
    for(const auto* g:pieces) if(!recorded(g->color).isEmpty()) return QString("先记下%1的%2，搭配从这一笔开始。").arg(name(g),recorded(g->color));
    return pieces.isEmpty()?QString("还没有可点评的单品。"):QString("先看%1本身，颜色和剪裁暂不作判断。").arg(name(pieces.first()));
}
}

TodayPage::TodayPage(const Catalog& catalog, QWidget* parent)
    : QWidget(parent), catalog_(catalog), weather_(this) {
    setObjectName("todayPage");
    auto* outer = new QVBoxLayout(this); outer->setContentsMargins(0,0,0,8);
    auto* scroll=new QScrollArea; scroll->setObjectName("todayPageScroll"); scroll->setFrameShape(QFrame::NoFrame); scroll->setWidgetResizable(true); scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff); outer->addWidget(scroll);
    auto* body = new QWidget; scroll->setWidget(body); auto* page = new QVBoxLayout(body); page->setSizeConstraint(QLayout::SetMinAndMaxSize);
    page->setContentsMargins(18,12,18,12); page->setSpacing(7);
    auto* masthead = new QHBoxLayout;
    masthead->addWidget(text("今日穿搭手记","pageTitle")); masthead->addStretch();
    edition_=text({},"kicker"); edition_->setWordWrap(false); masthead->addWidget(edition_); page->addLayout(masthead);
    auto* conditions = new QHBoxLayout;
    auto prefs=settings(); city_=prefs.value("today/city").toString(); latitude_=prefs.value("today/latitude").toDouble(); longitude_=prefs.value("today/longitude").toDouble();
    auto* location=button(city_.isEmpty()?QString("选择城市…"):city_,"todayLocation");
    auto* fetch=button("更新实况","todayFetchWeather"); auto* manual=button("手动条件","todayManualWeather");
    occasion_=new QComboBox; occasion_->addItems({"日常","通勤","运动","旅行","约会"}); style_=new QComboBox; style_->addItems({"不限风格","简约","休闲","复古","运动"});
    conditions->addWidget(location); conditions->addWidget(fetch); conditions->addWidget(manual); conditions->addStretch(); conditions->addWidget(text("场景")); conditions->addWidget(occasion_); conditions->addWidget(text("风格")); conditions->addWidget(style_); page->addLayout(conditions);
    auto* weatherCard=new QFrame; weatherCard->setObjectName("todayWeatherCard"); page->addWidget(weatherCard);
    auto* weatherLayout=new QVBoxLayout(weatherCard); weatherLayout->setContentsMargins(16,8,16,8); weatherLayout->setSpacing(3);
    auto* headline=new QHBoxLayout; headline->setSpacing(12); weatherLayout->addLayout(headline);
    auto* icon=text({},"todayWeatherIcon"); headline->addWidget(icon);
    auto* temp=text({},"todayTemperature"); temp->setWordWrap(false); headline->addWidget(temp);
    auto* locationWeather=new QVBoxLayout; locationWeather->setSpacing(0); headline->addLayout(locationWeather,1);
    auto* date=text({},"kicker"); locationWeather->addWidget(date);
    auto* status=text({},"todayWeather"); locationWeather->addWidget(status);
    auto* source=text({},"todayWeatherSource"); headline->addWidget(source);
    auto* metrics=text({},"todayWeatherMetrics"); weatherLayout->addWidget(metrics);
    auto* advice=text({},"todayWeatherAdvice"); weatherLayout->addWidget(advice);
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

    page->addSpacing(7);
    auto* card = new LookCard; card->setObjectName("card"); page->addWidget(card);
    auto* row = new QHBoxLayout(card); row->setContentsMargins(10,10,12,10); row->setSpacing(12);
    flatLay_=new EditorialFlatLay(catalog_); flatLay_->setObjectName("todayFlatLay"); row->addWidget(flatLay_,5);
    auto* right=new QWidget; right->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred); row->addWidget(right,3); auto* archive=new QVBoxLayout(right); archive->setContentsMargins(0,0,0,0); archive->setSpacing(12);
    notes_=new QStackedWidget; notes_->setObjectName("todayNotes"); archive->addWidget(notes_,1);
    auto* overview=new QWidget; auto* summary=new QVBoxLayout(overview); summary->setContentsMargins(10,6,10,6); summary->setSpacing(2); notes_->addWidget(overview);
    summary->addWidget(text("LOOK NOTES   /   编辑手记","kicker")); name_=text({},"sectionTitle"); summary->addWidget(name_);
    colorAnalysis_=text({},"todayColorAnalysis"); summary->addWidget(colorAnalysis_);
    shape_=text({},"todaySilhouette"); summary->addWidget(shape_);
    reason_=text({},"todayLookReason"); summary->addWidget(reason_);
    missing_=text({},"todayMissing"); summary->addWidget(missing_);
    auto* credit=new QHBoxLayout; scene_=text({},"todaySceneAnalysis"); origin_=text({},"todaySource"); credit->addWidget(scene_); credit->addWidget(origin_); summary->addLayout(credit); summary->addStretch();
    auto* inspector=new QWidget; auto* inspect=new QVBoxLayout(inspector); inspect->setContentsMargins(10,6,10,6); inspect->setSpacing(2); notes_->addWidget(inspector);
    auto* head=new QHBoxLayout; head->addWidget(text("ITEM NOTES   /   单品档案","kicker"),1); auto* close=button("返回编辑手记","todayClearSelection"); head->addWidget(close); inspect->addLayout(head);
    pieceImage_=text({},"todayPieceImage"); pieceImage_->setAlignment(Qt::AlignCenter); inspect->addWidget(pieceImage_);
    pieceName_=text({},"todayPieceName"); pieceInfo_=text({},"todayPieceInfo"); inspect->addWidget(pieceName_); inspect->addWidget(pieceInfo_);
    auto* swap=new QHBoxLayout; candidates_=new QComboBox; candidates_->setObjectName("todayReplacementCandidates"); candidates_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon); swap->addWidget(candidates_,1);
    replace_=button("替换","todayReplacePiece"); swap->addWidget(replace_); inspect->addLayout(swap);
    auto* open=button("在衣橱中查看","todayOpenPiece"); inspect->addWidget(open);
    auto* accFavorite=button("收藏配饰","todayFavoriteAccessory"); accFavorite->setCheckable(true); inspect->addWidget(accFavorite); inspect->addStretch();
    connect(accFavorite,&QPushButton::clicked,this,[this,accFavorite](bool on){auto s=settings(); auto saved=s.value("today/favoriteAccessoryIds").toStringList(); saved.removeAll(selected_); if(on)saved<<selected_; s.setValue("today/favoriteAccessoryIds",saved); accFavorite->setText(on?"已收藏配饰":"收藏配饰");});
    page->addSpacing(7);
    auto* accessories=new QFrame; accessories->setObjectName("todayAccessorySection"); page->addWidget(accessories);
    auto* strip=new QVBoxLayout(accessories); strip->setContentsMargins(14,12,14,12); strip->setSpacing(12);
    auto* stripHead=new QHBoxLayout; strip->addLayout(stripHead); accessoryTitle_=text("Accessories   /   配饰推荐","sectionTitle"); accessoryTitle_->setWordWrap(false); stripHead->addWidget(accessoryTitle_,1);
    restoreFavoriteButton_=button("查看收藏搭配","todayRestoreFavorite"); stripHead->addWidget(restoreFavoriteButton_); connect(restoreFavoriteButton_,&QPushButton::clicked,this,&TodayPage::openFavorites);
    accessoryStrip_=new QScrollArea; accessoryStrip_->setObjectName("todayAccessoryStrip"); accessoryStrip_->setFrameShape(QFrame::NoFrame); accessoryStrip_->setWidgetResizable(true); accessoryStrip_->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff); strip->addWidget(accessoryStrip_);
    accessories->setStyleSheet("QFrame#todayAccessorySection {background:#f6efe6;border:1px solid #ddcdbd;border-radius:8px;} QFrame#todayAccessoryCard {background:#fffaf3;border:1px solid #e3d3c2;border-radius:6px;} QPushButton {padding:2px 6px;min-height:18px;}");
    pieces_=new QListWidget; pieces_->setObjectName("todayPieceList"); pieces_->setViewMode(QListView::IconMode); pieces_->setMovement(QListView::Static); pieces_->setIconSize(QSize(32,32)); pieces_->setWrapping(false); pieces_->setGridSize({76,58}); pieces_->setFixedHeight(70); archive->addWidget(pieces_);
    choices_=new QComboBox; choices_->setObjectName("todayOutfitIndex"); choices_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon); choices_->setMinimumContentsLength(12); conditions->insertWidget(3,choices_); regen_=button("重新生成","todayRegenerate"); conditions->insertWidget(4,regen_);
    restoreAuto_=button("恢复自动推荐","todayRestoreAutomatic"); conditions->insertWidget(4,restoreAuto_);
    connect(restoreAuto_,&QPushButton::clicked,this,[this]{
        if(displayDate_!=QDate::currentDate() || !todayWork()){rebuild(false);return;}
        if(!works_->unlinkToday(displayDate_)){QMessageBox::warning(this,"未能恢复自动推荐",works_->error());return;}
        rebuild(false);
        emit worksChanged();
    });
    edit_=button("编辑这套搭配","todayEditOutfit"); archive->addWidget(edit_); auto* nav=new QHBoxLayout; archive->addLayout(nav);
    next_=button("换一套","todayNextOutfit"); favorite_=button("收藏","todayFavoriteOutfit"); favorite_->setCheckable(true); contents_=button("单品清单","todayPieceListToggle"); for(auto* b:{next_,favorite_,contents_})nav->addWidget(b,1);
    calendar_=button("保存到日历…","todayCalendar"); archive->addWidget(calendar_); page->addStretch();
    connect(contents_,&QPushButton::clicked,this,[this]{auto* dialog=new QDialog(this); dialog->setAttribute(Qt::WA_DeleteOnClose); dialog->setWindowTitle("单品清单"); auto* box=new QVBoxLayout(dialog); auto* list=new QListWidget; list->setObjectName("todayFullPieceList"); box->addWidget(list); for(int i=0;i<pieces_->count();++i){auto* item=pieces_->item(i)->clone(); if(todayWork() && catalog_.findArchived(item->data(Qt::UserRole).toString()))item->setText(item->text()+" · "+item->data(Qt::UserRole).toString()); list->addItem(item);} connect(list,&QListWidget::itemClicked,dialog,[this,dialog](QListWidgetItem* item){flatLay_->selectGarment(item->data(Qt::UserRole).toString()); dialog->accept();}); dialog->open();});
    connect(pieces_,&QListWidget::itemClicked,this,[this](QListWidgetItem* item){flatLay_->selectGarment(item->data(Qt::UserRole).toString());});
    connect(flatLay_,&EditorialFlatLay::selectionChanged,this,&TodayPage::showPiece);
    connect(close,&QPushButton::clicked,this,[this]{flatLay_->selectGarment({}); showPiece({});});
    connect(open,&QPushButton::clicked,this,[this]{if(catalog_.find(selected_))emit viewGarmentRequested(selected_);});
    connect(replace_,&QPushButton::clicked,this,[this]{if(todayWork()){refresh();return;} const QString candidate=candidates_->currentData().toString(); const int pos=ids_.indexOf(selected_); const auto* old=catalog_.find(selected_); const auto* fresh=catalog_.find(candidate);
        if(pos<0 || !old || !fresh || old->category!=fresh->category || ids_.contains(candidate)) return;
        const QString group=todayAccessoryGroup(*old);
        if(!group.isEmpty()) chooseAccessory(group,candidate);
        else {baseIds_[baseIds_.indexOf(selected_)]=candidate; recommend(); refresh();} flatLay_->selectGarment(candidate); showPiece(candidate);});
    connect(next_,&QPushButton::clicked,this,[this]{for(int step=1;step<=looks_.size();++step){int n=(current_+step)%looks_.size(); if(identity(looks_[n].items)!=identity(baseIds_)){loadLook(n);break;}}});
    connect(regen_,&QPushButton::clicked,this,[this]{auto previous=identity(baseIds_); int last=current_; rebuild(false); if(identity(ids_)==previous || last>=0){for(int step=1;step<=looks_.size();++step){int n=(last+step)%looks_.size(); if(identity(looks_[n].items)!=previous){loadLook(n);break;}}}});
    connect(choices_,&QComboBox::activated,this,&TodayPage::loadLook);
    connect(favorite_,&QPushButton::clicked,this,[this](bool on){auto s=settings(); const auto keys=favorite_->property("favoriteKeys").toStringList(); if(on)s.setValue(keys.first(),ids_); else for(const QString& key:keys)s.remove(key); favorite_->setText(on?"已收藏":"收藏");});
    connect(edit_,&QPushButton::clicked,this,[this]{if(displayDate_!=QDate::currentDate())rebuild(false); if(todayWork() || !ids_.isEmpty())emit editRequested(ids_);});
    connect(calendar_,&QPushButton::clicked,this,[this]{if(displayDate_!=QDate::currentDate())rebuild(false); if(const auto* work=todayWork())emit calendarWorkRequested(work->id); else if(calendar_->isEnabled())emit calendarSaveRequested(name_->text(),ids_);});
    connect(occasion_,&QComboBox::currentIndexChanged,this,[this]{rebuild(false);}); connect(style_,&QComboBox::currentIndexChanged,this,[this]{rebuild(false);});
    connect(&weather_,&WeatherService::changed,this,[this,updateWeather]{updateWeather(); rebuild(false);});
    auto* clock=new QTimer(this); connect(clock,&QTimer::timeout,this,[this,updateWeather]{if(displayDate_!=QDate::currentDate()){updateWeather(); rebuild(false);}}); clock->start(1000);
    rebuild(false); if(!city_.isEmpty())weather_.request(latitude_,longitude_,city_);
}

void TodayPage::bindWorks(JournalStore* store) { works_=store; rebuild(false); }
const JournalRecord* TodayPage::todayWork() const { return works_?works_->todayWork(QDate::currentDate()):nullptr; }
JournalRecord TodayPage::editWork() const {
    if(const auto* work=todayWork())return *work;
    JournalRecord draft; draft.date=QDate::currentDate(); draft.title=name_->text(); draft.layers=flatLay_->layers();
    draft.scene=displayed_.scene; draft.weather=weather_.current.description(); draft.styleTags=displayed_.tags; return draft;
}
QString TodayPage::styleFilter() const { return style_->currentIndex()?style_->currentText():QString(); }
void TodayPage::refreshInventory() { rebuild(true); }
void TodayPage::rebuild(bool preserve) {
    displayDate_=QDate::currentDate();
    if(todayWork()){current_=-1; looks_.clear(); choices_->clear(); choices_->setPlaceholderText("今日手动作品"); baseIds_.clear(); included_.clear(); ranked_.clear(); cardIds_.clear(); refresh(); return;}
    const bool hadLook=current_>=0 && current_<looks_.size();
    const auto base=hadLook?identity(looks_[current_].items):QStringList(); const auto edited=baseIds_, included=included_;
    looks_=todayOutfits(catalog_,weather_.current,occasion_->currentText(),styleFilter());
    QSet<QStringList> seen; looks_.erase(std::remove_if(looks_.begin(),looks_.end(),[&](const Outfit& o){auto key=identity(o.items); if(seen.contains(key))return true; seen.insert(key); return false;}),looks_.end());
    choices_->clear(); int pick=looks_.isEmpty()?-1:0; bool found=false;
    for(int n=0;n<looks_.size();++n){choices_->addItem(QString("方案 %1 · %2").arg(n+1).arg(looks_[n].name)); if(preserve && hadLook && identity(looks_[n].items)==base){pick=n;found=true;}}
    loadLook(pick);
    if(preserve && !edited.isEmpty() && (found || !hadLook || identity(edited)!=base) && std::all_of(edited.cbegin(),edited.cend(),[this](const QString& id){const auto* g=catalog_.find(id); return g && todayAccessoryGroup(*g).isEmpty();})) {
        if(!found){current_=-1; choices_->setCurrentIndex(-1); choices_->setPlaceholderText("当前自选搭配");} baseIds_=edited; included_=included; recommend(); refresh();
    }
}
void TodayPage::loadLook(int index) {
    current_=index>=0 && index<looks_.size()?index:-1; choices_->setCurrentIndex(current_);
    displayed_=current_>=0?looks_[current_]:evaluateTodayOutfit(catalog_,weather_.current,occasion_->currentText(),styleFilter(),{}); baseIds_=displayed_.items; included_.clear(); recommend();
    // 先补齐衣鞋；只有新生成的完整造型才自动带一件合适的大配饰。
    if(std::any_of(baseIds_.cbegin(),baseIds_.cend(),[this](const QString& id){const auto* g=catalog_.find(id); return g && g->category=="鞋履";})) {
        for(const auto& r:ranked_) {
            if(r.group!="包袋" && r.group!="帽子" && r.group!="围巾" && r.group!="手套")continue;
            const int fit=r.score-(catalog_.isPersonal(r.id)?100:0);
            if(fit<6 || (fit<10 && current_%3==2))continue;
            included_<<r.id; break;
        }
    }
    refresh();
}
void TodayPage::recommend() {
    auto base=evaluateTodayOutfit(catalog_,weather_.current,occasion_->currentText(),styleFilter(),baseIds_);
    ranked_=todayAccessories(catalog_,weather_.current,base,occasion_->currentText(),styleFilter());
    cardIds_.clear();
    for(const auto& r:ranked_) if(!cardIds_.contains(r.group)) cardIds_.insert(r.group,r.id);
    QStringList valid;
    for(const auto& id:included_) if(const auto* g=catalog_.find(id)) {
        const auto group=todayAccessoryGroup(*g);
        if(!group.isEmpty() && !baseIds_.isEmpty() && !valid.contains(id)) {valid<<id; cardIds_[group]=id;}
    }
    included_=valid;
}

void TodayPage::chooseAccessory(const QString& group,const QString& id) {
    const auto* g=catalog_.find(id); if(!g || todayAccessoryGroup(*g)!=group) return;
    const auto old=cardIds_.value(group); int at=included_.indexOf(old);
    if(at>=0 && !included_.contains(id)) included_[at]=id;
    cardIds_[group]=id; refresh();
}

void TodayPage::openFavorites() {
    auto* dialog=new QDialog(this); dialog->setAttribute(Qt::WA_DeleteOnClose); dialog->setWindowTitle("收藏搭配");
    auto* layout=new QVBoxLayout(dialog); layout->addWidget(text("FAVORITES   /   收藏搭配","kicker"));
    auto* list=new QListWidget; list->setObjectName("todayFavoriteList"); layout->addWidget(list);
    auto prefs=settings(); QSet<QStringList> seen;
    for(const auto& key:prefs.allKeys()) {
        if(!key.startsWith("today/outfits/"))continue;
        const auto saved=prefs.value(key).toStringList(), canonical=identity(saved); if(saved.isEmpty() || seen.contains(canonical))continue;
        seen.insert(canonical); QStringList names; bool available=true, hasBase=false;
        for(const auto& id:saved){const auto* g=catalog_.find(id); if(!g){available=false; continue;} names<<g->name; if(todayAccessoryGroup(*g).isEmpty())hasBase=true;}
        if(!hasBase)names<<"不可恢复：没有可用的基础衣物";
        else if(!available)names<<"仅恢复仍在衣橱的单品";
        available=hasBase;
        auto* item=new QListWidgetItem(names.join(" · "),list); item->setData(Qt::UserRole,saved);
        if(!available)item->setFlags(item->flags() & ~Qt::ItemIsEnabled); else if(!list->currentItem())list->setCurrentItem(item);
    }
    if(list->count()==0)layout->addWidget(text("尚未收藏搭配。先加入喜欢的配饰，再点击「收藏」。","todayFavoritesEmpty"));
    auto* apply=button("恢复此搭配","todayApplyFavorite"); layout->addWidget(apply); apply->setEnabled(list->currentItem()!=nullptr);
    connect(apply,&QPushButton::clicked,dialog,[this,list,dialog]{if(auto* item=list->currentItem())restoreFavorite(item->data(Qt::UserRole).toStringList()); dialog->accept();});
    dialog->resize(480,300); dialog->open();
}

void TodayPage::restoreFavorite(const QStringList& saved) {
    if(todayWork()){refresh();return;}
    QStringList base, accessories;
    for(const auto& id:saved) {const auto* g=catalog_.find(id); if(!g || base.contains(id) || accessories.contains(id))continue; (todayAccessoryGroup(*g).isEmpty()?base:accessories)<<id;}
    if(base.isEmpty())return;
    current_=-1; for(int i=0;i<looks_.size();++i) if(identity(looks_[i].items)==identity(base)){current_=i;break;}
    choices_->setCurrentIndex(current_); choices_->setPlaceholderText("已恢复收藏搭配"); baseIds_=base; included_=accessories; recommend(); refresh();
}

void TodayPage::renderAccessories() {
    const int scrollPosition=accessoryStrip_->horizontalScrollBar()->value();
    auto* old=accessoryStrip_->takeWidget(); if(old){old->hide(); old->setParent(nullptr); old->deleteLater();}
    auto* panel=new QWidget; auto* row=new QVBoxLayout(panel); row->setContentsMargins(0,0,0,0); row->setSpacing(7);
    if(todayWork()) {
        QStringList accessories;
        for(const auto& id:ids_) if(const auto* g=catalog_.findArchived(id); g && !todayAccessoryGroup(*g).isEmpty()) accessories<<g->name+" · "+id;
        row->addWidget(text(accessories.isEmpty()?QString("此作品没有已识别的配饰。缺件见单品清单。"):accessories.join("\n"),"todayWorkAccessories"));
        accessoryStrip_->setWidget(panel); accessoryStrip_->setFixedHeight(panel->sizeHint().height()+8); return;
    }
    QStringList groups; for(const auto& r:ranked_) if(!groups.contains(r.group)) groups<<r.group;
    for(const auto& group:cardIds_.keys()) if(!groups.contains(group)) groups<<group;
    if(groups.isEmpty()) {
        QSet<QString> categories; for(const auto& id:baseIds_) if(const auto* g=catalog_.find(id)) categories.insert(g->category);
        const bool complete=categories.contains("连衣裙") || (categories.contains("上衣") && categories.contains("下装"));
        const bool anyAccessory=std::any_of(catalog_.garments.cbegin(),catalog_.garments.cend(),[](const Garment& g){return !todayAccessoryGroup(g).isEmpty();});
        row->addWidget(text(!complete ? "先在衣橱补齐上衣和下装，或添加连衣裙，再查看配饰推荐。" : !anyAccessory ? "衣橱暂无可用配饰。添加个人配饰或启用配饰示例后，即可查看推荐。" : "暂无与当前搭配匹配的配饰，可在衣橱添加配饰或调整搭配。","todayAccessoryEmpty"));
    }
    for(const auto& group:groups) {
        const QString id=cardIds_.value(group); const auto* g=catalog_.find(id); if(!g)continue;
        QString why="衣橱中手动选用的同类单品"; QStringList options;
        for(const auto& r:ranked_) if(r.group==group){options<<r.id; if(r.id==id)why=r.reason;}
        auto* tile=new QFrame; tile->setObjectName("todayAccessoryCard"); tile->setProperty("garmentId",id); tile->setProperty("group",group); row->addWidget(tile);
        auto* layout=new QGridLayout(tile); layout->setContentsMargins(7,4,7,4); layout->setSpacing(2);
        auto* image=text({},"todayAccessoryImage"); image->setAlignment(Qt::AlignCenter); image->setPixmap(catalog_.pixmap(*g,{76,76})); layout->addWidget(image,0,0,3,1);
        auto* name=text(g->name,"todayAccessoryName"); name->setWordWrap(false); layout->addWidget(name,0,1);
        auto* source=text(group+"   /   "+(catalog_.isPersonal(id)?"个人衣橱":"已启用示例"),"todayAccessorySource"); layout->addWidget(source,1,1);
        auto* reason=text(why.section(" · ",0,0),"todayAccessoryReason"); reason->setToolTip(why); layout->addWidget(reason,2,1);
        auto* actions=new QHBoxLayout; actions->setSpacing(3); layout->setColumnStretch(1,1); layout->addLayout(actions,0,2,3,1);
        auto* detail=button("详情","todayAccessoryDetail"); auto* swap=button("替换","todayAccessoryReplace"); auto* inventory=button("同类衣橱","todayAccessoryWardrobe");
        auto* use=button(included_.contains(id)?"取消加入":"加入搭配","todayAccessoryToggle"); use->setCheckable(true); use->setChecked(included_.contains(id));
        for(auto* b:{detail,swap,inventory,use}) {actions->addWidget(b); b->setProperty("garmentId",id); b->setProperty("group",group);}
        connect(detail,&QPushButton::clicked,this,[this,id,why]{const auto* item=catalog_.find(id); if(!item)return;
            auto* d=new QDialog(this); d->setObjectName("todayAccessoryDetails"); d->setAttribute(Qt::WA_DeleteOnClose); d->setWindowTitle(item->name); auto* box=new QVBoxLayout(d);
            auto* photo=text({}); photo->setAlignment(Qt::AlignCenter); photo->setPixmap(catalog_.pixmap(*item,{220,180})); box->addWidget(photo);
            box->addWidget(text(item->name,"sectionTitle")); box->addWidget(text(info(*item))); box->addWidget(text(catalog_.isPersonal(id)?"来源：个人衣橱":"来源：已启用示例")); box->addWidget(text("搭配依据："+why)); d->resize(360,320); d->open();});
        for(const auto& item:catalog_.garments) if(todayAccessoryGroup(item)==group && !options.contains(item.id))options<<item.id;
        swap->setEnabled(options.size()>1); connect(swap,&QPushButton::clicked,this,[this,group,id,options]{chooseAccessory(group,options[(options.indexOf(id)+1)%options.size()]);});
        connect(inventory,&QPushButton::clicked,this,[this,group]{emit browseAccessoryGroupRequested(group);});
        connect(use,&QPushButton::clicked,this,[this,id,group](bool on){if(!catalog_.find(id))return; if(on) {for(const auto& other:QStringList(included_)) if(const auto* p=catalog_.find(other); p && todayAccessoryGroup(*p)==group)included_.removeAll(other); included_<<id;}else included_.removeAll(id); refresh();});
    }
    row->addStretch(); accessoryStrip_->setWidget(panel); accessoryStrip_->horizontalScrollBar()->setValue(scrollPosition); accessoryStrip_->setFixedHeight(groups.isEmpty()?34:panel->sizeHint().height()+accessoryStrip_->horizontalScrollBar()->sizeHint().height()+2);
}

void TodayPage::showPiece(const QString& id) {
    const auto* g=ids_.contains(id)?catalog_.find(id):nullptr; if(!g && todayWork() && ids_.contains(id))g=catalog_.findArchived(id); selected_=g?id:QString(); notes_->setCurrentIndex(g?1:0); QTimer::singleShot(0,this,[this]{static_cast<LookCard*>(flatLay_->parentWidget())->fitContents();}); candidates_->clear(); if(!g){pieces_->clearSelection();return;}
    pieceName_->setText(g->name); pieceInfo_->setText(todayWork()?id+" · "+info(*g):info(*g)); pieceImage_->setPixmap(catalog_.pixmap(*g,QSize(120,84)));
    for(const auto& item:catalog_.garments) if(item.category==g->category && todayAccessoryGroup(item)==todayAccessoryGroup(*g) && !ids_.contains(item.id)) candidates_->addItem(item.name,item.id);
    const bool can=!todayWork() && candidates_->count()>0; if(!can)candidates_->addItem("暂无其他同类单品"); candidates_->setEnabled(can); replace_->setEnabled(can);
    auto* fav=findChild<QPushButton*>("todayFavoriteAccessory"); fav->setVisible(g->category=="配饰"); bool saved=settings().value("today/favoriteAccessoryIds").toStringList().contains(id); fav->setChecked(saved); fav->setText(saved?"已收藏配饰":"收藏配饰");
    for(int i=0;i<pieces_->count();++i)if(pieces_->item(i)->data(Qt::UserRole)==id)pieces_->setCurrentRow(i);
}
void TodayPage::refresh() {
    const auto* work=todayWork(); ids_.clear();
    if(work) for(const auto& layer:work->layers) ids_<<layer.garmentId;
    else {ids_=baseIds_; ids_+=included_;}
    const QString scene=work?work->scene:occasion_->currentText();
    if(work) {
        Catalog available=catalog_;
        for(const auto& id:ids_) if(!available.find(id)) if(const auto* g=catalog_.findArchived(id)) available.garments.append(*g);
        displayed_=evaluateTodayOutfit(available,weather_.current,scene,{},ids_);
    } else displayed_=evaluateTodayOutfit(catalog_,weather_.current,scene,styleFilter(),baseIds_);
    renderAccessories(); pieces_->clear(); showPiece({});
    if(work)flatLay_->setLayers(work->layers); else flatLay_->setOutfit(ids_,displayed_.tags,displayed_.scene);
    flatLay_->selectGarment({});
    accessoryTitle_->setText(work?"Accessories   /   作品配饰":"Accessories   /   配饰推荐");
    restoreAuto_->setVisible(work!=nullptr); regen_->setVisible(!work); regen_->setEnabled(!work);
    restoreFavoriteButton_->setEnabled(!work); choices_->setEnabled(!work); style_->setEnabled(!work); occasion_->setEnabled(!work);
    QList<const Garment*> subjects; QStringList absent; int personal=0;
    for(const QString& id:ids_) if(const auto* g=work?catalog_.findArchived(id):catalog_.find(id)) {
        if(catalog_.isPersonal(id))++personal;
        if(!subjects.contains(g)) subjects<<g;
        auto* entry=new QListWidgetItem(QIcon(catalog_.pixmap(*g,QSize(64,64))),g->name,pieces_); entry->setData(Qt::UserRole,id); entry->setToolTip(work?id+" · "+info(*g):info(*g));
    } else {
        absent<<id; auto* entry=new QListWidgetItem("缺件 · "+id,pieces_); entry->setData(Qt::UserRole,id); entry->setToolTip("衣橱中未找到："+id);
    }
    colorAnalysis_->setText(lookNote(subjects));
    shape_->setText(work && !work->notes.trimmed().isEmpty()?work->notes:QString("点选平铺单品，可细看这一件。"));
    scene_->setText(scene.isEmpty()?QString("未指定场景"):"穿着场景 · "+scene);
    const auto lines=displayed_.reason.split('\n',Qt::SkipEmptyParts);
    QStringList cautions, gaps;
    for(const auto& detail:lines.value(0).split(" · ")) {
        if(detail.contains("未确认") || detail.contains("依据不足") || detail.contains("天气明确冲突")) cautions<<detail;
        else if(detail.contains("需搭配保暖外层")) cautions<<"这件上衣还需要保暖外层";
        else if(detail.contains("适配有限")) cautions<<detail.section("作造型",0,0)+"的厚薄未必适合今天";
        else if(detail.contains("弱匹配")) cautions<<detail.section("季节",0,0)+"的季节与厚薄未记录";
    }
    for(const auto& line:lines.mid(1)) {
        if(line.startsWith("缺少：")) gaps<<line;
        if(line.startsWith("天气防护：")) cautions<<line.mid(5);
    }
    if(!absent.isEmpty()) gaps<<"衣橱缺件："+absent.join("、");
    reason_->setText(weather_.current.valid?(cautions.isEmpty()?QString("出门时留意体感 %1°C。").arg(weather_.current.feels):cautions.join("；")+"。"):QString("天气未记录，出门前再看一眼预报。")); reason_->setToolTip(displayed_.reason);
    missing_->setText(gaps.isEmpty()?QString("从衣装到鞋履，都已选好。"):gaps.join('\n')); missing_->setToolTip(displayed_.reason);
    origin_->setText(QString("来源：%1").arg(ids_.isEmpty()?QString("暂无组合"):personal==ids_.size()?QString("个人衣橱"):personal?QString("个人衣橱 %1 件 · 内置示例 %2 件").arg(personal).arg(ids_.size()-personal):QString("内置示例衣物")));
    name_->setText(ids_.isEmpty()?QString("暂无可用搭配"):displayed_.name); edition_->setText(QString("THE DAILY EDIT   /   %1 套").arg(looks_.size()));
    if(work) {
        name_->setText(work->title); edition_->setText("THE DAILY EDIT   /   手动作品");
        origin_->setText("来源：我的今日作品"+(work->styleTags.isEmpty()?QString():" · "+work->styleTags.join("、")));
        reason_->setToolTip(displayed_.reason+"\n存档天气："+work->weather);
    }
    QStringList keys{"today/outfits/ids/"+fingerprint(identity(ids_))}; const auto hash=fingerprint(ids_); keys<<"today/outfits/personal/"+hash<<"today/outfits/example/"+hash;
    auto prefs=settings(); for(const auto& key:prefs.allKeys()) if(key.startsWith("today/outfits/") && !keys.contains(key) && identity(prefs.value(key).toStringList())==identity(ids_)) keys<<key;
    favorite_->setProperty("favoriteKeys",keys); favorite_->setProperty("favoriteKey",keys.first()); favorite_->setChecked(!ids_.isEmpty() && std::any_of(keys.cbegin(),keys.cend(),[&](const QString& key){return prefs.contains(key);})); favorite_->setText(favorite_->isChecked()?"已收藏":"收藏");
    favorite_->setEnabled(!ids_.isEmpty()); edit_->setEnabled(work || !ids_.isEmpty()); contents_->setEnabled(!ids_.isEmpty()); calendar_->setEnabled(work || !ids_.isEmpty()); calendar_->setToolTip("将当前组合作为搭配存档，不记为实际穿着。");
    next_->setEnabled(!work && std::any_of(looks_.cbegin(),looks_.cend(),[this](const Outfit& o){return identity(o.items)!=identity(baseIds_);}));
}
