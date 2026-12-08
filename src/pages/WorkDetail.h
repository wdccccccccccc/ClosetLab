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
    auto* scroll = new QScrollArea; scroll->setWidgetResizable(true); layout.addWidget(scroll);
    auto* body = new QWidget; scroll->setWidget(body); auto* box = new QVBoxLayout(body);
    auto* image = new QLabel; image->setAlignment(Qt::AlignCenter); image->setPixmap(render(catalog,r.layers,{480,600})); box->addWidget(image);
    auto* info = new QLabel; info->setTextFormat(Qt::PlainText); info->setWordWrap(true);
    QStringList pieces; for (const auto& l : r.layers) { const auto* g = catalog.find(l.garmentId); pieces << (g ? g->name : "缺件 · " + l.garmentId); }
    info->setText(QString("%1\n单品：%2\n风格标签：%3\n作品集：%4\n日历日期：%5\n今日搭配日期：%6\n创建：%7　更新：%8").arg(r.title,pieces.join("、"),r.styleTags.join("、"),r.portfolio ? "已收录" : "未收录",dates(r.calendarDates),dates(r.todayDates),r.createdAt.toString(Qt::ISODate),r.updatedAt.toString(Qt::ISODate))); box->addWidget(info);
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
    dlg.resize(560,700); dlg.exec(); return action;
}
}
