#include "StudioPage.h"
#include "widgets/GarmentItem.h"

#include <QComboBox>
#include <QFrame>
#include <QCheckBox>
#include <QDateEdit>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QRegularExpression>
#include <QGraphicsScene>
#include <QGraphicsView>
#include <QHBoxLayout>
#include <QIcon>
#include <QMessageBox>
#include <QLabel>
#include <QListWidget>
#include <QPainter>
#include <QPushButton>
#include <QResizeEvent>
#include <QSignalBlocker>
#include <QSlider>
#include <QTabBar>
#include <QScopedValueRollback>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>

namespace {
class CanvasView final : public QGraphicsView {
public:
    explicit CanvasView(QGraphicsScene* scene) : QGraphicsView(scene) {
        setFrameShape(QFrame::NoFrame);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setBackgroundBrush(QColor("#eae7e0"));
        setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Expanding);
    }
protected:
    void resizeEvent(QResizeEvent* event) override {
        QGraphicsView::resizeEvent(event);
        fitInView(sceneRect(), Qt::KeepAspectRatio);
    }
    void drawBackground(QPainter* painter, const QRectF& rect) override {
        QGraphicsView::drawBackground(painter, rect);
        painter->fillRect(sceneRect(), QColor("#fffdf8"));
    }
};

QLabel* label(const QString& text, const QString& style) {
    auto* widget = new QLabel(text);
    widget->setObjectName(style);
    widget->setWordWrap(true);
    return widget;
}

QVBoxLayout* panel(QHBoxLayout* row, int stretch) {
    auto* frame = new QFrame;
    frame->setObjectName("card");
    frame->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Expanding);
    auto* layout = new QVBoxLayout(frame);
    layout->setContentsMargins(12, 14, 12, 14);
    layout->setSpacing(10);
    row->addWidget(frame, stretch);
    return layout;
}
}

