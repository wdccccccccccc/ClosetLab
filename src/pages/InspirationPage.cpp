#include "InspirationPage.h"

#include <QButtonGroup>
#include <QComboBox>
#include <QDialog>
#include <QFrame>
#include <QGridLayout>
#include <QImageReader>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QResizeEvent>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QSettings>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QTimer>
#include <QVBoxLayout>
#include <algorithm>

namespace {
QSettings settings() {
    return QSettings(QSettings::defaultFormat(), QSettings::UserScope, "ClosetLab", "ClosetLab");
}
QLabel* label(const QString& text, const QString& name = {}) {
    auto* value = new QLabel(text);
    value->setTextFormat(Qt::PlainText);
    value->setObjectName(name);
    value->setWordWrap(true);
    return value;
}
QPushButton* button(const QString& text, const QString& name) {
    auto* value = new QPushButton(text);
    value->setObjectName(name);
    value->setCursor(Qt::PointingHandCursor);
    return value;
}
QString tags(const QStringList& values) { return values.join(QStringLiteral(" · ")); }
QString favText(bool saved) { return saved ? QStringLiteral("已收藏") : QStringLiteral("收藏"); }
class Photo : public QPushButton {
public:
    Photo(const Look& look, bool test, bool thumbnail = false) : thumbnail_(thumbnail) {
        if (!look.image.isEmpty()) {
            QImageReader reader(look.image);
            reader.setAutoTransform(true);
            if (thumbnail && reader.size().isValid())
                reader.setScaledSize(reader.size().scaled(720, 960, Qt::KeepAspectRatio));
            image_ = QPixmap::fromImage(reader.read());
        }
        setAccessibleName(look.title);
        setCursor(Qt::PointingHandCursor);
        setSizePolicy(QSizePolicy::Expanding, thumbnail ? QSizePolicy::Fixed : QSizePolicy::Expanding);
        if (image_.isNull()) {
            auto* message = label(QStringLiteral("图片不可用"));
            message->setParent(this);
            message->setAlignment(Qt::AlignCenter);
            message->setAttribute(Qt::WA_TransparentForMouseEvents);
            missing_ = message;
        }
        if (!thumbnail_ && !image_.isNull()) {
            full_ = new QLabel(this);
            full_->setAlignment(Qt::AlignCenter);
            full_->setAttribute(Qt::WA_TransparentForMouseEvents);
        }
        if (!thumbnail && (test || look.review == "local-research")) {
            auto* badge = new QLabel(test ? QStringLiteral("测试图片") : QStringLiteral("本地研究 · 权利待核验"), this);
            badge->setObjectName(test ? "inspirationTestBadge" : "inspirationResearchBadge");
            badge->setStyleSheet("background:#404637;color:white;padding:3px 7px;border-radius:2px;");
            badge->adjustSize();
            badge->move(8, 8);
            badge->setAttribute(Qt::WA_TransparentForMouseEvents);
        }
    }
    bool hasImage() const { return !image_.isNull(); }
    QSize sizeHint() const override { return thumbnail_ ? QSize(150, 200) : QSize(380, 430); }
    QSize minimumSizeHint() const override { return QSize(1, 1); }
protected:
    void resizeEvent(QResizeEvent* event) override {
        QPushButton::resizeEvent(event);
        if (thumbnail_ && height() != width()*4/3) setFixedHeight(width()*4/3);
        if (missing_) missing_->setGeometry(rect());
        if (full_) {
            full_->setGeometry(rect());
            full_->setPixmap(image_.scaled(size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
        }
    }
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.fillRect(rect(), QColor("#e8e4db"));
        if (thumbnail_ && !image_.isNull()) {
            const QSize size = image_.size().scaled(this->size(), thumbnail_ ? Qt::KeepAspectRatioByExpanding : Qt::KeepAspectRatio);
            QRect target(QPoint(), size); target.moveCenter(rect().center());
            p.setRenderHint(QPainter::SmoothPixmapTransform);
            p.drawPixmap(target, image_);
        }
        if (hasFocus()) { p.setPen(QPen(QColor("#656d54"), 3)); p.drawRect(rect().adjusted(2,2,-2,-2)); }
    }
private:
    bool thumbnail_;
    QPixmap image_;
    QLabel* missing_ = nullptr;
    QLabel* full_ = nullptr;
};
}

InspirationPage::InspirationPage(const QString& root, bool testMode, QWidget* parent)
    : QWidget(parent), catalog_(root, testMode), favorites_(settings().value("inspiration/favorites").toStringList()) {
    favorites_.removeDuplicates();
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0,0,0,0);
    stack_ = new QStackedWidget; outer->addWidget(stack_);
    list_ = new QScrollArea; list_->setFrameShape(QFrame::NoFrame); list_->setWidgetResizable(true);
    list_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    stack_->addWidget(list_);
    auto* body = new QWidget;
    auto* column = new QVBoxLayout(body); column->setContentsMargins(24,24,24,24); column->setSpacing(12);
    column->addWidget(label("LOOKBOOK  /  穿搭档案", "kicker"));
    column->addWidget(label("灵感图鉴", "pageTitle"));
    auto* tabs = new QHBoxLayout;
    discover_ = button("发现", "inspirationDiscover"); saved_ = button("我的收藏", "inspirationFavorites");
    auto* group = new QButtonGroup(this);
    for (auto* tab : {discover_,saved_}) { tab->setCheckable(true); group->addButton(tab); tabs->addWidget(tab); }
    discover_->setChecked(true); tabs->addStretch(); column->addLayout(tabs);
    filters_ = new QGridLayout; column->addLayout(filters_);
    auto filter = [this](const QString& name, const QString& title, QStringList Look::*field) {
        auto* combo = new QComboBox; combo->setObjectName(name); combo->setAccessibleName(title);
        combo->addItem(title); QStringList options;
        for (const auto& look : catalog_.looks()) options.append(look.*field);
        options.removeDuplicates(); options.removeAll({}); options.sort(); combo->addItems(options);
        connect(combo,&QComboBox::currentIndexChanged,this,[this]{ rebuild(); });
        return combo;
    };
    style_ = filter("inspirationStyle","全部风格",&Look::styles);
    season_ = filter("inspirationSeason","全部季节",&Look::seasons);
    scene_ = filter("inspirationScene","全部场景",&Look::scenes);
    clear_ = button("清除筛选","inspirationClear");
    connect(clear_,&QPushButton::clicked,this,[this]{
        const QSignalBlocker a(style_), b(season_), c(scene_);
        for (auto* combo : {style_,season_,scene_}) combo->setCurrentIndex(0);
        rebuild();
    });
    connect(group,&QButtonGroup::buttonClicked,this,[this]{ rebuild(); });
    grid_ = new QGridLayout; grid_->setSpacing(14); grid_->setAlignment(Qt::AlignTop);
    column->addLayout(grid_); column->addStretch(); list_->setWidget(body);
    list_->viewport()->installEventFilter(this); rebuild();
}

