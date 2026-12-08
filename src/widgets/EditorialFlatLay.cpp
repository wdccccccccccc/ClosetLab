#include "EditorialFlatLay.h"

#include <QBitmap>
#include <QGraphicsPixmapItem>
#include <QGraphicsScene>
#include <QGraphicsView>
#include <QLinearGradient>
#include <QMouseEvent>
#include <QPainter>
#include <QResizeEvent>
#include <algorithm>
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
enum Role { LongCoat, Dress, Bottom, Outer, Top, Hat, Glasses, Scarf, Belt, Bag, Gloves, Jewel, Shoe, Other };
Role roleOf(const Garment& g) {
    const auto c=g.filterCategory(), text=g.subcategory+g.name;
    if (c=="外套") return text.contains("大衣") || text.contains("风衣") || text.contains("长款") ? LongCoat : Outer;
    if (c=="连衣裙" || text.contains("连衣裙")) return Dress;
    if (c=="下装") return Bottom;
    if (c=="上衣") return Top;
    if (c=="鞋履") return Shoe;
    if (text.contains("帽")) return Hat;
    if (text.contains("镜")) return Glasses;
    if (text.contains("围巾") || text.contains("丝巾") || text.contains("披肩")) return Scarf;
    if (text.contains("腰带") || text.contains("皮带")) return Belt;
    if (text.contains("手套")) return Gloves;
    if (c=="包袋" || text.contains("包")) return Bag;
    if (c=="配饰" || c=="包包及配饰" || c=="首饰") return Jewel;
    return Other;
}
// Exclude the legacy nine logical pixels of padding from the alpha-quality check.
QRect foreground(const QPixmap& src, Role role) {
    if (!src.hasAlphaChannel()) return {};
    const QImage img=src.toImage().convertToFormat(QImage::Format_ARGB32);
    const int margin=qRound(9*src.devicePixelRatio());
    const QRect inner=img.rect().adjusted(margin,margin,-margin,-margin);
    if (inner.isEmpty()) return {};
    QRect bounds; int clear=0, solid=0, fringe=0;
    for (int y=inner.top();y<=inner.bottom();++y) {
        const auto* row=reinterpret_cast<const QRgb*>(img.constScanLine(y));
        int first=inner.right()+1, last=inner.left()-1;
        for (int x=inner.left();x<=inner.right();++x) {
            const int a=qAlpha(row[x]);
            if (a<=8) ++clear;
            else { if (a<112) ++fringe; else ++solid; first=qMin(first,x); last=x; }
        }
        if (last>=first) bounds|=QRect(first,y,last-first+1,1);
    }
    const int total=inner.width()*inner.height(), box=bounds.width()*bounds.height();
    if (clear<total*.04 || bounds.width()<4 || bounds.height()<4 || solid<24 || fringe>solid*2 ||
        solid<box*(role==Jewel || role==Glasses ? .012 : .035) ||
        solid<total*(role==Jewel || role==Glasses ? .0004 : .002)) return {};
    return bounds;
}
struct Slot { double x,y,w,h,angle; };
struct Profile { Role role; QSize size; QRegion ink; double density; bool card; };
int inkArea(const QRegion& r) {
    int sum=0; for (auto rect:r) sum+=rect.width()*rect.height(); return sum;
}
Profile profileOf(Role role,const QPixmap& image,bool card) {
    // Use a bounded alpha mask for placement; painting and picking retain the source detail.
    QImage sample=image.toImage().scaled(64,64,Qt::KeepAspectRatio,Qt::SmoothTransformation);
    sample=sample.convertToFormat(QImage::Format_ARGB32);
    QRegion ink;
    for (int y=0;y<sample.height();++y) {
        const auto row=reinterpret_cast<const QRgb*>(sample.constScanLine(y));
        for (int x=0;x<sample.width();) {
            if (qAlpha(row[x])<=8) { ++x; continue; }
            const int start=x++; while (x<sample.width() && qAlpha(row[x])>8) ++x;
            ink+=QRect(start,y,x-start,1);
        }
    }
    if (ink.isEmpty()) ink=sample.rect();
    return {role,sample.size(),ink,double(inkArea(ink))/(sample.width()*sample.height()),card};
}
struct ArtDirection { double x,y,span,tilt; };
ArtDirection direction(Role role) {
    switch (role) {
    case LongCoat: case Dress: return {.60,.51,265,5};
    case Bottom: return {.60,.61,218,6};
    case Outer: case Top: return {.58,.31,195,-6};
    case Hat: return {.77,.18,93,-10};
    case Glasses: return {.53,.16,85,9};
    case Scarf: return {.75,.34,132,-12};
    case Belt: return {.55,.55,111,13};
    case Bag: return {.78,.56,131,7};
    case Gloves: return {.86,.72,83,-8};
    case Jewel: return {.70,.27,76,3};
    case Shoe: return {.68,.84,126,-9};
    default: return {.65,.43,112,6};
    }
}
QList<Slot> compose(const QList<Profile>& items,QString& mode,QList<int>& order) {
    QList<Slot> result(items.size());
    auto weight=[](const Profile& p) {
        const double length=direction(p.role).span;
        const double aspect=double(qMin(p.size.width(),p.size.height()))/qMax(p.size.width(),p.size.height());
        return length*length*(.35+.65*p.density)*std::sqrt(aspect)*(p.role<=Top ? 3. : 1.);
    };
    for (int i=0;i<items.size();++i) order<<i;
    std::stable_sort(order.begin(),order.end(),[&](int a,int b){return weight(items[a])>weight(items[b]);});
    const Role lead=order.isEmpty() ? Other : items[order.first()].role;
    const bool stillLife=lead>Top, fullLength=lead==LongCoat || lead==Dress;
    mode=items.size()<2 ? "center" : stillLife ? "still life" : fullLength ? "layered" : "diagonal";
    const double crowd=qMin(1.,std::sqrt(5./qMax(1,int(items.size()))));
    QRegion occupied,protectedInk;
    for (int rank=0;rank<order.size();++rank) {
        const int i=order[rank]; const auto& p=items[i]; auto d=direction(p.role);
        const bool thin=p.role==Jewel || p.role==Glasses || p.role==Belt || p.density<.24;
        if (!rank) {
            d.x=items.size()==1 ? .46 : stillLife ? .39 : fullLength ? .26 : .34;
            d.y=stillLife ? .57 : fullLength ? .49 : .44;
            d.span=stillLife ? 170 : fullLength ? 306 : 264;
            d.tilt=fullLength ? -3 : -6;
        }
        if (p.card) d.tilt=0;
        double best=1e30; QRegion bestInk; bool foundClear=false;
        for (double shrink:{1.,.86,.73,.60,.46}) {
            for (double offset:{0.,-7.,7.}) {
                if (p.card && offset!=0) continue;
                const double angle=d.tilt+offset;
                QTransform turn; turn.rotate(angle);
                const auto rotated=turn.mapRect(QRectF(QPointF(),p.size));
                const double scale=qMin(d.span*crowd*shrink/qMax(p.size.width(),p.size.height()),
                    qMin((area.width()-10)/rotated.width(),(area.height()-10)/rotated.height()));
                const double w=rotated.width()*scale/area.width(),h=rotated.height()*scale/area.height();
                QTransform tr; tr.rotate(angle); tr.scale(scale,scale); tr.translate(-p.size.width()/2.,-p.size.height()/2.);
                const QRegion stamp=tr.map(p.ink); const int mass=qMax(1,inkArea(stamp));
                // A spiral probes both sides of the anchor, not just a dedicated accessory rail.
                for (int k=0;k<75;++k) {
                    const double rad=.060*std::sqrt(k),phi=k*2.399963+rank*.71;
                    const double x=qBound(w/2+.006,d.x+rad*std::cos(phi),1-w/2-.006);
                    const double y=qBound(h/2+.009,d.y+rad*1.42*std::sin(phi),1-h/2-.009);
                    const QRegion ink=stamp.translated(qRound(x*area.width()),qRound(y*area.height()));
                    const int overlap=inkArea(ink & occupied), core=inkArea(ink & protectedInk);
                    const bool clear=core==0 && (thin ? overlap==0 : overlap<=mass*.035);
                    const double score=(clear ? 0. : 1000.)+180.*(overlap+5*core)/mass+
                        std::hypot(x-d.x,(y-d.y)*.72)+(1-shrink)*.84+std::abs(offset)*.002;
                    if (score<best) { best=score; result[i]={x-w/2,y-h/2,w,h,angle}; bestInk=ink; foundClear=clear; }
                }
            }
            if (foundClear && best<(1-shrink+.13)*.84) break;
        }
        occupied|=bestInk;
        const auto bounds=bestInk.boundingRect();
        // Reserve the central silhouette; for jewellery and narrow straps reserve every strand.
        protectedInk|=thin || p.card ? bestInk : bestInk.intersected(bounds.adjusted(bounds.width()/6,bounds.height()/7,-bounds.width()/6,-bounds.height()/7));
    }
    return result;
}
class Piece final : public QGraphicsPixmapItem {
public:
    Piece(const QPixmap& src, const QString& id, QRect crop={}, bool card=false) : fullCenter_(src.width()/2.,src.height()/2.) {
        QPainterPath silhouette;
        if (!crop.isEmpty() || card) {
            if (crop.isEmpty()) crop=src.rect();
            cropOffset_=crop.topLeft();
            auto image=src.copy(crop);
            if (card) {
                QPixmap tile(image.size()); tile.fill(QColor("#faf7f0"));
                QPainter p(&tile); p.drawPixmap(0,0,image); p.setPen(QColor("#c9bbaa")); p.drawRect(tile.rect().adjusted(0,0,-1,-1)); p.end();
                setPixmap(tile); silhouette.addRect(tile.rect());
            } else { setPixmap(image); silhouette.addRegion(QRegion(image.mask())); }
        } else if (src.hasAlphaChannel()) {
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
    Q_UNUSED(tags); Q_UNUSED(scene);
    QStringList names; QList<Profile> profiles; QList<Piece*> pieces;
    for (const auto& id : ids) {
        const auto* g=catalog_.find(id); const auto name=g?g->name:"缺件 · "+id;
        auto src=g?catalog_.canvasPixmap(*g):QPixmap();
        if (src.isNull()) src=missingTile(id);
        const double ratio=src.devicePixelRatio();
        const Role role=g?roleOf(*g):Other;
        QRect crop=g && !catalog_.imagePath(*g).isEmpty() ? foreground(src,role) : QRect();
        const bool card=crop.isEmpty();
        const int padding=qRound(9*ratio);
        if (card && g) crop=src.rect().adjusted(padding,padding,-padding,-padding);
        // Piece crops in physical pixels. Convert its transform to logical units only at the journal boundary.
        src.setDevicePixelRatio(1);
        names.append(name);
        auto* piece=new Piece(src,id,crop,card); piece->setToolTip(name); piece->setData(1,pieces.size()); piece->setData(2,ratio); sheet_->addItem(piece); pieces.append(piece);
        profiles.append(profileOf(role,piece->pixmap(),card));
    }
    QList<int> order; const auto placements=compose(profiles,mode_,order);
    for (int rank=0;rank<order.size();++rank) { const int i=order[rank]; pieces[i]->place(placements[i]); pieces[i]->setZValue(rank+1); }
    setAccessibleDescription(names.join(QStringLiteral("、"))); sheet_->setProperty("count",int(pieces.size())); sheet_->setProperty("mode",mode_); sheet_->update();
}
QList<JournalLayer> EditorialFlatLay::layers() const {
    if (sheet_->sceneRect()==studio) return savedLayers_;
    QList<JournalLayer> result;
    const double fit=studio.width()/page.width();
    for(auto* item:sheet_->items(Qt::AscendingOrder)) {
        const auto* piece=static_cast<Piece*>(item); const auto t=item->sceneTransform();
        result.append({item->data(0).toString(),studio.center()+(piece->mapToScene(piece->fullCenter())-page.center())*fit,
            std::hypot(t.m11(),t.m12())*item->data(2).toDouble()*fit,std::atan2(t.m12(),t.m11())*180/std::acos(-1.),item->zValue()});
    }
    return result;
}
void EditorialFlatLay::setLayers(const QList<JournalLayer>& layers) {
    selectGarment({}); sheet_->clear(); savedLayers_=layers; sheet_->setSceneRect(studio); mode_="studio";
    QStringList names;
    for(const auto& l:layers) {
        const auto* g=catalog_.find(l.garmentId); if(!g)g=catalog_.findArchived(l.garmentId); const QString name=g?g->name:"缺件 · "+l.garmentId;
        auto src=g?catalog_.canvasPixmap(*g):QPixmap(); if(src.isNull())src=missingTile(l.garmentId);
        const double ratio=src.devicePixelRatio(); src.setDevicePixelRatio(1);
        auto* piece=new Piece(src,l.garmentId); sheet_->addItem(piece); piece->setToolTip(name); names<<name;
        QTransform t; t.translate(l.pos.x(),l.pos.y()); t.rotate(l.rotation); t.scale(l.scale/ratio,l.scale/ratio);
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
