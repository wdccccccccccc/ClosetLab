#include "WardrobePage.h"
#include "data/Weather.h"

#include <QComboBox>
#include <QCheckBox>
#include <QScreen>
#include <QMessageBox>
#include <QAbstractItemView>
#include <QMouseEvent>
#include <QKeyEvent>
#include <QPainter>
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
bool warmthApplies(const QString& category, const QString& subcategory) {
    return category != "包袋" && (category != "配饰" || subcategory == "帽子" || subcategory == "围巾" || subcategory == "手套");
}
QStringList missingFields(const Garment& g) {
    QStringList fields;
    if (g.subcategory.trimmed().isEmpty()) fields << "子类别";
    if (g.brand.trimmed().isEmpty()) fields << "品牌";
    if (Catalog::values(QString(g.color).replace("/", "、")).isEmpty()) fields << "颜色";
    if (Catalog::values(g.season).isEmpty()) fields << "季节";
    if (Catalog::values(g.material).isEmpty()) fields << "材质";
    if (g.styleTags.isEmpty()) fields << "风格";
    if (warmthApplies(g.category, g.subcategory) && (g.warmth.isEmpty() || g.warmth == "未知")) fields << "厚薄";
    return fields;
}
QString brandKey(const QString& value) { return value.simplified().toCaseFolded(); }
QStringList selected(QToolButton* box) {
    QStringList result;
    for (auto* a : box->menu()->actions()) if (a->isChecked()) result << a->data().toString();
    return result;
}
QStringList selected(QComboBox* box) {
    QStringList result;
    for(int i=1;i<box->count();++i) if(box->itemData(i,Qt::CheckStateRole).toInt()==Qt::Checked || box->currentIndex()==i) result<<box->itemData(i).toString();
    return result;
}
class CheckFilterCombo : public QComboBox {
public:
    std::function<void()> selectionChanged;
    void showPopup() override {
        auto* popup = new QFrame(this, Qt::Popup);
        popup->setAttribute(Qt::WA_DeleteOnClose);
        auto* layout = new QVBoxLayout(popup);
        auto* scroll = new QScrollArea;
        scroll->setWidgetResizable(true);
        auto* rows = new QWidget;
        auto* list = new QVBoxLayout(rows);
        list->setContentsMargins(4,4,4,4);
        const auto values = selected(this);
        for (int i=1; i<count(); ++i) {
            auto* check = new QCheckBox(itemText(i));
            check->setChecked(values.contains(itemData(i).toString()));
            list->addWidget(check);
            connect(check,&QCheckBox::toggled,this,[this,i](bool checked){
                const QSignalBlocker block(this);
                if (currentIndex()>0) setItemData(currentIndex(),Qt::Checked,Qt::CheckStateRole);
                setCurrentIndex(0);
                setItemData(i,checked?Qt::Checked:Qt::Unchecked,Qt::CheckStateRole);
                const auto n=selected(this).size();
                setItemText(0,n?QString("已选 %1 项").arg(n):property("allText").toString());
                selectionChanged();
            });
        }
        scroll->setWidget(rows);
        layout->addWidget(scroll);
        auto* done = new QPushButton("完成");
        layout->addWidget(done);
        connect(done,&QPushButton::clicked,popup,&QWidget::close);
        const QRect bounds=screen()->availableGeometry();
        popup->resize(qMin(bounds.width(),qMax(width(),rows->sizeHint().width()+48)),
                      qMin(bounds.height(),qMin(320,rows->sizeHint().height()+done->sizeHint().height()+40)));
        QPoint pos=mapToGlobal(QPoint(0,height()));
        if(pos.y()+popup->height()>bounds.bottom()+1) pos.setY(mapToGlobal(QPoint()).y()-popup->height());
        popup->move(qBound(bounds.left(),pos.x(),bounds.right()-popup->width()+1),qMax(bounds.top(),pos.y()));
        popup->show();
    }
};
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
    auto* manage = new QToolButton(this); manage->setObjectName("wardrobeExamples"); manage->setText("管理示例");
    manage->setMenu(new QMenu(manage)); manage->setPopupMode(QToolButton::InstantPopup);
    for (auto group : {Catalog::Examples::Clothing,Catalog::Examples::Accessories,Catalog::Examples::All}) {
        const QString scope = group==Catalog::Examples::All ? "全部示例" : group==Catalog::Examples::Clothing ? "示例衣物" : "示例配饰（含包袋）";
        manage->menu()->addAction("清除"+scope,this,[this,group]{manageExamples(group,true);});
    }
    manage->menu()->addAction("恢复全部示例",this,[this]{manageExamples(Catalog::Examples::All,false);});
    heading->addWidget(manage); heading->addWidget(add);
    page->addLayout(heading);
    connect(add, &QPushButton::clicked, this, [this]{ editGarment(); });
    auto* filters = new QHBoxLayout;
    search_ = new QLineEdit;
    search_->setObjectName("wardrobeSearch");
    search_->setClearButtonEnabled(true);
    search_->setPlaceholderText(QStringLiteral("搜索名称、货号、颜色、分类或品牌，可用空格组合"));
    filters->addWidget(search_, 1);
    auto combo = [](QHBoxLayout* row, const char* name, const QString& first, QComboBox* box = nullptr) {
        if (!box) box = new QComboBox;
        box->setObjectName(name);
        box->addItem(first);
        row->addWidget(box);
        return box;
    };
    category_ = combo(filters, "wardrobeCategory", "全部分类");
    subcategory_ = combo(filters, "wardrobeSubcategory", "全部子类");
    page->addLayout(filters);
    auto* details = new QHBoxLayout;
    auto checkCombo = [&](const char* name,const QString& first) {
        auto* box = new CheckFilterCombo;
        box->selectionChanged = [this]{ firstPage(); };
        return combo(details,name,first,box);
    };
    brand_ = checkCombo("wardrobeBrand", "全部品牌");
    color_ = checkCombo("wardrobeColor", "全部颜色");
    auto multi = [&](const char* name, const QString& title) {
        auto* box = new QToolButton(this);
        box->setObjectName(name); box->setProperty("title",title); box->setText(title);
        box->setPopupMode(QToolButton::InstantPopup); box->setMenu(new QMenu(box));
        details->addWidget(box);
        connect(box->menu(), &QMenu::triggered, this, &WardrobePage::firstPage);
        return box;
    };
    season_ = multi("wardrobeSeason", "季节"); material_ = multi("wardrobeMaterial", "材质"); style_ = multi("wardrobeStyle", "风格");
    warmth_ = multi("wardrobeWarmth", "厚薄"); source_ = multi("wardrobeSource", "来源");
    sort_ = combo(filters, "wardrobeSort", "目录顺序"); sort_->addItems({"名称顺序", "品牌顺序"});
    incomplete_ = new QPushButton("待完善"); incomplete_->setObjectName("wardrobeIncomplete");
    incomplete_->setCheckable(true); details->addWidget(incomplete_);
    connect(incomplete_, &QPushButton::toggled, this, &WardrobePage::firstPage);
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
    for(auto* box:{category_,subcategory_}) { box->view()->viewport()->installEventFilter(this); box->view()->installEventFilter(this); }
    scroll_->viewport()->installEventFilter(this);
    refresh();
}

