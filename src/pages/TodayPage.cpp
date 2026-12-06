#include "TodayPage.h"

#include <QFrame>
#include "widgets/EditorialFlatLay.h"
#include <QListWidget>
#include <QHBoxLayout>
#include <QLabel>
#include <QPixmap>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>

namespace {
QLabel* text(const QString& value, const char* style = "") {
    auto* label = new QLabel(value);
    label->setTextFormat(Qt::PlainText);
    label->setObjectName(QString::fromLatin1(style));
    label->setWordWrap(true);
    return label;
}

void clear(QLayout* layout) {
    while (layout->count() > 0) {
        auto* item = layout->takeAt(0);
        if (auto* widget = item->widget()) {
            widget->hide();
            widget->deleteLater();
        }
        delete item;
    }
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
    page->setContentsMargins(28, 24, 28, 24);
    page->setSpacing(14);
    auto* masthead = new QHBoxLayout;
    masthead->addWidget(text(QStringLiteral("CLOSET LAB   /   THE DAILY EDIT"), "kicker"), 1);
    edition_ = text({}, "kicker");
    masthead->addWidget(text(QStringLiteral("天气未接入   /   衣橱精选"), "muted"));
    masthead->addSpacing(14);
    masthead->addWidget(edition_);
    page->addLayout(masthead);
    page->addWidget(text(QStringLiteral("今日穿搭手记"), "pageTitle"));

    auto* card = new QFrame;
    card->setObjectName(QStringLiteral("card"));
    auto* row = new QHBoxLayout(card);
    row->setContentsMargins(22, 20, 22, 20);
    row->setSpacing(24);
    flatLay_ = new EditorialFlatLay(catalog_);
    row->addWidget(flatLay_, 5);
    auto* details = new QVBoxLayout;
    details->setSpacing(12);
    details->addWidget(text(QStringLiteral("LOOK NOTES   /   搭配档案"), "kicker"));
    name_ = text({}, "pageTitle");
    details->addWidget(name_);
    tags_ = text({}, "kicker");
    details->addWidget(tags_);
    scene_ = text({}, "muted");
    details->addWidget(scene_);
    details->addSpacing(3);
    details->addWidget(text(QStringLiteral("编辑思路"), "sectionTitle"));
    reason_ = text({}, "muted");
    details->addWidget(reason_);
    details->addStretch();
    edit_ = new QPushButton(QStringLiteral("编辑这套搭配"));
    edit_->setObjectName(QStringLiteral("primary"));
    details->addWidget(edit_);
    auto* actions = new QHBoxLayout;
    auto* next = new QPushButton(QStringLiteral("换一套"));
    next->setEnabled(catalog_.outfits.size() > 1);
    favorite_ = new QPushButton;
    favorite_->setCheckable(true);
    favorite_->setToolTip(QStringLiteral("仅在本次使用期间保存"));
    actions->addWidget(next);
    actions->addWidget(favorite_);
    details->addLayout(actions);
    contents_ = new QPushButton(QStringLiteral("查看单品"));
    contents_->setCheckable(true);
    details->addWidget(contents_);
    row->addLayout(details, 2);
    page->addWidget(card);
    pieces_ = new QListWidget;
    pieces_->setAccessibleName(QStringLiteral("本套单品清单"));
    pieces_->setViewMode(QListView::IconMode);
    pieces_->setMovement(QListView::Static);
    pieces_->setResizeMode(QListView::Adjust);
    pieces_->setIconSize(QSize(54,54));
    pieces_->setGridSize(QSize(130,98));
    pieces_->setFixedHeight(118);
    pieces_->hide();
    page->addWidget(pieces_);
    connect(contents_, &QPushButton::toggled, pieces_, &QWidget::setVisible);
    page->addWidget(text(QStringLiteral("翻阅其他搭配"), "sectionTitle"));
    alternatives_ = new QHBoxLayout;
    page->addLayout(alternatives_);
    page->addStretch();
    scroll->setWidget(body);
    root->addWidget(scroll);

    connect(next, &QPushButton::clicked, this, [this] {
        if (!catalog_.outfits.isEmpty()) {
            current_ = (current_ + 1) % catalog_.outfits.size();
            refresh();
        }
    });
    connect(favorite_, &QPushButton::clicked, this, [this](bool checked) {
        if (checked) favorites_.insert(current_);
        else favorites_.remove(current_);
        favorite_->setText(checked ? QStringLiteral("已收藏") : QStringLiteral("收藏"));
    });
    connect(edit_, &QPushButton::clicked, this, [this] {
        if (current_ < catalog_.outfits.size()) emit editRequested(catalog_.outfits.at(current_).items);
    });
    refresh();
}

void TodayPage::refresh() {
    pieces_->clear();
    contents_->setChecked(false);
    clear(alternatives_);
    const bool available = current_ < catalog_.outfits.size();
    favorite_->setEnabled(available);
    favorite_->setChecked(available && favorites_.contains(current_));
    favorite_->setText(favorite_->isChecked() ? QStringLiteral("已收藏") : QStringLiteral("收藏"));
    edit_->setEnabled(available);
    contents_->setEnabled(available);
    edition_->setText(QStringLiteral("LOOK   %1  /  %2").arg(available ? current_+1 : 0,2,10,QLatin1Char('0')).arg(catalog_.outfits.size(),2,10,QLatin1Char('0')));
    if (!available) {
        flatLay_->setOutfit({});
        tags_->clear(); scene_->clear();
        name_->setText(QStringLiteral("尚无搭配"));
        reason_->setText(QStringLiteral("添加衣物和搭配后，在这里查看每日推荐。"));
    } else {
        const auto& outfit = catalog_.outfits.at(current_);
        name_->setText(outfit.name);
        reason_->setText(outfit.reason.isEmpty() ? QStringLiteral("这套搭配尚未填写推荐理由。") : outfit.reason);
        flatLay_->setOutfit(outfit.items);
        tags_->setText(outfit.tags.join(QStringLiteral("   /   ")));
        scene_->setText(outfit.scene.isEmpty() ? QString() : QStringLiteral("场景  ·  %1").arg(outfit.scene));
        contents_->setText(QStringLiteral("查看单品  ·  %1 件").arg(outfit.items.size()));
        for (const auto& id : outfit.items) {
            const auto* garment = catalog_.find(id);
            if (!garment) continue;
            auto* entry = new QListWidgetItem(QIcon(catalog_.pixmap(*garment, QSize(96,96))), garment->name + '\n' + garment->color, pieces_);
            entry->setToolTip(garment->tags().join(QStringLiteral(" · ")));
        }
    }
    for (int offset = 1; offset <= 3 && offset < catalog_.outfits.size(); ++offset) {
        const int index = (current_ + offset) % catalog_.outfits.size();
        auto* button = new QPushButton(catalog_.outfits.at(index).name);
        button->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        button->setMinimumHeight(40);
        button->setToolTip(catalog_.outfits.at(index).reason);
        alternatives_->addWidget(button, 1);
        connect(button, &QPushButton::clicked, this, [this, index] { current_ = index; refresh(); });
    }
    if (!alternatives_->count()) alternatives_->addWidget(text(QStringLiteral("暂无其他推荐"), "muted"));
}
