#include "StylePage.h"
#include "WorkDetail.h"

#include <QButtonGroup>
#include <QColor>
#include <QScrollBar>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMap>
#include <QPixmap>
#include <QScrollArea>
#include <QSet>
#include <QVBoxLayout>
#include <algorithm>

namespace {
QLabel* label(const QString& value, const char* role) {
    auto* result = new QLabel(value);
    result->setTextFormat(Qt::PlainText);
    result->setWordWrap(true);
    result->setObjectName(QString::fromLatin1(role));
    return result;
}
QVBoxLayout* section(QVBoxLayout* page, const QString& title) {
    auto* frame = new QFrame;
    frame->setObjectName(QStringLiteral("card"));
    page->addWidget(frame);
    auto* box = new QVBoxLayout(frame);
    box->setContentsMargins(18, 16, 18, 16);
    box->setSpacing(10);
    box->addWidget(label(title, "sectionTitle"));
    return box;
}
QStringList ranked(const QMap<QString, int>& counts) {
    auto keys = counts.keys();
    std::stable_sort(keys.begin(), keys.end(), [&counts](const QString& a, const QString& b) {
        return counts.value(a) > counts.value(b);
    });
    return keys;
}
QString recorded(QString value) {
    value = value.trimmed();
    static const QSet<QString> missing{"未知", "未标注", "未填写", "未分类", "不详", "无", "—", "unknown", "n/a"};
    return missing.contains(value.toLower()) ? QString() : value;
}
QColor swatch(const QString& name) {
    const QColor parsed(name);
    if (parsed.isValid()) return parsed;
    const QList<QPair<QString, QColor>> tones = {
        {QStringLiteral("米"), QColor("#e1cfb0")}, {QStringLiteral("卡其"), QColor("#b49d7b")},
        {QStringLiteral("驼"), QColor("#b99167")}, {QStringLiteral("黑"), QColor("#34312e")},
        {QStringLiteral("白"), QColor("#f4efe6")}, {QStringLiteral("灰"), QColor("#9b9996")},
        {QStringLiteral("蓝"), QColor("#748ba2")}, {QStringLiteral("绿"), QColor("#899478")},
        {QStringLiteral("棕"), QColor("#896754")}, {QStringLiteral("咖"), QColor("#795d50")},
        {QStringLiteral("红"), QColor("#ab635d")}, {QStringLiteral("粉"), QColor("#d5a7a2")},
        {QStringLiteral("黄"), QColor("#d7b66d")}, {QStringLiteral("紫"), QColor("#a899b6")}
    };
    for (const auto& tone : tones) if (name.contains(tone.first)) return tone.second;
    return {};
}
}

StylePage::StylePage(const Catalog& catalog, QWidget* parent) : QWidget(parent), catalog_(catalog), scroll_(new QScrollArea(this)) {
    auto* root = new QVBoxLayout(this);
    scroll_->setFrameShape(QFrame::NoFrame);
    scroll_->setWidgetResizable(true);
    root->addWidget(scroll_);
    refreshInventory();
}

void StylePage::bindWorks(JournalStore* store) {
    works_ = store; refreshInventory();
}

