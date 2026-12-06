#include "WardrobePage.h"

#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QRegularExpression>
#include <QSignalBlocker>
#include <QEvent>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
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

WardrobePage::WardrobePage(Catalog& catalog, QWidget* parent)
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
    connect(add, &QPushButton::clicked, this, &WardrobePage::addGarment);
    auto* filters = new QHBoxLayout;
    search_ = new QLineEdit;
    search_->setObjectName("wardrobeSearch");
    search_->setClearButtonEnabled(true);
    search_->setPlaceholderText(QStringLiteral("搜索名称、货号、颜色、分类或品牌，可用空格组合"));
    filters->addWidget(search_, 1);
    auto combo = [](QHBoxLayout* row, const char* name, const QString& first) {
        auto* box = new QComboBox;
        box->setObjectName(name);
        box->addItem(first);
        row->addWidget(box);
        return box;
    };
    category_ = combo(filters, "wardrobeCategory", "全部分类");
    subcategory_ = combo(filters, "wardrobeSubcategory", "全部子类");
    page->addLayout(filters);
    auto* details = new QHBoxLayout;
    brand_ = combo(details, "wardrobeBrand", "全部品牌");
    color_ = combo(details, "wardrobeColor", "全部颜色");
    season_ = combo(details, "wardrobeSeason", "全部季节");
    material_ = combo(details, "wardrobeMaterial", "全部材质");
    style_ = combo(details, "wardrobeStyle", "全部风格");
    details->addStretch();
    page->addLayout(details);
    populateFilters();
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
    connect(category_, &QComboBox::currentIndexChanged, this, [this] { populateFilters(); refresh(); });
    for (auto* box : {brand_, color_, subcategory_, season_, material_, style_})
        connect(box, &QComboBox::currentIndexChanged, this, &WardrobePage::refresh);
    scroll_->viewport()->installEventFilter(this);
    refresh();
}

void WardrobePage::populateFilters() {
    auto insert = [](QComboBox* box, const QString& value) {
        if (!value.isEmpty() && box->findText(value) < 0) box->addItem(value);
    };
    const QSignalBlocker blocker(subcategory_);
    const auto old = subcategory_->currentText();
    while (subcategory_->count() > 1) subcategory_->removeItem(1);
    for (const auto& g : catalog_.garments) {
        insert(category_, g.filterCategory());
        if (!category_->currentIndex() || category_->currentText() == g.filterCategory()) insert(subcategory_, g.subcategory);
        insert(brand_, g.brand.trimmed()); insert(color_, g.color.trimmed());
        insert(season_, g.season); insert(material_, g.material);
        for (const auto& tag : g.styleTags) insert(style_, tag);
    }
    subcategory_->setCurrentIndex(qMax(0, subcategory_->findText(old)));
}

void WardrobePage::showGarment(const QString& id) {
    if (!catalog_.find(id)) return;
    for (auto* box : {category_, subcategory_, brand_, color_, season_, material_, style_}) {
        const QSignalBlocker blocker(box);
        box->setCurrentIndex(0);
    }
    populateFilters();
    search_->setText(id);
    refresh();
}

void WardrobePage::addGarment() {
    QDialog dialog(this);
    dialog.setObjectName("addGarmentDialog");
    dialog.setWindowTitle("添加衣物");
    auto* form = new QFormLayout(&dialog);
    auto field = [form](const QString& title, const char* objectName) {
        auto* edit = new QLineEdit;
        edit->setObjectName(objectName);
        form->addRow(title, edit);
        return edit;
    };
    auto* name = field("名称 *", "garmentName");
    auto* category = new QComboBox;
    category->setObjectName("garmentCategory");
    category->addItems(Catalog::categories());
    form->addRow("分类 *", category);
    auto* sub = new QComboBox;
    sub->setObjectName("garmentSubcategory");
    form->addRow("子类别", sub);
    auto update = [category, sub] {
        sub->clear();
        auto options = Catalog::subcategories(category->currentText());
        sub->setEditable(options.isEmpty());
        sub->addItems(options);
    };
    connect(category, &QComboBox::currentTextChanged, &dialog, update);
    update();
    auto* color = field("颜色", "garmentColor");
    auto* brand = field("品牌", "garmentBrand");
    auto* season = field("季节", "garmentSeason");
    auto* material = field("材质", "garmentMaterial");
    auto* styles = field("风格标签", "garmentStyleTags");
    styles->setPlaceholderText("多个标签用逗号或空格分隔");
    auto* image = field("图片（可选）", "garmentImage");
    auto* browse = new QPushButton("选择图片…");
    form->addRow(browse);
    connect(browse, &QPushButton::clicked, &dialog, [&] {
        const auto path = QFileDialog::getOpenFileName(&dialog, "选择衣物图片", {}, "图片 (*.png *.jpg *.jpeg *.webp *.bmp)");
        if (!path.isEmpty()) image->setText(path);
    });
    auto* error = label({}, "muted");
    form->addRow(error);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
    form->addRow(buttons);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    QString id;
    connect(buttons, &QDialogButtonBox::accepted, &dialog, [&] {
        Garment g;
        g.name = name->text(); g.category = category->currentText(); g.subcategory = sub->currentText().trimmed();
        g.brand = brand->text().trimmed(); g.color = color->text().trimmed();
        g.season = season->text().trimmed(); g.material = material->text().trimmed();
        g.styleTags = styles->text().split(QRegularExpression("[,，、;；\\s]+"), Qt::SkipEmptyParts);
        g.styleTags.removeDuplicates();
        QString reason;
        if (!catalog_.addGarment(g, image->text().trimmed(), &id, &reason)) { error->setText(reason); return; }
        dialog.accept();
    });
    if (dialog.exec() == QDialog::Accepted) { showGarment(id); emit inventoryChanged(); }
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
        if (subcategory_->currentIndex() && subcategory_->currentText() != garment.subcategory) continue;
        if (season_->currentIndex() && season_->currentText() != garment.season) continue;
        if (material_->currentIndex() && material_->currentText() != garment.material) continue;
        if (style_->currentIndex() && !garment.styleTags.contains(style_->currentText())) continue;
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
        QStringList caption{garment.subcategory, garment.brand.trimmed(), garment.color.trimmed(), garment.season, garment.material};
        caption.append(garment.styleTags);
        caption.removeAll(QString());
        stack->addWidget(label(caption.join(QStringLiteral("  /  ")), "muted"));
        grid_->addWidget(card, shown / columns_, shown % columns_);
        ++shown;
    }
    count_->setText(QStringLiteral("COLLECTION   /   单品目录      %1 / %2 件").arg(shown).arg(catalog_.garments.size()));
    if (!shown) {
        grid_->addWidget(label(catalog_.garments.isEmpty() ? QStringLiteral("衣橱还是空的。点击“添加衣物”录入第一件单品。")
            : QStringLiteral("没有符合条件的衣物。试试其他关键词，或将分类、品牌和颜色切回全部。"), "muted"), 0, 0, 1, columns_);
    }
}
