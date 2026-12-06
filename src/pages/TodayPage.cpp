#include "TodayPage.h"

#include <QFrame>
#include <QGridLayout>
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
    page->addWidget(text(QStringLiteral("DAILY EDIT   /   每日穿搭"), "kicker"));
    auto* header = new QHBoxLayout;
    header->addWidget(text(QStringLiteral("欢迎回来，今天穿什么？"), "pageTitle"), 1);
    auto* weather = new QFrame;
    weather->setObjectName(QStringLiteral("card"));
    auto* forecast = new QVBoxLayout(weather);
    forecast->addWidget(text(QStringLiteral("WEATHER  /  天气"), "kicker"));
    forecast->addWidget(text(QStringLiteral("未接入天气数据"), "muted"));
    header->addWidget(weather);
    page->addLayout(header);

    auto* card = new QFrame;
    card->setObjectName(QStringLiteral("card"));
    auto* row = new QHBoxLayout(card);
    row->setContentsMargins(22, 20, 22, 20);
    row->setSpacing(24);
    auto* gallery = new QVBoxLayout;
    gallery->addWidget(text(QStringLiteral("FLAT LAY   /   搭配平铺"), "kicker"));
    flatLay_ = new QGridLayout;
    flatLay_->setSpacing(10);
    gallery->addLayout(flatLay_);
    gallery->addStretch();
    row->addLayout(gallery, 3);
    auto* details = new QVBoxLayout;
    details->setSpacing(12);
    details->addWidget(text(QStringLiteral("今日推荐"), "kicker"));
    name_ = text({}, "sectionTitle");
    details->addWidget(name_);
    details->addSpacing(8);
    details->addWidget(text(QStringLiteral("推荐理由"), "sectionTitle"));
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
    row->addLayout(details, 2);
    page->addWidget(card);
    page->addWidget(text(QStringLiteral("替代推荐"), "sectionTitle"));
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
    clear(flatLay_);
    clear(alternatives_);
    const bool available = current_ < catalog_.outfits.size();
    favorite_->setEnabled(available);
    favorite_->setChecked(available && favorites_.contains(current_));
    favorite_->setText(favorite_->isChecked() ? QStringLiteral("已收藏") : QStringLiteral("收藏"));
    edit_->setEnabled(available);
    if (!available) {
        name_->setText(QStringLiteral("尚无搭配"));
        reason_->setText(QStringLiteral("添加衣物和搭配后，在这里查看每日推荐。"));
    } else {
        const auto& outfit = catalog_.outfits.at(current_);
        name_->setText(outfit.name);
        reason_->setText(outfit.reason.isEmpty() ? QStringLiteral("这套搭配尚未填写推荐理由。") : outfit.reason);
        int index = 0;
        for (const auto& id : outfit.items) {
            const auto* garment = catalog_.find(id);
            if (!garment) continue;
            auto* tile = new QWidget;
            auto* stack = new QVBoxLayout(tile);
            stack->setContentsMargins(0, 0, 0, 0);
            stack->setSpacing(4);
            auto* image = text(garment->category, "muted");
            image->setAlignment(Qt::AlignCenter);
            const QSize size(144, 192);
            image->setMinimumHeight(size.height());
            const auto pix = catalog_.pixmap(*garment, size);
            if (!pix.isNull()) image->setPixmap(pix);
            stack->addWidget(image);
            auto* caption = text(garment->name);
            caption->setAlignment(Qt::AlignCenter);
            stack->addWidget(caption);
            flatLay_->addWidget(tile, index / 2, index % 2);
            ++index;
        }
    }
    if (!flatLay_->count()) flatLay_->addWidget(text(QStringLiteral("暂无可展示的衣物"), "muted"), 0, 0);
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