void WardrobePage::populateFilters() {
    const QSignalBlocker blocker(subcategory_), brandBlocker(brand_), categoryBlock(category_), colorBlock(color_);
    const auto cats=selected(category_);
    QMap<QComboBox*,QMap<QString,int>> counts;
    QMap<QString,QString> names;
    QMap<QToolButton*,QStringList> options;
    for (const auto& g : catalog_.garments) {
        ++counts[category_][g.filterCategory()];
        if (intersects(cats,{g.filterCategory()})) ++counts[subcategory_][g.subcategory];
        const auto key = brandKey(g.brand); ++counts[brand_][key];
        if (!names.contains(key)) names[key] = key.isEmpty() ? QString("未设置") : g.brand.simplified();
        auto colors=Catalog::values(QString(g.color).replace("/", "、")); if(colors.isEmpty()) colors<<QString();
        for(const auto& v:colors) ++counts[color_][v];
        auto collect = [&](QToolButton* box, QStringList items){ if (items.isEmpty()) items << QString(); options[box].append(items); };
        collect(warmth_,{warmthApplies(g.category,g.subcategory) ? g.warmth : QString("不适用")}); collect(source_,{g.source==Garment::Source::Personal ? QString("个人") : QString("示例")});
        collect(season_, Catalog::values(g.season)); collect(material_, Catalog::values(g.material)); collect(style_, g.styleTags);
    }
    for(auto* box:{category_,subcategory_,brand_,color_}) {
        const auto values=selected(box); const auto active=box->currentData();
        if(!box->property("title").isValid()) box->setProperty("title",box->itemText(0));
        while(box->count()>1) box->removeItem(1);
        const auto& options=counts[box];
        for(auto it=options.begin();it!=options.end();++it) {
            const auto name=it.key().isEmpty()?QString("未设置"):box==brand_?names[it.key()]:it.key();
            box->addItem(QString("%1 (%2)").arg(name).arg(it.value()),it.key());
            box->setItemData(box->count()-1,values.contains(it.key()) && (!active.isValid() || active.toString()!=it.key())?Qt::Checked:Qt::Unchecked,Qt::CheckStateRole);
        }
        box->setCurrentIndex(active.isValid()?qMax(0,box->findData(active)):0);
        const auto count=selected(box).size();
        const auto allText=QString("%1 (%2)").arg(box->property("title").toString()).arg(catalog_.garments.size());
        box->setProperty("allText",allText);
        box->setItemText(0,count?QString("已选 %1 项").arg(count):allText);
    }
    for (auto* box : {season_,material_,style_,warmth_,source_}) {
        const auto oldSelection = selected(box); box->menu()->clear();
        auto items=options.value(box); items.removeDuplicates(); items.sort();
        for (const auto& v : items) {
            auto* a=box->menu()->addAction(v.isEmpty()?QString("未设置"):v);
            const auto count=options.value(box).count(v);
            QPixmap badge(22,16); badge.fill(Qt::transparent); QPainter p(&badge); p.setPen(QColor("#63594e")); p.drawText(badge.rect(),Qt::AlignCenter,QString::number(count)); p.end();
            a->setIcon(QIcon(badge)); a->setToolTip(QString("%1 件").arg(count)); a->setProperty("count",count);
            a->setData(v); a->setCheckable(true); a->setChecked(oldSelection.contains(v));
        }
    }
}

