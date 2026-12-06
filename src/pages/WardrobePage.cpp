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
#include <QToolButton>
#include <QMenu>
#include <QAction>
#include <QMap>
#include <QScrollBar>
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
QString brandKey(const QString& value) { return value.simplified().toCaseFolded(); }
QStringList selected(QToolButton* box) {
    QStringList result;
    for (auto* a : box->menu()->actions()) if (a->isChecked()) result << a->data().toString();
    return result;
}
bool intersects(const QStringList& filter, const QStringList& values) {
    if (filter.isEmpty()) return true;
    if (values.isEmpty()) return filter.contains(QString());
    for (const auto& v : values) if (filter.contains(v)) return true;
    return false;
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
    auto multi = [&](const char* name, const QString& title) {
        auto* box = new QToolButton(this);
        box->setObjectName(name); box->setProperty("title",title); box->setText(title);
        box->setPopupMode(QToolButton::InstantPopup); box->setMenu(new QMenu(box));
        details->addWidget(box);
        connect(box->menu(), &QMenu::triggered, this, &WardrobePage::firstPage);
        return box;
    };
    season_ = multi("wardrobeSeason", "季节"); material_ = multi("wardrobeMaterial", "材质"); style_ = multi("wardrobeStyle", "风格");
    sort_ = combo(filters, "wardrobeSort", "目录顺序"); sort_->addItems({"名称顺序", "品牌顺序"});
    auto* clear = new QPushButton("清除筛选"); clear->setObjectName("wardrobeClear"); details->addWidget(clear);
    connect(clear, &QPushButton::clicked, this, &WardrobePage::resetFilters);
    details->addStretch();
    page->addLayout(details);
    populateFilters();
    count_ = label({}, "muted");
    auto* navigation = new QHBoxLayout;
    navigation->addWidget(count_,1);
    pageSize_ = combo(navigation,"wardrobePageSize","60 件/页"); pageSize_->setItemData(0,60); pageSize_->addItem("12 件/页",12); pageSize_->addItem("24 件/页",24);
    previous_ = new QPushButton("上一页"); next_ = new QPushButton("下一页");
    previous_->setObjectName("wardrobePrevious"); next_->setObjectName("wardrobeNext");
    navigation->addWidget(previous_); navigation->addWidget(next_); page->addLayout(navigation);
    connect(previous_,&QPushButton::clicked,this,[this]{ --pageIndex_; refresh(); scroll_->verticalScrollBar()->setValue(0); });
    connect(next_,&QPushButton::clicked,this,[this]{ ++pageIndex_; refresh(); scroll_->verticalScrollBar()->setValue(0); });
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
    connect(search_, &QLineEdit::textChanged, this, &WardrobePage::firstPage);
    connect(category_, &QComboBox::currentIndexChanged, this, [this] { populateFilters(); firstPage(); });
    for (auto* box : {brand_, color_, subcategory_, sort_, pageSize_})
        connect(box, &QComboBox::currentIndexChanged, this, &WardrobePage::firstPage);
    scroll_->viewport()->installEventFilter(this);
    refresh();
}

void WardrobePage::populateFilters() {
    auto insert = [](QComboBox* box, const QString& value) {
        if (!value.isEmpty() && box->findText(value) < 0) box->addItem(value);
    };
    const QSignalBlocker blocker(subcategory_), brandBlocker(brand_);
    const auto oldBrand = brand_->currentData();
    QMap<QString,int> counts;
    QMap<QString,QString> names;
    QMap<QToolButton*,QStringList> options;
    const auto old = subcategory_->currentText();
    while (subcategory_->count() > 1) subcategory_->removeItem(1);
    for (const auto& g : catalog_.garments) {
        insert(category_, g.filterCategory());
        if (!category_->currentIndex() || category_->currentText() == g.filterCategory()) insert(subcategory_, g.subcategory);
        const auto key = brandKey(g.brand); ++counts[key];
        if (!names.contains(key)) names[key] = key.isEmpty() ? QString("未设置") : g.brand.simplified();
        insert(color_, g.color.trimmed());
        auto collect = [&](QToolButton* box, QStringList items){ if (items.isEmpty()) items << QString(); options[box].append(items); };
        collect(season_, Catalog::values(g.season)); collect(material_, Catalog::values(g.material)); collect(style_, g.styleTags);
    }
    subcategory_->setCurrentIndex(qMax(0, subcategory_->findText(old)));
    while (brand_->count()>1) brand_->removeItem(1);
    brand_->setItemText(0,QString("全部品牌 (%1)").arg(catalog_.garments.size()));
    for (auto it=counts.cbegin(); it!=counts.cend(); ++it) brand_->addItem(QString("%1 (%2)").arg(names[it.key()]).arg(it.value()),it.key());
    brand_->setCurrentIndex(oldBrand.isValid() ? qMax(0,brand_->findData(oldBrand)) : 0);
    for (auto* box : {season_,material_,style_}) {
        const auto oldSelection = selected(box); box->menu()->clear();
        auto items=options.value(box); items.removeDuplicates(); items.sort();
        for (const auto& v : items) {
            auto* a=box->menu()->addAction(v.isEmpty()?QString("未设置"):v);
            a->setData(v); a->setCheckable(true); a->setChecked(oldSelection.contains(v));
        }
    }
}