StudioPage::StudioPage(const Catalog& catalog, QWidget* parent)
    : QWidget(parent), catalog_(catalog), scene_(new QGraphicsScene(this)) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(16, 16, 16, 16);
    root->setSpacing(8);
    root->addWidget(label("STYLE STUDIO", "kicker"));
    root->addWidget(label("搭配工作室", "pageTitle"));
    auto* strip = new QHBoxLayout;
    tabs_ = new QTabBar;
    tabs_->setObjectName("studioTabs");
    tabs_->setTabsClosable(true); tabs_->setExpanding(false); tabs_->setUsesScrollButtons(true);
    tabs_->setStyleSheet("QTabBar::tab { background:#eee3d6; color:#634936; padding:5px 12px; margin-right:3px; border-radius:4px; } QTabBar::tab:selected { background:#81492d; color:white; font-weight:bold; }");
    auto* newTab = new QPushButton("+"); newTab->setObjectName("studioNewTab");
    newTab->setToolTip("新建空白搭配"); newTab->setAccessibleName("新建搭配标签");
    strip->addWidget(tabs_); strip->addWidget(newTab); strip->addStretch(); root->addLayout(strip);
    auto* journal = new QHBoxLayout;
    root->addLayout(journal);
    sourceLabel_ = label({}, "muted");
    journal->addWidget(sourceLabel_, 1);
    auto* save = new QPushButton("保存到日历");
    copyButton_ = new QPushButton("另存一套");
    calendarButton_ = new QPushButton;
    workButton_ = new QPushButton;
    workButton_->setObjectName("studioSaveWork"); save->setObjectName("studioSaveCalendar");
    copyButton_->setObjectName("studioSaveCopy"); calendarButton_->setObjectName("studioReturn"); sourceLabel_->setObjectName("studioSource");
    journal->addWidget(workButton_); journal->addWidget(save); journal->addWidget(copyButton_); journal->addWidget(calendarButton_);
    setSource(Source::Studio);
    connect(workButton_, &QPushButton::clicked, this, [this] { saveWork(source_ != Source::Today, false); });
    connect(save, &QPushButton::clicked, this, [this] {
        if (source_ == Source::Today || source_ == Source::Portfolio) saveWork(source_ == Source::Portfolio, true);
        else saveCalendar(false);
    });
    connect(copyButton_, &QPushButton::clicked, this, [this] { saveCalendar(true); });
    connect(calendarButton_, &QPushButton::clicked, this, [this] {
        if (source_ != Source::Studio && composition() != baseline_ && !replaceCanvas(baseline_, editingId_)) return;
        returnToSource();
    });
    auto* row = new QHBoxLayout;
    row->setSpacing(10);
    root->addLayout(row, 1);

    auto* left = panel(row, 25);
    left->addWidget(label("素材库", "sectionTitle"));
    categories_ = new QComboBox;
    categories_->setObjectName("studioCategory");
    left->addWidget(categories_);
    library_ = new QListWidget;
    library_->setObjectName("studioLibrary");
    library_->setIconSize(QSize(40, 50));
    library_->setTextElideMode(Qt::ElideRight);
    library_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    left->addWidget(library_, 1);
    add_ = new QPushButton("添加到画布");
    add_->setObjectName("primary");
    left->addWidget(add_);

    auto* middle = panel(row, 52);
    middle->addWidget(label("COMPOSITION   /   搭配画布", "kicker"));
    auto* tools = new QHBoxLayout;
    forward_ = new QPushButton("前移");
    backward_ = new QPushButton("后移");
    remove_ = new QPushButton("删除");
    forward_->setObjectName("studioLayerForward"); backward_->setObjectName("studioLayerBackward"); remove_->setObjectName("studioRemoveLayer");
    forward_->setToolTip("将选中单品向前移动一层");
    backward_->setToolTip("将选中单品向后移动一层");
    tools->addWidget(forward_);
    tools->addWidget(backward_);
    tools->addWidget(remove_);
    tools->addStretch();
    middle->addLayout(tools);
    scene_->setSceneRect(0, 0, 480, 600);
    view_ = new CanvasView(scene_); view_->setObjectName("studioCanvas"); middle->addWidget(view_, 1);

    auto* right = panel(row, 23);
    right->addWidget(label("图层", "sectionTitle"));
    right->addWidget(label("从前到后排列", "muted"));
    layers_ = new QListWidget;
    layers_->setObjectName("studioLayers");
    layers_->setMinimumHeight(64);
    layers_->setTextElideMode(Qt::ElideRight);
    layers_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    right->addWidget(layers_, 1);
    right->addWidget(label("单品属性", "sectionTitle"));
    name_ = label({}, "sectionTitle");
    details_ = label({}, "muted");
    right->addWidget(name_);
    right->addWidget(details_);
    scaleValue_ = label({}, "muted");
    scale_ = new QSlider(Qt::Horizontal);
    scale_->setObjectName("studioScale");
    scale_->setRange(25, 200);
    right->addWidget(scaleValue_);
    right->addWidget(scale_);
    rotationValue_ = label({}, "muted");
    rotation_ = new QSlider(Qt::Horizontal);
    rotation_->setObjectName("studioRotation");
    rotation_->setRange(-180, 180);
    right->addWidget(rotationValue_);
    right->addWidget(rotation_);
    connect(forward_, &QPushButton::clicked, this, [this] { moveLayer(-1); });
    connect(backward_, &QPushButton::clicked, this, [this] { moveLayer(1); });
    connect(layers_, &QListWidget::currentRowChanged, this, [this](int row) {
        const auto items = scene_->items(Qt::DescendingOrder);
        {
            const QSignalBlocker block(scene_);
            scene_->clearSelection();
            if (row >= 0 && row < items.size()) items.at(row)->setSelected(true);
        }
        refreshInspector();
    });

    connect(categories_, &QComboBox::currentIndexChanged, this, &StudioPage::refreshLibrary);
    connect(library_, &QListWidget::currentRowChanged, this, [this](int index) { add_->setEnabled(index >= 0); });
    connect(library_, &QListWidget::itemDoubleClicked, this, &StudioPage::addSelected);
    connect(add_, &QPushButton::clicked, this, &StudioPage::addSelected);
    connect(tabs_, &QTabBar::currentChanged, this, &StudioPage::activate);
    connect(tabs_, &QTabBar::tabCloseRequested, this, &StudioPage::closeTab);
    connect(newTab, &QPushButton::clicked, this, &StudioPage::addTab);
    addTab();
    connect(scale_, &QSlider::valueChanged, this, [this](int value) {
        if (auto* item = selected()) item->setScale(value / 100.0);
        scaleValue_->setText(QString("缩放 · %1%").arg(value));
    });
    connect(rotation_, &QSlider::valueChanged, this, [this](int value) {
        if (auto* item = selected()) item->setRotation(value);
        rotationValue_->setText(QString("旋转 · %1°").arg(value));
    });
    connect(remove_, &QPushButton::clicked, this, [this] {
        if (auto* item = selected()) {
            scene_->removeItem(item);
            delete item;
            refreshInspector();
        }
    });
    refreshInventory();
    refreshInspector();
}

