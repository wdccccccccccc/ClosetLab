#include "StudioPage.h"
#include "widgets/GarmentItem.h"

#include <QComboBox>
#include <QFrame>
#include <QGraphicsScene>
#include <QGraphicsView>
#include <QHBoxLayout>
#include <QIcon>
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
    root->addWidget(label("从素材库添加单品，拖动到画布上组合你的造型。", "muted"));
    auto* row = new QHBoxLayout;
    row->setSpacing(10);
    root->addLayout(row, 1);

    auto* left = panel(row, 25);
    left->addWidget(label("素材库", "sectionTitle"));
    categories_ = new QComboBox;
    categories_->addItem("全部分类");
    for (const auto& garment : catalog_.garments) {
        const auto category = garment.filterCategory();
        if (!category.isEmpty() && categories_->findData(category) < 0)
            categories_->addItem(category, category);
    }
    left->addWidget(categories_);
    library_ = new QListWidget;
    library_->setIconSize(QSize(40, 50));
    library_->setTextElideMode(Qt::ElideRight);
    library_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    left->addWidget(library_, 1);
    add_ = new QPushButton("添加到画布");
    add_->setObjectName("primary");
    left->addWidget(add_);

    auto* middle = panel(row, 52);
    middle->addWidget(label("搭配画布", "sectionTitle"));
    scene_->setSceneRect(0, 0, 480, 600);
    middle->addWidget(new CanvasView(scene_), 1);

    auto* right = panel(row, 23);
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
    right->addStretch();
    remove_ = new QPushButton("删除选中单品");
    right->addWidget(remove_);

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
    refreshLibrary();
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
    auto* item = new GarmentItem(garment.id, catalog_.pixmap(garment, QSize(156, 186)));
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

void StudioPage::refreshInspector() {
    const auto* item = selected();
    const auto* garment = item ? catalog_.find(item->garmentId()) : nullptr;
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

void StudioPage::loadOutfit(const QStringList& ids) {
    scene_->clear();
    QList<const Garment*> garments;
    for (const auto& id : ids) {
        if (const auto* garment = catalog_.find(id)) garments.append(garment);
    }
    if (!garments.isEmpty()) {
        const int columns = int(std::ceil(std::sqrt(double(garments.size()))));
        const int rows = int((garments.size() + columns - 1) / columns);
        const qreal width = scene_->width() / columns, height = scene_->height() / rows;
        for (qsizetype i = 0; i < garments.size(); ++i) {
            auto* item = addItem(*garments[i], QPointF((i % columns + 0.5) * width, (i / columns + 0.5) * height));
            item->setScale(std::clamp(std::min(width / 168, height / 198), 0.25, 1.0));
        }
    }
    refreshInspector();
}