void StylePage::refreshInventory() {
    const auto& catalog = catalog_;
    auto* body = new QWidget;
    const int position = scroll_->verticalScrollBar()->value();
    auto* page = new QVBoxLayout(body);
    page->setContentsMargins(16, 16, 16, 16);
    page->setSpacing(16);
    page->addWidget(label(QStringLiteral("STYLE NOTES  /  PERSONAL EDIT"), "kicker"));
    page->addWidget(label(QStringLiteral("个人风格"), "pageTitle"));
    page->addWidget(label(QStringLiteral("一份随衣橱生长的档案：从已收录的衣物与搭配，回看颜色、品牌与穿搭构思。"), "muted"));
    auto* portfolio = section(page, QStringLiteral("我的作品集"));
    auto* gallery = new QGridLayout;
    portfolio->addLayout(gallery);
    auto* selection = new QButtonGroup(body);
    bool foundSelection = false;
    int works = 0, scheduledWorks = 0;
    QMap<QString, int> uses;
    if (works_) for (const auto& r : works_->records()) {
        if (r.diary || !r.portfolio) continue;
        ++works;
        if (std::any_of(r.calendarDates.cbegin(), r.calendarDates.cend(), [](const QDate& d) { return d.isValid(); })) ++scheduledWorks;
        QSet<QString> pieces;
        for (const auto& layer : r.layers) if (!layer.garmentId.isEmpty()) pieces.insert(layer.garmentId);
        for (const auto& id : pieces) if (catalog.find(id)) ++uses[id];
        auto* row = new QHBoxLayout;
        row->setSpacing(16);
        gallery->addLayout(row, (works - 1) / 2, (works - 1) % 2);
        gallery->setColumnStretch((works - 1) % 2, 1);
        auto* cover = new QPushButton;
        cover->setIcon(QIcon(WorkDetail::render(catalog, r.layers, {160,200})));
        cover->setIconSize({160,200});
        cover->setAccessibleName("查看作品：" + r.title);
        row->addWidget(cover);
        auto* summary = new QVBoxLayout;
        row->addLayout(summary, 1);
        summary->addStretch();
        summary->addWidget(label(QString("作品 %1  /  %2 件单品").arg(works).arg(pieces.size()), "kicker"));
        summary->addWidget(label(r.title, "sectionTitle"));
        if (!r.styleTags.isEmpty()) summary->addWidget(label(r.styleTags.join(" · "), "muted"));
        auto* card = new QPushButton("查看详情");
        cover->setObjectName(r.title);
        card->setAccessibleName("查看详情：" + r.title);
        card->setCheckable(true);
        selection->addButton(card);
        card->setStyleSheet("QPushButton:checked { border: 2px solid #896754; }");
        if (r.id == selectedWork_) { card->setChecked(true); foundSelection = true; }
        summary->addWidget(card, 0, Qt::AlignLeft);
        summary->addStretch();
        connect(cover, &QPushButton::clicked, card, &QPushButton::click);
        connect(card,&QPushButton::clicked,this,[this,id=r.id]{
            const auto* entry = works_->find(id); if (!entry) return;
            selectedWork_ = id;
            const auto action = WorkDetail::open(this,catalog_,*entry);
            if (action == WorkDetail::Edit) { emit editWorkRequested(id); return; }
            if (action == WorkDetail::Close) return;
            if (!(action == WorkDetail::Delete ? works_->remove(id) : works_->unlinkPortfolio(id))) {
                QMessageBox::warning(this,"未能修改作品",works_->error()); return;
            }
            refreshInventory(); emit worksChanged();
        });
    }
    if (!foundSelection) selectedWork_.clear();
    if (!works) {
        portfolio->addWidget(label("还没有个人搭配作品", "sectionTitle"));
        portfolio->addWidget(label("在工作室完成搭配后，选择「保存到风格手记」即可收录。", "muted"));
    }
    QMap<QString, int> categories, colors, brands;
    int withColor = 0, withBrand = 0;
    for (const auto& garment : catalog.garments) {
        const auto category = recorded(garment.category);
        const auto color = recorded(garment.color);
        const auto brand = recorded(garment.brand);
        if (!category.isEmpty()) ++categories[category];
        if (!color.isEmpty()) { ++colors[color]; ++withColor; }
        if (!brand.isEmpty()) { ++brands[brand]; ++withBrand; }
    }
    auto* tags = section(page, QStringLiteral("01   衣橱概览"));
    tags->addWidget(label(QStringLiteral("%1 件可见衣物     /     作品集共 %2 套作品     /     其中 %3 套已安排到日历")
        .arg(catalog.garments.size()).arg(works).arg(scheduledWorks), "sectionTitle"));
    QStringList chips;
    for (const auto& category : ranked(categories).mid(0, 6)) chips << QStringLiteral("%1 · %2 件").arg(category).arg(categories.value(category));
    tags->addWidget(label(chips.isEmpty() ? QStringLiteral("尚无分类标签") : chips.join(QStringLiteral("     /     ")), "muted"));

    auto* palette = section(page, QStringLiteral("02   颜色与品牌"));
    palette->addWidget(label(QStringLiteral("%1 件已标注颜色，%2 件未标注。仅统计当前衣橱已填写的色名。")
        .arg(withColor).arg(catalog.garments.size() - withColor), "muted"));
    auto* grid = new QGridLayout;
    palette->addLayout(grid);
    int pos = 0;
    for (const auto& color : ranked(colors).mid(0, 6)) {
        auto* cell = new QHBoxLayout;
        const auto fill = swatch(color);
        auto* dot = new QFrame;
        dot->setFixedSize(18, 18);
        dot->setStyleSheet(QStringLiteral("background:%1;border:1px solid #bbafa2;border-radius:9px;").arg(fill.isValid() ? fill.name() : QStringLiteral("transparent")));
        cell->addWidget(dot);
        cell->addWidget(label(QStringLiteral("%1 · %2 件").arg(color).arg(colors.value(color)), "muted"), 1);
        grid->addLayout(cell, pos / 3, pos % 3);
        ++pos;
    }
    if (!pos) palette->addWidget(label(QStringLiteral("尚无颜色记录"), "muted"));

    QStringList brandList;
    for (const auto& brand : ranked(brands).mid(0, 6))
        brandList << QStringLiteral("%1 · %2 件").arg(brand).arg(brands.value(brand));
    palette->addWidget(label(QStringLiteral("品牌资料"), "kicker"));
    palette->addWidget(label(brandList.isEmpty() ? QStringLiteral("暂无品牌资料，不从图片或文件名推断品牌。") : brandList.join(QStringLiteral("     /     ")), "muted"));
    if (withBrand && withBrand < catalog.garments.size())
        palette->addWidget(label(QStringLiteral("另有 %1 件单品未标注品牌。").arg(catalog.garments.size() - withBrand), "muted"));

    auto* favorites = section(page, QStringLiteral("03   出现在搭配中的单品"));
    favorites->addWidget(label(QStringLiteral("按当前可见单品在作品集中的出现套数排序。每套作品内相同单品只计一次，不代表穿着次数。"), "muted"));
    auto* row = new QHBoxLayout;
    favorites->addLayout(row);
    for (const auto& id : ranked(uses).mid(0, 3)) {
        const auto* garment = catalog.find(id);
        if (!garment) continue;
        auto* tile = new QVBoxLayout;
        row->addLayout(tile, 1);
        auto* image = new QLabel;
        image->setAlignment(Qt::AlignCenter);
        const auto pix = catalog.pixmap(*garment, QSize(108, 144));
        if (!pix.isNull()) image->setPixmap(pix);
        else image->setText(QStringLiteral("暂无图片"));
        tile->addWidget(image);
        auto* caption = label(QStringLiteral("%1 · %2 套").arg(garment->name).arg(uses.value(id)), "muted");
        caption->setAlignment(Qt::AlignCenter);
        tile->addWidget(caption);
    }
    if (uses.isEmpty()) favorites->addWidget(label(QStringLiteral("作品集中暂无来自当前可见衣橱的单品。"), "muted"));
    page->addStretch();
    page->activate();
    scroll_->setWidget(body);
    scroll_->verticalScrollBar()->setValue(position);
}
