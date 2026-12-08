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
// Ignore Catalog's synthetic 40 px margin when judging whether an image is a cutout.
QRect foreground(const QPixmap& src, Role role) {
    if (!src.hasAlphaChannel()) return {};
    const QImage img=src.toImage().convertToFormat(QImage::Format_ARGB32);
    const QRect inner=img.rect().adjusted(40,40,-40,-40);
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
struct Profile { Role role; double aspect; bool card; };
QList<Slot> compose(const QList<Profile>& items, QString& mode) {
    QList<int> garments, accessories; QList<Slot> slotsOut(items.size());
    for (int i=0;i<items.size();++i) (items[i].role<=Top ? garments : accessories).append(i);
    auto order=[&](int a,int b){return items[a].role!=items[b].role ? items[a].role<items[b].role : items[a].aspect<items[b].aspect;};
    std::stable_sort(garments.begin(),garments.end(),order); std::stable_sort(accessories.begin(),accessories.end(),order);
    auto grid=[&](const QList<int>& indices, QRectF zone){
        if (indices.isEmpty()) return;
        double aspect=0; for (int i:indices) aspect+=qBound(.35,items[i].aspect,2.8);
        const int n=int(indices.size()), cols=qBound(1,int(std::round(std::sqrt(n*zone.width()*area.width()/(zone.height()*area.height())/(aspect/n)))),n);
        const int rows=(n+cols-1)/cols;
        for (int k=0;k<n;++k) {
            const int count=qMin(cols,n-k/cols*cols); double w=zone.width()/count,h=zone.height()/rows;
            const auto& p=items[indices[k]]; const double fill=p.role==Jewel ? .97 : .92;
            slotsOut[indices[k]]={zone.x()+(k%cols+(1-fill)/2)*w,zone.y()+(k/cols+(1-fill)/2)*h,w*fill,h*fill,
                                  p.card || p.role==Jewel ? 0. : p.role==Belt || p.role==Scarf ? -5. : p.role==Bag ? 4. : 0.};
        }
    };
    QRectF body(0,0,1,1), side=body;
    if (!garments.isEmpty() && !accessories.isEmpty()) {
        const double rail=qBound(.27,.19+.065*accessories.size(),.48);
        body.setWidth(1-rail); side.setLeft(1-rail);
    }
    mode="center";
    if (!garments.isEmpty() && garments.size()>1 && (items[garments.first()].role<=Dress || items[garments.first()].aspect<.85)) {
        int hero=garments.takeFirst(); const double width=body.width()*(garments.size()==1 ? .54 : .46);
        grid({hero},QRectF(0,0,width,1)); body.setLeft(width); mode="layered";
    } else if (accessories.size()>1) mode="editorial";
    grid(garments,body); grid(accessories,side);
    // Each accessory claims a distinct cell near its natural position in the side rail.
    QList<Slot> cells; for (int i:accessories) cells.append(slotsOut[i]);
    for (int i:accessories) {
        QPointF anchor(.5,.5);
        switch (items[i].role) {
        case Hat: anchor={.55,.13}; break;
        case Glasses: anchor={.85,.22}; break;
        case Scarf: anchor={.22,.30}; break;
        case Belt: anchor={.25,.52}; break;
        case Bag: anchor={.72,.58}; break;
        case Gloves: anchor={.84,.70}; break;
        case Jewel: anchor={.30,.68}; break;
        case Shoe: anchor={.48,.90}; break;
        default: break;
        }
        const QPointF target(side.x()+side.width()*anchor.x(),side.y()+side.height()*anchor.y());
        auto distance=[&](const Slot& s){ return std::hypot((s.x+s.w/2-target.x())*area.width(),(s.y+s.h/2-target.y())*area.height()); };
        const auto it=std::min_element(cells.begin(),cells.end(),[&](const Slot& a,const Slot& b){return distance(a)<distance(b);});
        const double angle=slotsOut[i].angle; Slot cell=*it; cells.erase(it); cell.angle=angle;
        if (accessories.size()==1 && body!=side) {
            cell.h=qMin(cell.h,items[i].role==Scarf ? .64 : .42);
            cell.y=qBound(0.,target.y()-cell.h/2,1.-cell.h);
        }
        slotsOut[i]=cell;
    }
    return slotsOut;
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
        auto src=g?catalog_.pixmap(*g,{640,640}):QPixmap();
        const auto studioPix=g?catalog_.pixmap(*g,{156,186}):QPixmap();
        const Role role=g?roleOf(*g):Other;
        QRect crop=g && !catalog_.imagePath(*g).isEmpty() ? foreground(src,role) : QRect();
        const bool card=crop.isEmpty();
        if (card && g) { src=catalog_.pixmap(*g,{640,640},true); crop=src.rect().adjusted(40,40,-40,-40); }
        double ratio=1;
        if (src.isNull() || studioPix.isNull()) src=missingTile(id);
        else if(src.size()==QSize(640,640) && studioPix.size()==QSize(156,186))ratio=640./156.;
        else if (src.width()>80 && studioPix.width()>18 && src.height()>80 && studioPix.height()>18) {
            // Catalog adds 40px / 9px transparent margins to these two image sizes.
            ratio=src.width()>src.height()?double(src.width()-80)/(studioPix.width()-18):double(src.height()-80)/(studioPix.height()-18);
        }
        names.append(name);
        auto* piece=new Piece(src,id,crop,card); piece->setToolTip(name); piece->setData(1,pieces.size()); piece->setData(2,ratio); sheet_->addItem(piece); pieces.append(piece);
        profiles.append({role,piece->boundingRect().width()/piece->boundingRect().height(),card});
    }
    const auto placements=compose(profiles,mode_);
    for (int i=0;i<pieces.size();++i) { pieces[i]->place(placements[i]); pieces[i]->setZValue(profiles[i].role<=Top ? 1 : 2); }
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
