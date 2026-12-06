#include "WardrobePage.h"

#include <QComboBox>
#include <QEvent>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPixmap>
#include <QPushButton>
#include <QScrollArea>
#include <QTimer>
#include <QVBoxLayout>
#include <algorithm>

namespace {
QLabel* label(const QString& value, const char* style) {
    auto* result = new QLabel(value);
    result->setObjectName(QString::fromLatin1(style));
    result->setTextFormat(Qt::PlainText);
    result->setWordWrap(true);
    return result;
}
}

WardrobePage::WardrobePage(const Catalog& catalog, QWidget* parent)
    : QWidget(parent), catalog_(catalog) {
    auto* page = new QVBoxLayout(this);
    page->setContentsMargins(28, 24, 28, 20);
    page->setSpacing(14);
    page->addWidget(label(QStringLiteral("WARDROBE   /   衣物档案"), "kicker"));
    auto* heading = new QHBoxLayout;
    heading->addWidget(label(QStringLiteral("我的衣橱"), "pageTitle"), 1);
    auto* add = new QPushButton(QStringLiteral("添加衣物"));
    add->setObjectName(QStringLiteral("primary"));
    heading->addWidget(add);
    page->addLayout(heading);
    connect(add, &QPushButton::clicked, this, [this] {
        QMessageBox::information(this, QStringLiteral("批量添加衣物"),
            QStringLiteral("此页用于浏览衣橱。批量添加时，请先备份现有目录 JSON，再参照其中的衣物记录追加单品。\n\n为每件衣物指定唯一 id，填写名称和分类，颜色、品牌可留空，并按现有记录的路径格式关联图片。保存后重新加载目录。"));
    });
    auto* filters = new QHBoxLayout;
    search_ = new QLineEdit;
    search_->setClearButtonEnabled(true);
    search_->setPlaceholderText(QStringLiteral("搜索名称、货号、颜色、分类或品牌，可用空格组合"));
    filters->addWidget(search_, 1);
    category_ = new QComboBox;
    category_->addItem(QStringLiteral("全部"));
    brand_ = new QComboBox;
    brand_->addItem(QStringLiteral("全部品牌"));
    color_ = new QComboBox;
    color_->addItem(QStringLiteral("全部颜色"));
    QStringList brands, colors;
    for (const auto& garment : catalog_.garments) {
        const auto group = garment.filterCategory();
        if (!group.isEmpty() && category_->findText(group) < 0) category_->addItem(group);
        const auto color = garment.color.trimmed();
        if (!color.isEmpty() && !colors.contains(color)) colors.append(color);
        const auto brand = garment.brand.trimmed();
        if (!brand.isEmpty() && !brands.contains(brand)) brands.append(brand);
    }
    brands.sort(Qt::CaseInsensitive);
    brand_->addItems(brands);
    colors.sort(Qt::CaseInsensitive);
    color_->addItems(colors);
    category_->setItemText(0, QStringLiteral("全部分类"));
    filters->addWidget(category_);
    filters->addWidget(brand_);
    filters->addWidget(color_);
    page->addLayout(filters);
    count_ = label({}, "muted");
    page->addWidget(count_);
    scroll_ = new QScrollArea;
    scroll_->setFrameShape(QFrame::NoFrame);
    scroll_->setWidgetResizable(true);
    scroll_->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
    scroll_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto* body = new QWidget;
    grid_ = new QGridLayout(body);
    grid_->setContentsMargins(0, 0, 4, 0);
    grid_->setSpacing(12);
    grid_->setAlignment(Qt::AlignTop);
    scroll_->setWidget(body);
    page->addWidget(scroll_, 1);
    connect(search_, &QLineEdit::textChanged, this, &WardrobePage::refresh);
    connect(category_, &QComboBox::currentIndexChanged, this, &WardrobePage::refresh);
    connect(brand_, &QComboBox::currentIndexChanged, this, &WardrobePage::refresh);
    connect(color_, &QComboBox::currentIndexChanged, this, &WardrobePage::refresh);
    scroll_->viewport()->installEventFilter(this);
    refresh();
}

bool WardrobePage::eventFilter(QObject* watched, QEvent* event) {
    if (watched == scroll_->viewport() && event->type() == QEvent::Resize) {
        const int target = std::max(1, (scroll_->viewport()->width() + 8) / 194);
        if (target != columns_) QTimer::singleShot(0, this, &WardrobePage::refresh);
    }
    return QWidget::eventFilter(watched, event);
}

void WardrobePage::refresh() {
    while (grid_->count() > 0) {
        auto* item = grid_->takeAt(0);
        delete item->widget();
        delete item;
    }
    for (int i = 0; i < columns_; ++i) grid_->setColumnStretch(i, 0);
    columns_ = std::max(1, (scroll_->viewport()->width() + 8) / 194);
    for (int i = 0; i < columns_; ++i) grid_->setColumnStretch(i, 1);
    const auto terms = search_->text().simplified().split(QLatin1Char(' '), Qt::SkipEmptyParts);
    int shown = 0;
    for (const auto& garment : catalog_.garments) {
        if (category_->currentIndex() && category_->currentText() != garment.filterCategory()) continue;
        if (brand_->currentIndex() && brand_->currentText() != garment.brand.trimmed()) continue;
        if (color_->currentIndex() && color_->currentText() != garment.color.trimmed()) continue;
        const auto tags = garment.tags();
        const auto searchable = garment.name + QLatin1Char(' ') + garment.id + QLatin1Char(' ') + tags.join(QLatin1Char(' '));
        if (!std::all_of(terms.begin(), terms.end(), [&searchable](const QString& term) {
            return searchable.contains(term, Qt::CaseInsensitive);
        })) continue;
        auto* card = new QFrame;
        card->setObjectName(QStringLiteral("card"));
        auto* stack = new QVBoxLayout(card);
        stack->setContentsMargins(12, 12, 12, 12);
        stack->setSpacing(6);
        auto* meta = new QHBoxLayout;
        meta->addWidget(label(garment.filterCategory(), "kicker"));
        auto* code = label(garment.id, "muted");
        code->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        meta->addWidget(code, 1);
        stack->addLayout(meta);
        const QSize size(146, 160);
        auto* image = label(garment.category, "catalogImage");
        image->setStyleSheet("background:#f4f1eb; border-radius:6px;");
        image->setAlignment(Qt::AlignCenter);
        image->setMinimumHeight(size.height());
        const auto pix = catalog_.pixmap(garment, size);
        if (!pix.isNull()) image->setPixmap(pix);
        stack->addWidget(image);
        stack->addWidget(label(garment.name, ""));
        QStringList caption{garment.brand.trimmed(), garment.color.trimmed()};
        caption.removeAll(QString());
        stack->addWidget(label(caption.join(QStringLiteral("  /  ")), "muted"));
        grid_->addWidget(card, shown / columns_, shown % columns_);
        ++shown;
    }
    count_->setText(QStringLiteral("COLLECTION   /   单品目录      %1 / %2 件").arg(shown).arg(catalog_.garments.size()));
    if (!shown) {
        grid_->addWidget(label(catalog_.garments.isEmpty() ? QStringLiteral("衣橱还是空的。点击“添加衣物”查看导入方法。")
            : QStringLiteral("没有符合条件的衣物。试试其他关键词，或将分类、品牌和颜色切回全部。"), "muted"), 0, 0, 1, columns_);
    }
}