const Look* InspirationPage::firstReference() const {
    return catalog_.looks().isEmpty() ? nullptr : &catalog_.looks().first();
}

bool InspirationPage::openReference(const QString& id) {
    if (!catalog_.find(id)) return false;
    if (detail_) showList();
    showDetail(id);
    return true;
}

bool InspirationPage::eventFilter(QObject* watched, QEvent* event) {
    if (watched == list_->viewport() && event->type() == QEvent::Resize) arrange();
    return QWidget::eventFilter(watched,event);
}

void InspirationPage::arrange() {
    const int width = list_->viewport()->width() - 48;
    const int cols = std::clamp((width + 14)/194, 1, 4);
    const int filterCols = width >= 490 ? 4 : (width >= 230 ? 2 : 1);
    const QList<QWidget*> fields{style_,season_,scene_,clear_};
    for (int i=0; i<fields.size(); ++i) filters_->addWidget(fields[i],i/filterCols,i%filterCols);
    for (int i=0; i<4; ++i) grid_->setColumnStretch(i, i<cols ? 1 : 0);
    for (int i=0; i<cards_.size(); ++i) grid_->addWidget(cards_[i],i/cols,i%cols,Qt::AlignTop);
    if (empty_) grid_->addWidget(empty_,0,0,1,cols);
}