void WardrobePage::showGarment(const QString& id) {
    if (!catalog_.find(id)) return;
    resetFilters();
    search_->setText(id);
}

void WardrobePage::firstPage() {
    pageIndex_ = 0; refresh(); scroll_->verticalScrollBar()->setValue(0);
}

void WardrobePage::resetFilters() {
    const QSignalBlocker searchBlock(search_);
    search_->clear();
    for (auto* box : {season_,material_,style_}) for (auto* a : box->menu()->actions()) a->setChecked(false);
    for (auto* box : {category_, subcategory_, brand_, color_, sort_}) {
        const QSignalBlocker blocker(box);
        box->setCurrentIndex(0);
    }
    populateFilters();
    firstPage();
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
    for (auto* field : {season, material, styles}) field->setPlaceholderText("多个值用逗号或顿号分隔");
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
        g.styleTags = Catalog::values(styles->text());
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
    auto selection = [](QToolButton* box) {
        const auto values=selected(box); const auto title=box->property("title").toString();
        QStringList labels=values; labels.replaceInStrings(QRegularExpression("^$"),"未设置");
        box->setText(values.isEmpty()?title:QString("%1 (%2)").arg(title).arg(values.size())); box->setToolTip(labels.join("、"));
        return values;
    };
    const auto seasons=selection(season_), materials=selection(material_), styles=selection(style_);
    QList<const Garment*> matches;
    for (const auto& garment : catalog_.garments) {
        if (category_->currentIndex() && category_->currentText() != garment.filterCategory()) continue;
        if (brand_->currentIndex() && brand_->currentData().toString() != brandKey(garment.brand)) continue;
        if (color_->currentIndex() && color_->currentText() != garment.color.trimmed()) continue;
        if (subcategory_->currentIndex() && subcategory_->currentText() != garment.subcategory) continue;
        if (!intersects(seasons,Catalog::values(garment.season)) || !intersects(materials,Catalog::values(garment.material)) || !intersects(styles,garment.styleTags)) continue;
        const auto tags = garment.tags();
        const auto searchable = garment.name + QLatin1Char(' ') + garment.id + QLatin1Char(' ') + tags.join(QLatin1Char(' '));
        if (!std::all_of(terms.begin(), terms.end(), [&searchable](const QString& term) {
            return searchable.contains(term, Qt::CaseInsensitive);
        })) continue;
        matches.append(&garment);
    }
    const int order=sort_->currentIndex();
    if (order) std::stable_sort(matches.begin(),matches.end(),[order](const Garment* a,const Garment* b){
        return QString::localeAwareCompare(order==1?a->name:brandKey(a->brand),order==1?b->name:brandKey(b->brand))<0;
    });
    const int total=int(matches.size()), sizePerPage=pageSize_->currentData().toInt();
    const int pages=qMax(1,(total+sizePerPage-1)/sizePerPage);
    pageIndex_=qBound(0,pageIndex_,pages-1);
    previous_->setEnabled(pageIndex_>0); next_->setEnabled(pageIndex_+1<pages);
    int shown=0;
    for (int i=pageIndex_*sizePerPage;i<qMin(total,(pageIndex_+1)*sizePerPage);++i) {
        const auto& garment=*matches[i];
        auto* card = new QFrame;
        card->setProperty("garmentId",garment.id);
        card->setObjectName(QStringLiteral("card"));
        auto* stack = new QVBoxLayout(card);
        stack->setContentsMargins(12, 12, 12, 12);
        stack->setSpacing(6);
        auto* meta = new QHBoxLayout;
        meta->addWidget(label(garment.filterCategory() + (catalog_.isPersonal(garment.id) ? " · 我的" : " · 示例"), "kicker"));
        auto* code = label(catalog_.isPersonal(garment.id) ? garment.id.left(8) : garment.id, "muted");
        code->setToolTip(garment.id);
        code->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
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
    count_->setText(QStringLiteral("单品目录   %1 / %2 件   ·   第 %3 / %4 页").arg(total).arg(catalog_.garments.size()).arg(pageIndex_+1).arg(pages));
    if (!shown) {
        grid_->addWidget(label(catalog_.garments.isEmpty() ? QStringLiteral("衣橱还是空的。点击“添加衣物”录入第一件单品。")
            : QStringLiteral("没有符合条件的衣物。请更换关键词或点击“清除筛选”。"), "muted"), 0, 0, 1, columns_);
    }
}