void StudioPage::refreshInventory() {
    const QSignalBlocker blocker(categories_);
    const auto current = categories_->currentData();
    categories_->clear();
    categories_->addItem("全部分类");
    for (const auto& g : catalog_.garments) {
        const auto group = g.filterCategory();
        if (!group.isEmpty() && categories_->findData(group) < 0) categories_->addItem(group, group);
    }
    categories_->setCurrentIndex(qMax(0, categories_->findData(current)));
    refreshLibrary();
    for (auto* layer : scene_->items()) if (auto* item=qgraphicsitem_cast<GarmentItem*>(layer))
        if (const auto* g=catalog_.findArchived(item->garmentId())) item->setToolTip(g->name);
    refreshInspector();
}

StudioPage::~StudioPage() {
    for (const auto& tab : documents_) disconnect(tab.scene, nullptr, this, nullptr);
}

void StudioPage::addTab() {
    Tab tab;
    tab.scene = documents_.isEmpty() && scene_ ? scene_ : new QGraphicsScene(this);
    tab.scene->setSceneRect(0, 0, 480, 600);
    connect(tab.scene, &QGraphicsScene::selectionChanged, this, [this, s=tab.scene] {
        if (s == scene_) refreshInspector();
    });
    connect(tab.scene, &QGraphicsScene::changed, this, [this, s=tab.scene] {
        if (s == scene_) updateTab();
    });
    documents_.append(tab);
    const int index = tabs_->addTab("未命名搭配");
    for (auto side : {QTabBar::LeftSide, QTabBar::RightSide})
        if (auto* button = tabs_->tabButton(index, side)) button->setObjectName("studioCloseTab");
    tabs_->setCurrentIndex(index);
}

void StudioPage::stash() {
    if (active_ < 0) return;
    auto& tab = documents_[active_];
    tab.id = editingId_; tab.baseline = baseline_; tab.draft = draft_;
    tab.source = source_; tab.todayDate = todayEditDate_; tab.calendarDate = calendarDate_;
    updateTab();
}

void StudioPage::activate(int index) {
    if (index < 0 || index == active_) return;
    stash(); active_ = index;
    const auto& tab = documents_.at(index);
    scene_ = tab.scene; view_->setScene(scene_);
    baseline_ = tab.baseline; editingId_ = tab.id; draft_ = tab.draft;
    todayEditDate_ = tab.todayDate; calendarDate_ = tab.calendarDate; setSource(tab.source);
    refreshActiveWork(); refreshInspector(); updateTab();
}

void StudioPage::refreshActiveWork() {
    if (!store_ || editingId_.isEmpty() || composition() != baseline_) return;
    if (const auto* saved = store_->find(editingId_)) {
        if (saved->layers != draft_.layers) replaceCanvas(saved->layers, saved->id);
        draft_ = *saved; updateTab();
    }
}

void StudioPage::updateTab() {
    if (active_ < 0) return;
    QString title = draft_.title.isEmpty() ? QStringLiteral("未命名搭配") : draft_.title;
    if (composition() != baseline_) title.prepend("* ");
    if (tabs_->tabText(active_) != title) tabs_->setTabText(active_, title);
    tabs_->setTabData(active_, editingId_);
}

void StudioPage::saveCalendar(bool copy) {
    if (!copy && !canUpdate()) return;
    if (source_ == Source::Calendar && calendarDate_.isValid()) emit prepareCalendarSave(calendarDate_);
    emit saveJournalRequested(copy);
}

bool StudioPage::resolveDirty() {
    if (composition() == baseline_) return true;
    QMessageBox prompt(QMessageBox::Question, "未保存的搭配", "是否保存「" + tabs_->tabText(active_) + "」的修改？",
                       QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, this);
    prompt.setObjectName("studioClosePrompt"); prompt.setDefaultButton(QMessageBox::Cancel);
    const int action = prompt.exec();
    if (action == QMessageBox::Discard) return true;
    if (action != QMessageBox::Save) return false;
    QScopedValueRollback<bool> closing(resolvingClose_, true);
    if (source_ == Source::Calendar) saveCalendar(false);
    else saveWork(source_ != Source::Today, false);
    return composition() == baseline_;
}