void InspirationPage::rebuild() {
    // A favorite button can be the sender of this refresh. Retire its card after the click returns.
    for (auto* card : cards_) { grid_->removeWidget(card); card->hide(); card->setParent(nullptr); card->deleteLater(); }
    cards_.clear(); delete empty_; empty_ = nullptr;
    auto matches = [](QComboBox* filter, const QStringList& values){ return !filter->currentIndex() || values.contains(filter->currentText()); };
    for (const auto& look : catalog_.looks()) {
        const bool saved = favorites_.contains(look.id);
        if ((saved_->isChecked() && !saved) || !matches(style_,look.styles) || !matches(season_,look.seasons) || !matches(scene_,look.scenes)) continue;
        auto* card = new QFrame; card->setObjectName("card"); auto* box = new QVBoxLayout(card);
        box->setContentsMargins(6,6,6,8); box->setSpacing(6);
        auto* photo = new Photo(look,catalog_.testMode(),true); photo->setObjectName("inspirationCard_"+look.id); box->addWidget(photo);
        if (catalog_.testMode() || look.review == "local-research") {
            auto* badge = new QLabel(catalog_.testMode() ? "测试图片" : "本地研究 · 权利待核验", card);
            badge->setObjectName(catalog_.testMode() ? "inspirationTestBadge" : "inspirationResearchBadge");
            badge->setStyleSheet("background:#404637;color:white;padding:3px 7px;border-radius:2px;");
            box->addWidget(badge, 0, Qt::AlignLeft);
        }
        auto* title = button(look.title,"inspirationTitle_"+look.id); title->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        title->setToolTip(look.title); title->setStyleSheet("text-align:left;border:none;background:transparent;font-weight:bold;padding:2px;"); box->addWidget(title);
        box->addWidget(label(tags(look.styles),"muted"));
        auto* fav = button(favText(saved),"inspirationFav_"+look.id); box->addWidget(fav,0,Qt::AlignLeft);
        for (auto* trigger : QList<QPushButton*>{photo,title}) connect(trigger,&QPushButton::clicked,this,[this,id=look.id]{ showDetail(id); });
        connect(fav,&QPushButton::clicked,this,[this,id=look.id]{ toggleFavorite(id); rebuild(); });
        cards_.append(card);
    }
    if (saved_->isChecked() && !style_->currentIndex() && !season_->currentIndex() && !scene_->currentIndex()) {
        for (const auto& id : favorites_) if (!catalog_.find(id)) {
            auto* row = new QWidget; auto* box = new QVBoxLayout(row);
            box->addWidget(label("收藏的造型已不可用："+id,"inspirationUnavailable"));
            auto* remove = button("取消收藏","inspirationFav_"+id); box->addWidget(remove);
            connect(remove,&QPushButton::clicked,this,[this,id]{ toggleFavorite(id); rebuild(); }); cards_.append(row);
        }
    }
    if (cards_.isEmpty()) {
        QString text;
        if (catalog_.looks().isEmpty()) text = "暂无可展示的穿搭图鉴。请先准备造型目录与已授权的照片。\n" + catalog_.error();
        else if (saved_->isChecked() && favorites_.isEmpty()) text = "还没有收藏。去发现页收藏喜欢的造型。";
        else text = "没有符合当前筛选的造型。可清除筛选后再试。";
        empty_ = label(text,catalog_.looks().isEmpty()? "inspirationSetup" : "inspirationEmpty");
    }
    arrange();
}

void InspirationPage::toggleFavorite(const QString& id) {
    if (!favorites_.removeAll(id)) favorites_.append(id);
    auto prefs = settings(); prefs.setValue("inspiration/favorites",favorites_); prefs.sync();
}

