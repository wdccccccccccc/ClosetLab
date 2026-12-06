#include "TodayPage.h"
#include "widgets/EditorialFlatLay.h"
#include <QComboBox>
#include <QFrame>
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
    QStringList fields{g.category, g.subcategory, g.color, g.brand, g.season, g.material};
    fields += g.styleTags;
    fields.removeAll(QString());
    fields.removeDuplicates();
    return fields.join(QStringLiteral(" · "));
}
const char* favoriteKey = "today/favoriteAccessoryIds";
QSettings accessorySettings() {
    return QSettings(QSettings::defaultFormat(), QSettings::UserScope,
                     QStringLiteral("ClosetLab"), QStringLiteral("ClosetLab"));
}
}

TodayPage::TodayPage(const Catalog& catalog, QWidget* parent)
    : QWidget(parent), catalog_(catalog) {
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
    for (auto* label : {name_, tags_, scene_, reason_}) summary->addWidget(label);
    summary->addStretch();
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
    pieces_->setMovement(QListView::Static); pieces_->setResizeMode(QListView::Adjust); pieces_->setIconSize(QSize(40,40)); pieces_->setFixedHeight(82); pieces_->hide(); page->addWidget(pieces_);
    connect(contents_, &QPushButton::toggled, pieces_, &QWidget::setVisible);
    connect(pieces_, &QListWidget::itemClicked, this, [this](QListWidgetItem* item){flatLay_->selectGarment(item->data(Qt::UserRole).toString());});
    connect(flatLay_, &EditorialFlatLay::selectionChanged, this, &TodayPage::showPiece);
    connect(close, &QPushButton::clicked, this, [this]{flatLay_->selectGarment({}); showPiece({});});
    connect(open, &QPushButton::clicked, this, [this]{if (catalog_.find(selected_)) emit viewGarmentRequested(selected_);});
    connect(replace_, &QPushButton::clicked, this, [this]{
        const QString candidate = candidates_->currentData().toString();
        int pos = ids_.indexOf(selected_);
        const auto* old = catalog_.find(selected_); const auto* fresh = catalog_.find(candidate);
        if (pos < 0 || !old || !fresh || old->category != fresh->category || ids_.contains(candidate)) return;
        ids_[pos] = candidate; refresh(); flatLay_->selectGarment(candidate); showPiece(candidate);
    });
    connect(next_, &QPushButton::clicked, this, [this]{if (!catalog_.outfits.isEmpty()) loadLook((current_+1)%catalog_.outfits.size());});
    connect(favorite_, &QPushButton::clicked, this, [this](bool checked){
        if (checked) favorites_.insert(current_); else favorites_.remove(current_);
        favorite_->setText(checked ? QStringLiteral("已收藏") : QStringLiteral("收藏"));
    });
    connect(edit_, &QPushButton::clicked, this, [this]{if (!ids_.isEmpty()) emit editRequested(ids_);});

    auto* accCard = new QFrame; accCard->setObjectName(QStringLiteral("card")); auto* acc = new QVBoxLayout(accCard);
    acc->setContentsMargins(14,10,14,10); acc->setSpacing(5);
    acc->addWidget(text(QStringLiteral("Today's Accessories   /   今日配饰"), "sectionTitle"));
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
    scroll->setWidget(body); root->addWidget(scroll); loadLook(0);
}

void TodayPage::showPiece(const QString& id) {
    const auto* garment = ids_.contains(id) ? catalog_.find(id) : nullptr;
    selected_ = garment ? id : QString();
    notes_->setCurrentIndex(garment ? 1 : 0);
    candidates_->clear();
    if (!garment) { pieces_->clearSelection(); return; }
    pieceName_->setText(garment->name); pieceInfo_->setText(info(*garment)); pieceImage_->setPixmap(catalog_.pixmap(*garment,QSize(140,96)));
    for (const auto& g : catalog_.garments) if (g.category == garment->category && !ids_.contains(g.id)) candidates_->addItem(g.name,g.id);
    bool canReplace = candidates_->count() > 0;
    if (!canReplace) candidates_->addItem(QStringLiteral("暂无其他同类单品"));
    candidates_->setEnabled(canReplace); replace_->setEnabled(canReplace);
    for (int i=0;i<pieces_->count();++i) if (pieces_->item(i)->data(Qt::UserRole)==id) pieces_->setCurrentRow(i);
}

void TodayPage::loadLook(int index) {
    current_ = index; originalIds_ = index < catalog_.outfits.size() ? catalog_.outfits.at(index).items : QStringList(); ids_=originalIds_;
    accessory_.clear(); seenAccessories_.clear(); refreshInventory();
}

void TodayPage::refreshInventory() {
    if (current_ >= catalog_.outfits.size() && current_ != 0) { loadLook(0); return; }
    const QStringList source = current_ < catalog_.outfits.size() ? catalog_.outfits.at(current_).items : QStringList();
    if (source != originalIds_) { originalIds_=source; ids_=source; }
    ids_.erase(std::remove_if(ids_.begin(),ids_.end(),[this](const QString& id){return !catalog_.find(id);}),ids_.end());
    refresh();
}