void StudioPage::closeTab(int index) {
    if (index < 0 || index >= documents_.size()) return;
    const int previous = active_;
    tabs_->setCurrentIndex(index);
    if (!resolveDirty()) { tabs_->setCurrentIndex(previous); return; }
    auto* removed = scene_;
    active_ = -1; scene_ = nullptr; view_->setScene(nullptr);
    documents_.removeAt(index);
    { QSignalBlocker blocker(tabs_); tabs_->removeTab(index); }
    disconnect(removed, nullptr, this, nullptr); delete removed;
    if (documents_.isEmpty()) addTab();
    else {
        if (previous != index) tabs_->setCurrentIndex(previous > index ? previous - 1 : previous);
        activate(tabs_->currentIndex());
    }
}

bool StudioPage::confirmExit() {
    const int previous = active_;
    for (int i = 0; i < documents_.size(); ++i) {
        tabs_->setCurrentIndex(i);
        if (!resolveDirty()) return false;
    }
    tabs_->setCurrentIndex(previous);
    return true;
}

void StudioPage::refreshLibrary() {
    const auto category = categories_->currentData().toString();
    library_->clear();
    for (const auto& garment : catalog_.garments) {
        if (!category.isEmpty() && garment.filterCategory() != category) continue;
        auto* item = new QListWidgetItem(QIcon(catalog_.pixmap(garment, QSize(40, 50))), garment.name, library_);
        item->setData(Qt::UserRole, garment.id);
        item->setToolTip(garment.name);
    }
    library_->setCurrentRow(library_->count() ? 0 : -1);
    add_->setEnabled(library_->currentItem() != nullptr);
}

GarmentItem* StudioPage::addItem(const Garment& garment, const QPointF& center) {
    const QSize size(156, 186);
    const auto pix = catalog_.pixmap(garment, size);
    auto* item = new GarmentItem(garment.id, pix);
    const auto existing = scene_->items(Qt::DescendingOrder);
    item->setZValue(existing.isEmpty() ? 0 : existing.first()->zValue() + 1);
    item->setPos(center);
    item->setToolTip(garment.name);
    scene_->addItem(item);
    return item;
}

void StudioPage::addSelected() {
    if (!library_->currentItem()) return;
    const auto* garment = catalog_.find(library_->currentItem()->data(Qt::UserRole).toString());
    if (!garment) return;
    const int offset = int(scene_->items().size() % 5) * 14;
    scene_->clearSelection();
    addItem(*garment, scene_->sceneRect().center() + QPointF(offset, offset))->setSelected(true);
}

GarmentItem* StudioPage::selected() const {
    const auto items = scene_->selectedItems();
    return items.size() == 1 ? qgraphicsitem_cast<GarmentItem*>(items.first()) : nullptr;
}

void StudioPage::moveLayer(int offset) {
    auto* item = selected();
    if (!item) return;
    const auto order = scene_->items(Qt::DescendingOrder);
    const auto next = order.indexOf(item) + offset;
    if (next < 0 || next >= order.size()) return;
    auto* neighbor = order.at(next);
    const auto z = item->zValue();
    item->setZValue(neighbor->zValue());
    neighbor->setZValue(z);
    refreshInspector();
}

void StudioPage::refreshInspector() {
    auto* item = selected();
    const auto order = scene_->items(Qt::DescendingOrder);
    const int row = int(order.indexOf(item));
    const QSignalBlocker layerBlock(layers_);
    while (layers_->count() > order.size()) delete layers_->takeItem(layers_->count() - 1);
    for (int i = 0; i < order.size(); ++i) {
        if (layers_->count() == i) layers_->addItem(QString());
        layers_->item(i)->setText(order.at(i)->toolTip());
        layers_->item(i)->setToolTip(order.at(i)->toolTip());
    }
    layers_->setCurrentRow(row);
    forward_->setEnabled(row > 0);
    backward_->setEnabled(row >= 0 && row + 1 < order.size());
    const auto* garment = item ? catalog_.find(item->garmentId()) : nullptr;
    if (item && !garment) garment=catalog_.findArchived(item->garmentId());
    name_->setText(garment ? garment->name : QStringLiteral("未选中单品"));
    details_->setText(garment ? garment->tags().join(" · ")
                             : QStringLiteral("点击画布上的一件单品以调整属性。"));
    const QSignalBlocker scaleBlock(scale_), rotationBlock(rotation_);
    scale_->setEnabled(item != nullptr);
    rotation_->setEnabled(item != nullptr);
    remove_->setEnabled(item != nullptr);
    scale_->setValue(item ? qRound(item->scale() * 100) : 100);
    rotation_->setValue(item ? qRound(item->rotation()) : 0);
    scaleValue_->setText(QString("缩放 · %1%").arg(scale_->value()));
    rotationValue_->setText(QString("旋转 · %1°").arg(rotation_->value()));
}

