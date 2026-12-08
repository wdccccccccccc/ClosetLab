#pragma once
#include "data/Catalog.h"
#include "data/JournalStore.h"
#include <QDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QScreen>
#include <QVBoxLayout>
#include <algorithm>

namespace WorkDetail {
inline QPixmap render(const Catalog& catalog, QList<JournalLayer> layers, QSize size) {
    QPixmap result(size); result.fill(QColor("#fffaf0"));
    QPainter p(&result); p.setRenderHint(QPainter::SmoothPixmapTransform);
    const double zoom = std::min(size.width() / 480., size.height() / 600.);
    p.translate((size.width() - 480 * zoom) / 2, (size.height() - 600 * zoom) / 2); p.scale(zoom, zoom);
    std::stable_sort(layers.begin(), layers.end(), [](const auto& a, const auto& b){ return a.z < b.z; });
    for (const auto& l : layers) {
        p.save(); p.translate(l.pos); p.rotate(l.rotation); p.scale(l.scale, l.scale);
        const auto* garment = catalog.find(l.garmentId);
        const auto image = garment ? catalog.pixmap(*garment, {156,186}) : QPixmap();
        if (!image.isNull()) {
            const auto s = image.deviceIndependentSize(); p.drawPixmap(QPointF(-s.width()/2, -s.height()/2), image);
        } else { const QRect tile(-78,-93,156,186); p.fillRect(tile,QColor("#dacbbd")); p.drawText(tile,Qt::AlignCenter,garment ? garment->name : "缺件"); }
        p.restore();
    }
    return result;
}
inline QString dates(const QList<QDate>& list) {
    QStringList values; for (const auto& date : list) values << date.toString(Qt::ISODate);
    return values.isEmpty() ? QStringLiteral("无") : values.join("、");
}
enum Action { Close, Edit, Unlink, Delete };
inline Action open(QWidget* owner, const Catalog& catalog, JournalRecord r, QDate calendarDate = {}, bool editable = true) {
    QDialog dlg(owner); dlg.setWindowTitle("作品详情 · " + r.title); QVBoxLayout layout(&dlg);
    const QSize available = owner->window()->size().boundedTo(owner->screen()->availableGeometry().size());
    const QSize target = QSize(920, 700).boundedTo(available - QSize(44, 72));
    auto* spread = new QHBoxLayout; layout.addLayout(spread, 1);
    auto* image = new QLabel;
    image->setPixmap(render(catalog, r.layers, {480,600}));
    image->setFixedSize(QSize(480,600).scaled(target.width() * 55 / 100, target.height() - 90, Qt::KeepAspectRatio));
    image->setScaledContents(true);
    spread->addWidget(image, 0, Qt::AlignCenter);
    auto* scroll = new QScrollArea; scroll->setFrameShape(QFrame::NoFrame); scroll->setWidgetResizable(true); spread->addWidget(scroll, 1);
    auto* body = new QWidget; auto* box = new QVBoxLayout(body);
    auto field = [box](const QString& value, const char* role) {
        auto* text = new QLabel(value); text->setTextFormat(Qt::PlainText); text->setWordWrap(true);
        text->setObjectName(QString::fromLatin1(role)); box->addWidget(text);
    };
    QStringList pieces; for (const auto& l : r.layers) { const auto* g = catalog.find(l.garmentId); pieces << (g ? g->name : "缺件 · " + l.garmentId); }
    field("作品详情", "kicker"); field(r.title, "sectionTitle");
    field("搭配单品", "kicker"); field(pieces.isEmpty() ? QStringLiteral("暂无单品") : pieces.join("、"), "sectionTitle");
    field("风格标签", "kicker"); field(r.styleTags.isEmpty() ? QStringLiteral("未标注") : r.styleTags.join(" · "), "muted");
    field("收录与关联", "kicker");
    field(QString("作品集：%1\n日历日期：%2\n今日搭配日期：%3").arg(r.portfolio ? "已收录" : "未收录", dates(r.calendarDates), dates(r.todayDates)), "muted");
    field(QString("创建：%1\n更新：%2").arg(r.createdAt.toString(Qt::ISODate), r.updatedAt.toString(Qt::ISODate)), "muted");
    box->addStretch(); scroll->setWidget(body);
    auto* actions = new QHBoxLayout; layout.addLayout(actions);
    auto* edit = new QPushButton("工作室编辑"); edit->setEnabled(editable); actions->addWidget(edit);
    auto* unlink = new QPushButton(calendarDate.isValid() ? "移出此日期" : "移出作品集"); actions->addWidget(unlink);
    auto* del = new QPushButton("永久删除作品"); actions->addWidget(del);
    Action action = Close;
    QObject::connect(edit,&QPushButton::clicked,&dlg,[&]{action=Edit; dlg.accept();});
    QObject::connect(unlink,&QPushButton::clicked,&dlg,[&]{action=Unlink; dlg.accept();});
    QObject::connect(del,&QPushButton::clicked,&dlg,[&]{
        if (QMessageBox::question(&dlg,"永久删除作品",QString("永久删除「%1」及所有关联？\n作品集：%2\n日历日期：%3\n今日搭配日期：%4\n此操作无法撤销。").arg(r.title,r.portfolio ? "已收录" : "未收录",dates(r.calendarDates),dates(r.todayDates)),QMessageBox::Yes|QMessageBox::No,QMessageBox::No)==QMessageBox::Yes) {action=Delete; dlg.accept();}
    });
    dlg.resize(target); dlg.exec(); return action;
}
}