void TodayPage::refresh() {
    pieces_->clear(); contents_->setChecked(false); showPiece({});
    while (auto* item = alternatives_->takeAt(0)) { if (auto* w=item->widget()) {w->hide();w->deleteLater();} delete item; }
    const bool available = current_ < catalog_.outfits.size();
    favorite_->setEnabled(available); favorite_->setChecked(available && favorites_.contains(current_)); favorite_->setText(favorite_->isChecked()?QStringLiteral("已收藏"):QStringLiteral("收藏"));
    edit_->setEnabled(!ids_.isEmpty()); contents_->setEnabled(!ids_.isEmpty()); next_->setEnabled(catalog_.outfits.size()>1);
    edition_->setText(QStringLiteral("LOOK  %1 / %2").arg(available?current_+1:0).arg(catalog_.outfits.size()));
    if (available) {
        const auto& o = catalog_.outfits.at(current_); name_->setText(o.name); tags_->setText(o.tags.join(QStringLiteral("   /   "))); scene_->setText(o.scene);
        QStringList names;
        for (const auto& id: ids_) if (const auto* g=catalog_.find(id)) {
            names << g->name; auto* entry = new QListWidgetItem(QIcon(catalog_.pixmap(*g,QSize(72,72))),g->name,pieces_); entry->setData(Qt::UserRole,id);
        }
        reason_->setText(ids_ != originalIds_ ? QStringLiteral("调整后的组合：%1").arg(names.isEmpty()?QStringLiteral("无可用单品"):names.join(QStringLiteral("、"))) : o.reason.isEmpty()?QStringLiteral("尚未填写搭配理由。"):o.reason);
        flatLay_->setOutfit(ids_,o.tags,o.scene);
    } else {
        name_->setText(QStringLiteral("尚无搭配")); tags_->clear(); scene_->clear(); reason_->setText(QStringLiteral("添加衣物和搭配后，可在这里查看。")); flatLay_->setOutfit({});
    }
    flatLay_->selectGarment({});
    if (catalog_.outfits.size()>1) alternatives_->addWidget(text(QStringLiteral("其他搭配"),"kicker"));
    for (int k=1; k<=3 && k<catalog_.outfits.size(); ++k) {
        int n=(current_+k)%catalog_.outfits.size(); auto* b=button(catalog_.outfits.at(n).name,"todayAlternative"); b->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred); alternatives_->addWidget(b,1); connect(b,&QPushButton::clicked,this,[this,n]{loadLook(n);});
    }
    refreshAccessories();
}

void TodayPage::refreshAccessories(bool rotate) {
    struct Match { QString id, reason; int score; };
    QList<Match> ranked;
    QStringList themes, colors, seasons;
    if (current_ < catalog_.outfits.size()) {
        const auto& o = catalog_.outfits.at(current_); themes=o.tags; themes.append(o.scene);
    }
    for (const auto& id : ids_) if (const auto* g=catalog_.find(id)) {
        if (g->category == QStringLiteral("配饰")) continue;
        themes += g->styleTags; colors << g->color; seasons << g->season;
    }
    for (const auto& g : catalog_.garments) {
        if (g.category != QStringLiteral("配饰")) continue;
        int score = 0; QStringList reasons, common;
        if (ids_.contains(g.id)) { score+=10; reasons << QStringLiteral("已收录在本套搭配中"); }
        for (const auto& tag : g.styleTags) if (!tag.isEmpty() && themes.contains(tag) && !common.contains(tag)) common << tag;
        if (!common.isEmpty()) {score+=4; reasons << QStringLiteral("呼应搭配标签「%1」").arg(common.join(QStringLiteral("、")));}
        if (!g.color.isEmpty() && colors.contains(g.color)) {score+=2; reasons << QStringLiteral("与搭配单品同为%1").arg(g.color);}
        if (!g.season.isEmpty() && seasons.contains(g.season)) {++score; reasons << QStringLiteral("同标为%1").arg(g.season);}
        ranked.append(Match{g.id, reasons.isEmpty()?QStringLiteral("来自你的衣橱 · 未找到相同的搭配标签、颜色或季节。"):reasons.join(QStringLiteral("；")), score});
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
    accName_->setProperty("garmentId",accessory_);
    if (!g) { accName_->setText(QStringLiteral("衣橱中暂无配饰")); accReason_->setText(QStringLiteral("添加分类为「配饰」的单品后，即可查看推荐。包袋独立于配饰。")); accImage_->clear(); accInfo_->clear(); return; }
    seenAccessories_.insert(g->id); accName_->setText(g->name); accReason_->setText(pick->reason); accInfo_->setText(info(*g)); accImage_->setPixmap(catalog_.pixmap(*g,accImage_->size()));
}