void StudioPage::setSource(Source source) {
    source_ = source;
    const bool today = source == Source::Today, style = source == Source::Portfolio;
    sourceLabel_->setText(today ? "编辑来源：今日穿搭" : style ? "编辑来源：风格手记" : source == Source::Calendar ? "编辑来源：穿搭日历" : "自由编排 · 搭配工作室");
    calendarButton_->setText(today ? "取消 / 返回今日" : style ? "取消 / 返回手记" : source == Source::Calendar ? "返回日历" : "查看日历");
    workButton_->setText(today ? "保存今日搭配" : "保存到风格手记");
    copyButton_->setVisible(!today && !style);
}

void StudioPage::setCalendarEditMode(bool active) {
    setSource(active ? Source::Calendar : Source::Studio);
    if (!active) todayEditDate_ = {};
}

void StudioPage::returnToSource() {
    if (source_ == Source::Today) emit openTodayRequested();
    else if (source_ == Source::Portfolio) emit openPortfolioRequested();
    else emit openCalendarRequested();
}

bool StudioPage::startEdit(const JournalRecord& record, Source source) {
    const QDate started = QDate::currentDate();
    if (record.diary) return false;
    stash();
    int match = -1;
    for (int i = 0; i < documents_.size(); ++i) {
        const auto& tab = documents_.at(i);
        if ((!record.id.isEmpty() && record.id == tab.id) ||
            (record.id.isEmpty() && source == Source::Today && tab.id.isEmpty() && tab.source == source &&
             tab.todayDate == started && tab.draft.layers == record.layers && tab.draft.title == record.title)) { match = i; break; }
    }
    if (match >= 0) {
        tabs_->setCurrentIndex(match);
        if (composition() == baseline_) {
            if (draft_.layers != record.layers) replaceCanvas(record.layers, record.id);
            draft_ = record;
        }
    } else {
        if (source_ != Source::Studio || !editingId_.isEmpty() || !baseline_.isEmpty() || !composition().isEmpty()) addTab();
        replaceCanvas(record.layers, record.id); draft_ = record;
    }
    todayEditDate_ = source == Source::Today ? started : QDate();
    setSource(source); updateTab();
    return true;
}

bool StudioPage::canUpdate() {
    if (!store_) return true;
    const auto* saved = store_->find(editingId_);
    const auto* linked = source_ == Source::Today ? store_->todayWork(todayEditDate_) : nullptr;
    if ((!editingId_.isEmpty() && (!saved || saved->diary)) || (saved && (saved->layers != draft_.layers || saved->updatedAt != draft_.updatedAt)) || (source_ == Source::Today && (linked ? linked->id : QString()) != editingId_)) {
        QMessageBox::warning(this, "作品已更新", "原作品或今日关联已更新，未覆盖您的草稿。请放弃本标签修改后从原入口重新打开。");
        return false;
    }
    return true;
}

