#include "EditorialFlatLay.h"

#include <QLinearGradient>
#include <QPainter>
#include <QSet>
#include <cmath>

namespace {
enum Role { Top, Bottom, Shoes, Bag, Outer, Other };
int roleOf(const Garment& g) {
    if (g.category == QStringLiteral("上衣")) return Top;
    if (g.category == QStringLiteral("下装")) return Bottom;
    if (g.category == QStringLiteral("鞋履")) return Shoes;
    if (g.filterCategory() == QStringLiteral("包包及配饰")) return Bag;
    if (g.category == QStringLiteral("外套")) return Outer;
    return Other;
}
struct Slot { double x,y,w,h,tilt; };
// Normalized garment envelopes in the printable area. Shoes and bags act as counterweights.
const Slot plates[][5] = {
    {{.04,.03,.49,.68,-6},{.56,.05,.37,.87,5},{.14,.71,.29,.25,-11},{.40,.69,.20,.28,7},{}},
    {{.40,.02,.24,.48,4},{.65,.03,.29,.89,5},{.15,.75,.27,.23,-8},{.46,.57,.19,.36,6},{.03,.06,.39,.70,-7}},
    {{.49,.03,.45,.62,7},{.08,.24,.41,.72,-6},{.55,.69,.29,.26,10},{.10,.01,.25,.27,-7},{}},
    {{.05,.09,.48,.68,-9},{.54,.35,.39,.51,8},{.26,.74,.26,.23,-10},{.62,.03,.26,.28,9},{}}
};
}
EditorialFlatLay::EditorialFlatLay(const Catalog& catalog, QWidget* parent)
    : QWidget(parent), catalog_(catalog) {
    setObjectName(QStringLiteral("editorialFlatLay"));
    setAccessibleName(QStringLiteral("搭配平铺图"));
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    setMinimumHeight(270);
}
void EditorialFlatLay::setOutfit(const QStringList& ids) {
    pieces_.clear();
    plate_ = 0;
    for (int i=0; i<catalog_.outfits.size(); ++i)
        if (catalog_.outfits.at(i).items == ids) { plate_ = i; break; }
    QSet<int> roles;
    QStringList names;
    for (const auto& id : ids) {
        const auto* g = catalog_.find(id);
        if (!g) continue;
        auto image = catalog_.pixmap(*g, QSize(640,640));
        if (image.isNull()) continue;
        auto shadow = image;
        QPainter ink(&shadow);
        ink.setCompositionMode(QPainter::CompositionMode_SourceIn);
        ink.fillRect(shadow.rect(), QColor(66,46,30,48));
        ink.end();
        const int role = roleOf(*g);
        pieces_.append({image,shadow,role,{},0});
        roles.insert(role);
        names.append(g->name);
    }
    setAccessibleDescription(names.join(QStringLiteral("、")));
    const int design = roles.contains(Outer) ? 1 : plate_%4 == 1 ? 0 : plate_%4;
    if (roles.size()==pieces_.size() && roles.contains(Top) && roles.contains(Bottom) && roles.contains(Bag) && roles.contains(Shoes) && !roles.contains(Other)) {
        for (auto& piece : pieces_) {
            const auto s = plates[design][piece.role];
            piece.box = QRectF(s.x,s.y,s.w,s.h);
            piece.angle = s.tilt;
        }
    } else if (!pieces_.isEmpty()) {
        // Split the sheet by visual weight, not by equal rows or a fixed number of pieces.
        auto weight = [&](int i) { return pieces_[i].role==Shoes || pieces_[i].role==Bag ? .65 : 1.30; };
        auto divide = [&](auto&& self, int begin, int end, QRectF r)->void {
            if (end-begin==1) {
                pieces_[begin].box=r.adjusted(.04*r.width(),.04*r.height(),-.04*r.width(),-.04*r.height());
                pieces_[begin].angle=begin%2 ? 4 : -4;
                return;
            }
            double total=0, partial=weight(begin);
            for (int k=begin;k<end;++k) total+=weight(k);
            int mid=begin+1;
            while(mid+1<end && std::abs(partial+weight(mid)-total*.5)<std::abs(partial-total*.5)) partial+=weight(mid++);
            QRectF a=r,b=r;
            if (r.width()*1.45>r.height()) { a.setWidth(r.width()*partial/total); b.setLeft(a.right()); }
            else { a.setHeight(r.height()*partial/total); b.setTop(a.bottom()); }
            self(self,begin,mid,a); self(self,mid,end,b);
        };
        divide(divide,0,pieces_.size(),QRectF(0,0,1,1));
    }
    update();
}
void EditorialFlatLay::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    QLinearGradient wash(0,0,width(),height());
    wash.setColorAt(0,QColor("#f6f0e2")); wash.setColorAt(1,QColor("#e4d7c4"));
    p.setPen(Qt::NoPen); p.setBrush(wash); p.drawRoundedRect(rect(),10,10);
    const QRectF area(13,34,qMax(1,width()-26),qMax(1,height()-65));
    QFont folio(QStringLiteral("Georgia")); folio.setPixelSize(12); folio.setItalic(true); p.setFont(folio);
    p.setPen(QColor("#695747"));
    p.drawText(QRect(15,7,width()-30,22),Qt::AlignLeft|Qt::AlignVCenter,QStringLiteral("The Wardrobe Study"));
    p.drawText(QRect(15,7,width()-30,22),Qt::AlignRight|Qt::AlignVCenter,QStringLiteral("Plate  %1").arg(plate_+1,2,10,QLatin1Char('0')));
    p.setPen(QColor("#c5b7a4")); p.drawLine(15,30,width()-15,30);
    p.drawLine(15,height()-24,width()-15,height()-24);
    if (pieces_.isEmpty()) p.drawText(area,Qt::AlignCenter,QStringLiteral("暂无可展示的衣物"));
    for (const auto& item : pieces_) {
        QRectF envelope(area.x()+area.width()*item.box.x(),area.y()+area.height()*item.box.y(),area.width()*item.box.width(),area.height()*item.box.height());
        QTransform turn; turn.rotate(item.angle);
        const auto rotated=turn.mapRect(QRectF(item.image.rect()));
        const auto scale=qMin(envelope.width()/rotated.width(),envelope.height()/rotated.height());
        const QSizeF sz=item.image.size()*scale;
        const QRectF dest(-sz.width()/2,-sz.height()/2,sz.width(),sz.height());
        p.save(); p.translate(envelope.center()); p.rotate(item.angle);
        p.drawPixmap(dest.translated(1.6,3.0),item.shadow,QRectF(item.shadow.rect()));
        p.drawPixmap(dest,item.image,QRectF(item.image.rect())); p.restore();
    }
    folio.setFamily(QStringLiteral("Segoe UI")); folio.setItalic(false); folio.setPixelSize(9); folio.setLetterSpacing(QFont::AbsoluteSpacing,1.4); p.setFont(folio); p.setPen(QColor("#695747"));
    p.drawText(QRect(15,height()-23,width()-30,22), Qt::AlignLeft|Qt::AlignVCenter,QStringLiteral("CLOSET LAB   /   STYLING ARCHIVE"));
    p.drawText(QRect(15,height()-23,width()-30,22), Qt::AlignRight|Qt::AlignVCenter,QStringLiteral("%1 PIECES").arg(pieces_.size()));
}