void WardrobePage::showGarment(const QString& id) {
    if (!catalog_.find(id)) return;
    resetFilters();
    search_->setText(id);
}

void WardrobePage::showAccessoryGroup(const QString& group) {
    resetFilters();
    accessoryGroup_=group;
    firstPage();
}

void WardrobePage::firstPage() {
    pageIndex_ = 0; refresh(); scroll_->verticalScrollBar()->setValue(0);
}

void WardrobePage::resetFilters() {
    accessoryGroup_.clear();
    const QSignalBlocker searchBlock(search_);
    const QSignalBlocker incompleteBlock(incomplete_);
    incomplete_->setChecked(false);
    search_->clear();
    for (auto* box : {season_,material_,style_,warmth_,source_}) for (auto* a : box->menu()->actions()) a->setChecked(false);
    for (auto* box : {category_, subcategory_, brand_, color_, sort_}) {
        const QSignalBlocker blocker(box);
        box->setCurrentIndex(0);
        if(box!=sort_) for(int i=1;i<box->count();++i) box->setItemData(i,Qt::Unchecked,Qt::CheckStateRole);
    }
    populateFilters();
    firstPage();
}

void WardrobePage::manageExamples(Catalog::Examples group,bool hide) {
    const int count=catalog_.exampleCount(group,!hide);
    const QString action=hide?"隐藏":"恢复";
    if (!count) { QMessageBox::information(this,"管理示例","没有需要"+action+"的示例。"); return; }
    const QString scope=group==Catalog::Examples::All ? "全部示例" : group==Catalog::Examples::Clothing ? "示例衣物" : "示例配饰（含包袋）";
    if (QMessageBox::question(this,"确认"+action,QString("%1：将%2 %3 件。个人衣物、图片、收藏及日历记录不会删除。").arg(scope,action).arg(count),QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes) return;
    QString error; if (!catalog_.setExamplesHidden(group,hide,&error)) { QMessageBox::warning(this,"未保存",error); return; }
    resetFilters(); emit inventoryChanged();
}

void WardrobePage::editGarment(QString editId) {
    const Garment* original=editId.isEmpty()?nullptr:catalog_.find(editId);
    if (!editId.isEmpty() && !original) return;
    QDialog dialog(this);
    dialog.setObjectName("addGarmentDialog");
    dialog.setWindowTitle(original ? "编辑衣物属性" : "添加衣物");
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
    auto update = [category, sub, original] {
        sub->clear();
        auto options = Catalog::subcategories(category->currentText());
        sub->setEditable(original || options.isEmpty());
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
    auto* warmth=new QComboBox; warmth->setObjectName("garmentWarmth"); warmth->addItems(Catalog::warmthLevels()); form->addRow("厚薄",warmth);
    if (original) {
        name->setText(original->name); category->setCurrentText(original->category);
        if (sub->findText(original->subcategory)<0) sub->addItem(original->subcategory);
        sub->setCurrentText(original->subcategory); color->setText(original->color); brand->setText(original->brand);
        season->setText(original->season); material->setText(original->material); styles->setText(original->styleTags.join("、")); warmth->setCurrentText(original->warmth);
    }
    auto updateWarmth = [=] {
        const bool applies=warmthApplies(category->currentText(), sub->currentText());
        warmth->setEnabled(applies);
        qobject_cast<QLabel*>(form->labelForField(warmth))->setText(applies ? "厚薄" : "厚薄（不适用）");
    };
    connect(category, &QComboBox::currentTextChanged, &dialog, updateWarmth);
    connect(sub, &QComboBox::currentTextChanged, &dialog, updateWarmth);
    updateWarmth();
    auto* image = field("图片（可选）", "garmentImage");
    auto* browse = new QPushButton("选择图片…");
    form->addRow(browse);
    if(original){ image->hide(); form->labelForField(image)->hide(); browse->hide(); }
    connect(browse, &QPushButton::clicked, &dialog, [&] {
        const auto path = QFileDialog::getOpenFileName(&dialog, "选择衣物图片", {}, "图片 (*.png *.jpg *.jpeg *.webp *.bmp)");
        if (!path.isEmpty()) image->setText(path);
    });
    auto* error = label({}, "muted");
    form->addRow(error);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
    form->addRow(buttons);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    QString id=editId;
    connect(buttons, &QDialogButtonBox::accepted, &dialog, [&] {
        Garment g;
        g.name = name->text(); g.category = category->currentText(); g.subcategory = sub->currentText().trimmed();
        g.brand = brand->text().trimmed(); g.color = color->text().trimmed();
        g.season = season->text().trimmed(); g.material = material->text().trimmed();
        g.styleTags = Catalog::values(styles->text());
        QString reason;
        g.id=id;
        if (warmth->isEnabled()) g.warmth=warmth->currentText();
        else if (original && !warmthApplies(original->category,original->subcategory)) g.warmth=original->warmth;
        if (!(original ? catalog_.updateGarment(g,&reason) : catalog_.addGarment(g, image->text().trimmed(), &id, &reason))) { error->setText(reason); return; }
        dialog.accept();
    });
    if (dialog.exec() == QDialog::Accepted) { if (original) { populateFilters(); firstPage(); } else showGarment(id); emit inventoryChanged(); }
}

bool WardrobePage::eventFilter(QObject* watched, QEvent* event) {
    if(event->type()==QEvent::MouseButtonRelease || event->type()==QEvent::KeyPress) for(auto* box:{category_,subcategory_}) {
        int row=-1;
        if(watched==box->view()->viewport() && event->type()==QEvent::MouseButtonRelease) row=box->view()->indexAt(static_cast<QMouseEvent*>(event)->position().toPoint()).row();
        if(watched==box->view() && event->type()==QEvent::KeyPress && static_cast<QKeyEvent*>(event)->key()==Qt::Key_Space) row=box->view()->currentIndex().row();
        if(row<0) continue;
        const auto values=selected(box);
        { const QSignalBlocker block(box); box->setCurrentIndex(0);
          for(int i=1;i<box->count();++i) box->setItemData(i,row && (values.contains(box->itemData(i).toString())!=(i==row))?Qt::Checked:Qt::Unchecked,Qt::CheckStateRole); }
        box->hidePopup(); populateFilters(); firstPage(); return true;
    }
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
    const auto warmth=selection(warmth_), sources=selection(source_);
    const auto categories=selected(category_),brands=selected(brand_),colors=selected(color_),subcategories=selected(subcategory_);
    QList<const Garment*> matches;
    int incompleteCount=0;
    for (const auto& garment : catalog_.garments) {
        if (!accessoryGroup_.isEmpty() && todayAccessoryGroup(garment)!=accessoryGroup_) continue;
        if (!intersects(categories,{garment.filterCategory()}) || !intersects(brands,{brandKey(garment.brand)}) ||
            !intersects(colors,Catalog::values(QString(garment.color).replace("/","、"))) || !intersects(subcategories,{garment.subcategory})) continue;
        if (!intersects(warmth,{warmthApplies(garment.category,garment.subcategory) ? garment.warmth : QString("不适用")}) || !intersects(sources,{garment.source==Garment::Source::Personal ? QString("个人") : QString("示例")})) continue;
        if (!intersects(seasons,Catalog::values(garment.season)) || !intersects(materials,Catalog::values(garment.material)) || !intersects(styles,garment.styleTags)) continue;
        const auto tags = garment.tags();
        const auto searchable = garment.name + QLatin1Char(' ') + garment.id + QLatin1Char(' ') + tags.join(QLatin1Char(' '));
        if (!std::all_of(terms.begin(), terms.end(), [&searchable](const QString& term) {
            return searchable.contains(term, Qt::CaseInsensitive);
        })) continue;
        if (!missingFields(garment).isEmpty()) ++incompleteCount;
        else if (incomplete_->isChecked()) continue;
        matches.append(&garment);
    }
    incomplete_->setText(QString("待完善 (%1)").arg(incompleteCount));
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
        caption.append(garment.styleTags); caption.append("厚薄："+(warmthApplies(garment.category,garment.subcategory) ? garment.warmth : QString("不适用")));
        const auto missing=missingFields(garment);
        if (!missing.isEmpty()) caption.append("待完善："+missing.join("、"));
        caption.removeAll(QString());
        stack->addWidget(label(caption.join(QStringLiteral("  /  ")), "muted"));
        auto* edit=new QPushButton("编辑属性"); edit->setObjectName("wardrobeEdit"); stack->addWidget(edit);
        connect(edit,&QPushButton::clicked,this,[this,id=garment.id]{ editGarment(id); });
        grid_->addWidget(card, shown / columns_, shown % columns_);
        ++shown;
    }
    count_->setText(QStringLiteral("%1   %2 / %3 件   ·   第 %4 / %5 页").arg(accessoryGroup_.isEmpty()?QString("单品目录"):"同类衣橱 · "+accessoryGroup_).arg(total).arg(catalog_.garments.size()).arg(pageIndex_+1).arg(pages));
    if (!shown) {
        grid_->addWidget(label(catalog_.garments.isEmpty() ? QStringLiteral("衣橱还是空的。点击“添加衣物”录入第一件单品。")
            : QStringLiteral("没有符合条件的衣物。请更换关键词或点击“清除筛选”。"), "muted"), 0, 0, 1, columns_);
    }
}