void StudioPage::saveWork(bool portfolio, bool calendar) {
    if (!store_ || !canUpdate()) return;
    const auto* saved = store_->find(editingId_);
    if ((!editingId_.isEmpty() && !saved) || (saved && saved->diary)) {
        QMessageBox::warning(this, "无法更新", "原作品不存在或不是搭配作品。"); return;
    }
    JournalRecord work = saved ? *saved : draft_;
    work.layers = composition();
    if (work.layers.isEmpty()) { QMessageBox::warning(this, "无法保存", "请先添加至少一件单品。"); return; }
    const auto previousDates = work.calendarDates;
    const auto openedVersion = work.updatedAt;
    QDialog dialog(this);
    dialog.setObjectName("studioWorkDialog"); dialog.setWindowTitle("保存搭配作品");
    QFormLayout form(&dialog);
    QLineEdit title(work.title.isEmpty() ? QStringLiteral("我的搭配") : work.title);
    title.setObjectName("studioWorkTitle");
    QPlainTextEdit notes(work.notes);
    QLineEdit tags(work.styleTags.join("，"));
    QCheckBox includePortfolio("收录到风格手记"), includeCalendar("添加到穿搭日历");
    includePortfolio.setChecked(work.portfolio || portfolio);
    includePortfolio.setEnabled(!work.portfolio && !portfolio);
    includeCalendar.setChecked(calendar);
    QDateEdit date(source_ == Source::Today ? todayEditDate_ : QDate::currentDate());
    date.setCalendarPopup(true); date.setEnabled(calendar);
    connect(&includeCalendar, &QCheckBox::toggled, &date, &QDateEdit::setEnabled);
    form.addRow("标题", &title); form.addRow("说明", &notes); form.addRow("风格标签（逗号分隔）", &tags);
    form.addRow(&includePortfolio); form.addRow(&includeCalendar, &date);
    QDialogButtonBox buttons(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
    form.addRow(&buttons);
    connect(&buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(&buttons, &QDialogButtonBox::accepted, &dialog, [&] {
        work.calendarDates = previousDates;
        work.title = title.text().trimmed();
        if (work.title.isEmpty()) { title.setFocus(); return; }
        work.notes = notes.toPlainText();
        work.styleTags.clear();
        for (const auto& part : tags.text().split(QRegularExpression("[,，、]"))) {
            const auto tag = part.trimmed();
            if (!tag.isEmpty() && !work.styleTags.contains(tag)) work.styleTags.append(tag);
        }
        work.portfolio = includePortfolio.isChecked();
        if (includeCalendar.isChecked() && !work.calendarDates.contains(date.date())) work.calendarDates.append(date.date());
        if (source_ == Source::Today && !work.todayDates.contains(todayEditDate_)) work.todayDates.append(todayEditDate_);
        if (!canUpdate()) return;
        if (const auto* latest = store_->find(editingId_); latest && latest->updatedAt != openedVersion) {
            QMessageBox::warning(&dialog, "作品已更新", "保存窗口打开后作品发生变化，请取消并重新保存。"); return;
        }
        if (!store_->save(work)) { QMessageBox::warning(&dialog, "保存失败", store_->error()); return; }
        dialog.accept();
    });
    if (dialog.exec() != QDialog::Accepted) return;
    markSaved(work.id);
    draft_ = work;
    emit worksChanged();
    if (!resolvingClose_ && source_ != Source::Studio) returnToSource();
}

void StudioPage::loadOutfit(const QStringList& ids) {
    if (!editingId_.isEmpty() || !baseline_.isEmpty() || !composition().isEmpty() || source_ != Source::Studio) addTab();
    replaceCanvas(journalLayout(ids), {}); draft_ = {}; setCalendarEditMode(false); updateTab();
}

QList<JournalLayer> StudioPage::composition() const {
    QList<JournalLayer> result;
    for (auto* g : scene_->items(Qt::AscendingOrder))
        if (auto* item = qgraphicsitem_cast<GarmentItem*>(g))
            result.append({item->garmentId(), item->pos(), item->scale(), item->rotation(), item->zValue()});
    return result;
}

void StudioPage::markSaved(const QString& id) {
    editingId_ = id;
    baseline_ = composition();
    if (store_) if (const auto* saved = store_->find(id)) {
        draft_ = *saved;
        if (source_ == Source::Calendar) calendarDate_ = saved->date;
    }
    updateTab();
}

bool StudioPage::restoreRecord(const JournalRecord& record) {
    return startEdit(record, Source::Calendar);
}

bool StudioPage::replaceCanvas(const QList<JournalLayer>& layers, const QString& id) {
    if (composition() != baseline_ && QMessageBox::question(this, "替换画布", "放弃尚未保存的画布修改？", QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) return false;
    {
        const QSignalBlocker block(scene_);
        scene_->clear();
        for (const auto& layer : layers) {
            GarmentItem* item;
            const auto* g=catalog_.find(layer.garmentId);
            if (!g && !id.isEmpty()) g=catalog_.findArchived(layer.garmentId);
            if (g) item = addItem(*g, layer.pos);
            else {
                QPixmap tile(156, 186); tile.fill(QColor("#ece5da"));
                QPainter p(&tile); p.drawText(tile.rect().adjusted(5,5,-5,-5), Qt::AlignCenter | Qt::TextWrapAnywhere, "缺件\n" + layer.garmentId); p.end();
                item = new GarmentItem(layer.garmentId, tile);
                item->setToolTip("缺件 · " + layer.garmentId); scene_->addItem(item); item->setPos(layer.pos);
            }
            item->setScale(layer.scale); item->setRotation(layer.rotation); item->setZValue(layer.z);
        }
    }
    editingId_ = id; baseline_ = composition(); refreshInspector(); updateTab(); return true;
}
