#include "EditorialFlatLay.h"

#include <QBitmap>
#include <QGraphicsPixmapItem>
#include <QGraphicsScene>
#include <QGraphicsView>
#include <QLinearGradient>
#include <QMouseEvent>
#include <QPainter>
#include <QResizeEvent>
#include <QSet>
#include <QSignalBlocker>
#include <QStyleOptionGraphicsItem>
#include <QVBoxLayout>
#include <cmath>

namespace {
const QRectF page(0,0,570,410), area(15,35,540,345), studio(0,0,480,600);
QPixmap missingTile(const QString& id) {
    QPixmap tile(156,186); tile.fill(QColor("#ece5da")); QPainter p(&tile);
    p.drawText(tile.rect().adjusted(5,5,-5,-5),Qt::AlignCenter|Qt::TextWrapAnywhere,"缺件\n"+id); return tile;
}
enum Role { Top, Bottom, Shoe, Bag, Outer, Accent, Other };
enum Mode { Center, Diagonal, Layered, Editorial };
const char* const modes[] = {"center", "diagonal", "layered", "editorial"};
Role roleOf(const Garment& g) {
    const auto c = g.filterCategory();
    if (c == QStringLiteral("上衣") || c == QStringLiteral("连衣裙")) return Top;
    if (c == QStringLiteral("下装")) return Bottom;
    if (c == QStringLiteral("鞋履")) return Shoe;
    if (c == QStringLiteral("外套")) return Outer;
    if (c == QStringLiteral("配饰")) return Accent;
    if (c == QStringLiteral("包袋") || g.subcategory.contains(QStringLiteral("包"))) return Bag;
    if (c == QStringLiteral("包包及配饰")) return g.name.contains(QStringLiteral("包")) ? Bag : Accent;
    return Other;
}
Mode chooseMode(const QList<Role>& roles, const QString& cues) {
    if (roles.contains(Outer) || (roles.size() >= 3 && cues.contains(QStringLiteral("叠穿")))) return Layered;
    if (roles.contains(Accent) || roles.size() >= 6 || cues.contains(QStringLiteral("街区"))) return Editorial;
    if (cues.contains(QStringLiteral("咖啡")) || cues.contains(QStringLiteral("波点")) || cues.contains(QStringLiteral("裙"))) return Diagonal;
    return Center;
}
struct Slot { double x,y,w,h,angle; };
// Rows are compositions, columns garment roles. Dimensions are optical envelopes, not image crops.
const Slot plates[][7] = {
    {{.06,.01,.48,.65,-2},{.57,.03,.36,.90,2},{.12,.72,.27,.25,-6},{.36,.56,.25,.42,4},{},{.36,.62,.27,.33,2},{}},
    {{.48,.04,.44,.60,7},{.09,.32,.41,.65,-6},{.55,.71,.30,.25,8},{.18,.00,.29,.35,-6},{},{.23,.02,.28,.31,-3},{}},
    {{.32,.02,.27,.53,3},{.64,.02,.29,.93,4},{.14,.75,.29,.23,-7},{.41,.55,.24,.42,6},{.04,.04,.38,.68,-6},{.43,.61,.20,.31,3},{}},
    {{.07,.06,.51,.62,-8},{.57,.41,.35,.54,7},{.23,.72,.28,.24,-9},{.54,.01,.31,.37,7},{},{.53,.02,.32,.37,8},{}}
};
QList<Slot> compose(Mode mode, const QList<Role>& roles) {
    QList<Slot> result;
    QSet<int> seen;
    bool regular = roles.size() >= 3;
    for (auto r : roles) {
        const Slot s = plates[mode][r];
        regular &= s.w > 0 && !seen.contains(r);
        seen.insert(r); result.append(s);
    }
    if (regular && seen.contains(Bag) && seen.contains(Accent)) {
        result[roles.indexOf(Bag)] = {.53,.02,.24,.32,3};
        result[roles.indexOf(Accent)] = {.78,.04,.20,.28,7};
    }
    if (regular || roles.isEmpty()) return result;
    result.clear();
    const int n = roles.size(), cols = int(std::ceil(std::sqrt(n*1.35))), rows = (n+cols-1)/cols;
    const int columns = qMin(cols,n);
    for (int i=0;i<n;++i) {
        const int k = qMin(columns,n-i/columns*columns);
        result.append({(.5*(columns-k)+i%columns+.04)/columns,(i/columns+.04)/rows,.92/columns,.92/rows,0});
    }
    return result;
}
class Piece final : public QGraphicsPixmapItem {
public:
    Piece(const QPixmap& src, const QString& id) : fullCenter_(src.width()/2.,src.height()/2.) {
        QPainterPath silhouette;
        if (src.hasAlphaChannel()) {
            // Non-zero alpha retains the complete cutout; the bitmap mask defines the interactive silhouette.
            const auto img = src.toImage().convertToFormat(QImage::Format_ARGB32);
            QRect bounds;
            for (int y=0;y<img.height();++y) {
                const auto row = reinterpret_cast<const QRgb*>(img.constScanLine(y));
                int x=0, end=img.width()-1;
                while (x<=end && !qAlpha(row[x])) ++x;
                while (end>=x && !qAlpha(row[end])) --end;
                if (x<=end) bounds |= QRect(x,y,end-x+1,1);
            }
            if (!bounds.isEmpty()) cropOffset_=bounds.topLeft();
            setPixmap(bounds.isEmpty() ? src : src.copy(bounds));
            silhouette.addRegion(QRegion(pixmap().mask()));
        } else { setPixmap(src); silhouette.addRect(pixmap().rect()); }
        outline_ = silhouette.simplified();
        setData(0,id); setFlag(ItemIsSelectable); setTransformationMode(Qt::SmoothTransformation);
    }
    QPointF fullCenter() const { return fullCenter_-cropOffset_; }
    QPainterPath shape() const override { return outline_; }
    void place(const Slot& s) {
        const QRectF envelope(area.x()+s.x*area.width(),area.y()+s.y*area.height(),s.w*area.width(),s.h*area.height());
        const auto b = boundingRect(); QTransform rot; rot.rotate(s.angle);
        const auto turned = rot.mapRect(b);
        const auto scale = qMin(envelope.width()/turned.width(),envelope.height()/turned.height());
        QTransform transform; transform.translate(envelope.center().x(),envelope.center().y());
        transform.rotate(s.angle); transform.scale(scale,scale); transform.translate(-b.center().x(),-b.center().y());
        setTransform(transform);
    }
    void paint(QPainter* p, const QStyleOptionGraphicsItem*, QWidget*) override {
        p->drawPixmap(0,0,pixmap());
        if (!isSelected()) return;
        p->setBrush(Qt::NoBrush);
        QPen pen(QColor("#fff6df"),4); pen.setCosmetic(true); p->setPen(pen); p->drawPath(outline_);
        pen.setColor(QColor("#745039")); pen.setWidthF(1.6); p->setPen(pen); p->drawPath(outline_);
    }
private:
    QPointF fullCenter_, cropOffset_;
    QPainterPath outline_;
};
class SheetView final : public QGraphicsView {
public:
    using QGraphicsView::QGraphicsView;
    void resizeEvent(QResizeEvent* e) override { QGraphicsView::resizeEvent(e); fitInView(sceneRect(),Qt::KeepAspectRatio); }
    void drawBackground(QPainter* p,const QRectF& r) override {
        QLinearGradient wash(page.topLeft(),page.bottomRight()); wash.setColorAt(0,QColor("#f6f0e2")); wash.setColorAt(1,QColor("#e4d7c4")); p->fillRect(r,wash);
        if (sceneRect()==studio) return;
        QFont f(QStringLiteral("Georgia")); f.setItalic(true); f.setPixelSize(12); p->setFont(f); p->setPen(QColor("#695747"));
        p->drawText(QRectF(15,5,540,24),Qt::AlignVCenter,QStringLiteral("The Wardrobe Study"));
        p->drawText(QRectF(15,5,540,24),Qt::AlignVCenter|Qt::AlignRight,scene()->property("mode").toString().toUpper());
        p->setPen(QColor("#c5b7a4")); p->drawLine(15,30,555,30); p->drawLine(15,386,555,386);
        f.setItalic(false); f.setFamily(QStringLiteral("Segoe UI")); f.setPixelSize(9); f.setLetterSpacing(QFont::AbsoluteSpacing,1.2); p->setFont(f); p->setPen(QColor("#695747"));
        p->drawText(QRectF(15,386,540,24),Qt::AlignVCenter,QStringLiteral("CLOSET LAB   /   STYLING ARCHIVE"));
        const int count = scene()->property("count").toInt();
        p->drawText(QRectF(15,386,540,24),Qt::AlignVCenter|Qt::AlignRight,QStringLiteral("%1 PIECES").arg(count));
        if (!count) p->drawText(area,Qt::AlignCenter,QStringLiteral("暂无可展示的衣物"));
    }
    void mousePressEvent(QMouseEvent* e) override {
        if (e->button()==Qt::LeftButton) {
            auto* hit=itemAt(e->pos());
            if (auto* owner=qobject_cast<EditorialFlatLay*>(parentWidget())) owner->selectGarment(hit ? hit->data(0).toString() : QString());
            e->accept(); return;
        }
        QGraphicsView::mousePressEvent(e);
    }
};
}
EditorialFlatLay::EditorialFlatLay(const Catalog& catalog, QWidget* parent)
    : QWidget(parent), catalog_(catalog), sheet_(new QGraphicsScene(page,this)) {
    setObjectName(QStringLiteral("editorialFlatLay")); setAccessibleName(QStringLiteral("搭配平铺图"));
    setMinimumHeight(270); setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Preferred);
    auto* view = new SheetView(sheet_,this); view->setFrameShape(QFrame::NoFrame);
    view->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff); view->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    view->setRenderHints(QPainter::Antialiasing|QPainter::SmoothPixmapTransform);
    auto* box = new QVBoxLayout(this); box->setContentsMargins(0,0,0,0); box->addWidget(view);
    connect(sheet_,&QGraphicsScene::selectionChanged,this,[this] {
        const auto list=sheet_->selectedItems(); selectGarment(list.isEmpty()?QString():list.first()->data(0).toString());
    });
}
EditorialFlatLay::~EditorialFlatLay() {
    disconnect(sheet_, &QGraphicsScene::selectionChanged, this, nullptr);
}
void EditorialFlatLay::setOutfit(const QStringList& ids,const QStringList& tags,const QString& scene) {
    selectGarment({}); sheet_->clear(); savedLayers_.clear(); sheet_->setSceneRect(page);
    sheet_->views().first()->fitInView(page,Qt::KeepAspectRatio);
    QString cues=scene+tags.join(QLatin1Char(' ')); QStringList names; QList<Role> roles; QList<Piece*> pieces;
    for (const auto& id : ids) {
        const auto* g=catalog_.find(id); const auto name=g?g->name:"缺件 · "+id;
        auto src=g?catalog_.pixmap(*g,{640,640}):QPixmap();
        const auto studioPix=g?catalog_.pixmap(*g,{156,186}):QPixmap();
        double ratio=1;
        if (src.isNull() || studioPix.isNull()) src=missingTile(id);
        else if(src.size()==QSize(640,640) && studioPix.size()==QSize(156,186))ratio=640./156.;
        else if (src.width()>80 && studioPix.width()>18 && src.height()>80 && studioPix.height()>18) {
            // Catalog adds 40px / 9px transparent margins to these two image sizes.
            ratio=src.width()>src.height()?double(src.width()-80)/(studioPix.width()-18):double(src.height()-80)/(studioPix.height()-18);
        }
        names.append(name); if(g)cues+=g->name+g->subcategory+g->styleTags.join(QLatin1Char(' ')); roles.append(g?roleOf(*g):Other);
        auto* piece=new Piece(src,id); piece->setToolTip(name); piece->setData(1,pieces.size()); piece->setData(2,ratio); sheet_->addItem(piece); pieces.append(piece);
    }
    const auto mode=chooseMode(roles,cues); mode_=QLatin1String(modes[mode]);
    const auto placements=compose(mode,roles);
    for (int i=0;i<pieces.size();++i) { pieces[i]->place(placements[i]); pieces[i]->setZValue(roles[i]==Outer ? 0 : roles[i]==Bag || roles[i]==Accent ? 2 : 1); }
    setAccessibleDescription(names.join(QStringLiteral("、"))); sheet_->setProperty("count",int(pieces.size())); sheet_->setProperty("mode",mode_); sheet_->update();
}
QList<JournalLayer> EditorialFlatLay::layers() const {
    if (sheet_->sceneRect()==studio) return savedLayers_;
    QList<JournalLayer> result; result.resize(sheet_->items().size());
    const double fit=studio.width()/page.width();
    for(auto* item:sheet_->items()) {
        const auto* piece=static_cast<Piece*>(item); const auto t=item->sceneTransform();
        result[item->data(1).toInt()]={item->data(0).toString(),studio.center()+(piece->mapToScene(piece->fullCenter())-page.center())*fit,
            std::hypot(t.m11(),t.m12())*item->data(2).toDouble()*fit,std::atan2(t.m12(),t.m11())*180/std::acos(-1.),item->zValue()};
    }
    return result;
}
void EditorialFlatLay::setLayers(const QList<JournalLayer>& layers) {
    selectGarment({}); sheet_->clear(); savedLayers_=layers; sheet_->setSceneRect(studio); mode_="studio";
    QStringList names;
    for(const auto& l:layers) {
        const auto* g=catalog_.find(l.garmentId); if(!g)g=catalog_.findArchived(l.garmentId); const QString name=g?g->name:"缺件 · "+l.garmentId;
        auto src=g?catalog_.pixmap(*g,{156,186}):QPixmap(); if(src.isNull())src=missingTile(l.garmentId);
        auto* piece=new Piece(src,l.garmentId); sheet_->addItem(piece); piece->setToolTip(name); names<<name;
        QTransform t; t.translate(l.pos.x(),l.pos.y()); t.rotate(l.rotation); t.scale(l.scale,l.scale);
        t.translate(-piece->fullCenter().x(),-piece->fullCenter().y()); piece->setTransform(t); piece->setZValue(l.z);
    }
    setAccessibleDescription(names.join("、")); sheet_->setProperty("count",int(layers.size())); sheet_->setProperty("mode",mode_);
    sheet_->views().first()->fitInView(studio,Qt::KeepAspectRatio); sheet_->update();
}
void EditorialFlatLay::selectGarment(const QString& id) {
    QString actual;
    { QSignalBlocker guard(sheet_);
      for (auto* item : sheet_->items()) { const bool on=!id.isEmpty() && item->data(0).toString()==id; item->setSelected(on); if (on) actual=id; }
    }
    if (selected_!=actual) { selected_=actual; emit selectionChanged(actual); }
}
bool EditorialFlatLay::setGarmentPlacement(const QString& id,const QRectF& box,qreal angle) {
    if (sheet_->sceneRect()==studio || !box.isValid() || !QRectF(0,0,1,1).contains(box) || !std::isfinite(angle)) return false;
    for (auto* item : sheet_->items()) if (item->data(0).toString()==id) { static_cast<Piece*>(item)->place({box.x(),box.y(),box.width(),box.height(),angle}); return true; }
    return false;
}