void InspirationPage::showDetail(const QString& id) {
    const auto* look = catalog_.find(id); if (!look) return;
    savedScroll_ = list_->verticalScrollBar()->value();
    auto* scroll = new QScrollArea; detail_ = scroll; scroll->setWidgetResizable(true); scroll->setFrameShape(QFrame::NoFrame);
    auto* body = new QWidget; auto* box = new QVBoxLayout(body); box->setContentsMargins(24,20,24,24); box->setSpacing(10);
    auto* top = new QHBoxLayout; auto* back = button("返回图鉴","inspirationBack"); top->addWidget(back); top->addStretch();
    auto* fav = button(favText(favorites_.contains(id)),"inspirationDetailFav"); top->addWidget(fav); box->addLayout(top);
    connect(back,&QPushButton::clicked,this,&InspirationPage::showList);
    connect(fav,&QPushButton::clicked,this,[this,id,fav]{ toggleFavorite(id); fav->setText(favText(favorites_.contains(id))); });
    box->addWidget(label("LOOK STUDY  /  造型解读","kicker")); auto* heading = label(look->title,"inspirationDetailTitle");
    heading->setStyleSheet("font-size:26px;font-weight:bold;"); box->addWidget(heading);
    auto* photo = new Photo(*look,catalog_.testMode()); photo->setObjectName("inspirationEnlarge"); photo->setToolTip("点击查看大图");
    photo->setEnabled(photo->hasImage()); photo->setMinimumHeight(std::clamp(height()*55/100,260,580)); box->addWidget(photo);
    connect(photo,&QPushButton::clicked,this,[this,look]{
        auto* dialog = new QDialog(detail_); dialog->setAttribute(Qt::WA_DeleteOnClose); dialog->setWindowTitle(look->title+" · 查看大图");
        auto* layout = new QVBoxLayout(dialog); auto* large = new Photo(*look,catalog_.testMode()); large->setObjectName("inspirationLargePhoto"); layout->addWidget(large,1);
        auto* close = button("关闭大图","inspirationCloseImage"); layout->addWidget(close,0,Qt::AlignRight);
        connect(close,&QPushButton::clicked,dialog,&QDialog::accept); connect(large,&QPushButton::clicked,dialog,&QDialog::accept);
        dialog->resize(screen()->availableGeometry().size()*0.85); dialog->open();
    });
    auto field = [box](const QString& key,const QString& value){ box->addWidget(label(key+"："+(value.isEmpty()?QStringLiteral("未提供"):value))); };
    field("风格",tags(look->styles)); field("季节",tags(look->seasons)); field("场景",tags(look->scenes));
    field("造型说明",look->description); field("穿法",look->wearing);
    box->addWidget(label("单品拆解","sectionTitle"));
    if (look->items.isEmpty()) box->addWidget(label("暂无单品信息"));
    for (const auto& item : look->items) {
        auto* card = new QFrame; card->setObjectName("card"); auto* itemBox = new QVBoxLayout(card);
        itemBox->addWidget(label(item.name,"sectionTitle")); QStringList info{item.category,item.subcategory,item.color,item.material}; info.removeAll({});
        itemBox->addWidget(label(tags(info),"muted"));
        if (!item.role.isEmpty()) itemBox->addWidget(label("搭配作用："+item.role));
        if (!item.wearing.isEmpty()) itemBox->addWidget(label("穿法："+item.wearing));
        box->addWidget(card);
    }
    box->addWidget(label("影像来源与署名","sectionTitle")); field("摄影",look->photographer); field("发布者",look->publisher); field("来源",look->source); field("署名",look->attribution);
    auto* transfer = button("用我的衣服搭一套","inspirationTransfer"); box->addWidget(transfer,0,Qt::AlignLeft);
    auto* notice = label("仅传递造型及单品编号，不会生成搭配或添加到衣橱。","inspirationTransferNotice"); box->addWidget(notice);
    connect(transfer,&QPushButton::clicked,this,[this,id,look,notice]{ LookTransfer payload; payload.lookId=id; for (const auto& item : look->items) payload.itemIds.append(item.id);
        notice->setText("已发出造型与单品编号，供下一阶段使用；尚未生成搭配。"); emit transferRequested(payload);
    });
    scroll->setWidget(body); stack_->addWidget(scroll); stack_->setCurrentWidget(scroll);
}

void InspirationPage::showList() {
    stack_->setCurrentWidget(list_); stack_->removeWidget(detail_); detail_->hide(); detail_->setParent(nullptr); detail_->deleteLater(); detail_ = nullptr;
    rebuild(); list_->widget()->layout()->activate(); list_->verticalScrollBar()->setValue(savedScroll_);
    QTimer::singleShot(0,this,[this]{ if (!detail_) list_->verticalScrollBar()->setValue(savedScroll_); });
}
