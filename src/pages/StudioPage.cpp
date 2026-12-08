#include "StudioPage.h"
#include "widgets/GarmentItem.h"

#include <QComboBox>
#include <QFrame>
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
    auto* journal = new QHBoxLayout;
    root->addLayout(journal);
    journal->addWidget(label("拖动单品编排画布，保存后可从日历继续编辑。", "muted"), 1);
    auto* save = new QPushButton("保存到日历");
    auto* copy = new QPushButton("另存一套");
    calendarButton_ = new QPushButton("查看日历");
    journal->addWidget(save); journal->addWidget(copy); journal->addWidget(calendarButton_);
    connect(save, &QPushButton::clicked, this, [this] { emit saveJournalRequested(false); });
    connect(copy, &QPushButton::clicked, this, [this] { emit saveJournalRequested(true); });
    connect(calendarButton_, &QPushButton::clicked, this, [this] {
        if (calendarEditMode_ && composition() != baseline_ && !replaceCanvas(baseline_, editingId_)) return;
        emit openCalendarRequested();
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
    forward_->setToolTip("将选中单品向前移动一层");
    backward_->setToolTip("将选中单品向后移动一层");
    tools->addWidget(forward_);
    tools->addWidget(backward_);
    tools->addWidget(remove_);
    tools->addStretch();
    middle->addLayout(tools);
    scene_->setSceneRect(0, 0, 480, 600);
    middle->addWidget(new CanvasView(scene_), 1);

    auto* right = panel(row, 23);
    right->addWidget(label("图层", "sectionTitle"));
    right->addWidget(label("从前到后排列", "muted"));
    layers_ = new QListWidget;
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
    scale_->setRange(25, 200);
    right->addWidget(scaleValue_);
    right->addWidget(scale_);
    rotationValue_ = label({}, "muted");
    rotation_ = new QSlider(Qt::Horizontal);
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
    connect(scene_, &QGraphicsScene::selectionChanged, this, &StudioPage::refreshInspector);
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
    disconnect(scene_, nullptr, this, nullptr);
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

void StudioPage::setCalendarEditMode(bool active) {
    calendarEditMode_ = active;
    calendarButton_->setText(active ? "返回日历" : "查看日历");
}

void StudioPage::loadOutfit(const QStringList& ids) {
    if (replaceCanvas(journalLayout(ids), {})) setCalendarEditMode(false);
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
}

bool StudioPage::restoreRecord(const JournalRecord& record) {
    if (!replaceCanvas(record.layers, record.id)) return false;
    setCalendarEditMode(true);
    return true;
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
    markSaved(id); refreshInspector(); return true;
}
