#include "CalendarPage.h"

#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPixmap>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>

namespace {
QLabel* text(const QString& value, const char* role) {
    auto* label = new QLabel(value);
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    label->setObjectName(QString::fromLatin1(role));
    return label;
}
void clearWidgets(QLayout* layout) {
    while (layout->count() > 0) {
        auto* item = layout->takeAt(0);
        if (auto* widget = item->widget()) {
            widget->hide();
            widget->deleteLater();
        }
        delete item;
    }
}
}

CalendarPage::CalendarPage(const Catalog& catalog, QWidget* parent)
    : QWidget(parent), catalog_(catalog), selected_(QDate::currentDate()) {
    auto* root = new QVBoxLayout(this);
    auto* scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    root->addWidget(scroll);
    auto* body = new QWidget;
    scroll->setWidget(body);
    auto* page = new QVBoxLayout(body);
    page->setContentsMargins(16, 16, 16, 16);
    page->setSpacing(10);
    page->addWidget(text(QStringLiteral("WARDROBE JOURNAL  /  DAILY EDIT"), "kicker"));
    page->addWidget(text(QStringLiteral("穿搭日历"), "pageTitle"));
    page->addWidget(text(QStringLiteral("点选日期查看穿搭，有圆点的日子已有记录。"), "muted"));
    auto* calendar = new QFrame;
    calendar->setObjectName(QStringLiteral("card"));
    page->addWidget(calendar);
    auto* box = new QVBoxLayout(calendar);
    auto* nav = new QHBoxLayout;
    box->addLayout(nav);
    monthLabel_ = text({}, "sectionTitle");
    nav->addWidget(monthLabel_, 1);
    auto* prev = new QPushButton(QStringLiteral("上月"));
    auto* now = new QPushButton(QStringLiteral("今天"));
    auto* next = new QPushButton(QStringLiteral("下月"));
    nav->addWidget(prev);
    nav->addWidget(now);
    nav->addWidget(next);
    connect(prev, &QPushButton::clicked, this, [this] { showDate(selected_.addMonths(-1)); });
    connect(now, &QPushButton::clicked, this, [this] { showDate(QDate::currentDate()); });
    connect(next, &QPushButton::clicked, this, [this] { showDate(selected_.addMonths(1)); });
    auto* grid = new QGridLayout;
    box->addLayout(grid);
    const QString weekdays = QStringLiteral("一二三四五六日");
    for (int col = 0; col < 7; ++col) {
        auto* label = text(QString(weekdays.at(col)), "muted");
        label->setAlignment(Qt::AlignCenter);
        grid->addWidget(label, 0, col);
        grid->setColumnStretch(col, 1);
    }
    days_ = new QGridLayout;
    grid->addLayout(days_, 1, 0, 1, 7);
    auto* diary = new QFrame;
    diary->setObjectName(QStringLiteral("card"));
    record_ = new QVBoxLayout(diary);
    page->addWidget(diary);
    page->addStretch();
    showDate(selected_);
}

int CalendarPage::recordIndex(QDate date) const {
    for (int i = 0; i < catalog_.outfits.size(); ++i)
        if (catalog_.outfits.at(i).date == date) return i;
    return -1;
}

void CalendarPage::showDate(QDate date) {
    if (!date.isValid()) return;
    selected_ = date;
    monthLabel_->setText(date.toString(QStringLiteral("yyyy 年 M 月")));
    clearWidgets(days_);
    const int offset = QDate(date.year(), date.month(), 1).dayOfWeek() - 1;
    for (int d = 1; d <= date.daysInMonth(); ++d) {
        const QDate day(date.year(), date.month(), d);
        QString caption = day == QDate::currentDate() ? QStringLiteral("今") : QString::number(d);
        if (recordIndex(day) >= 0) caption += QStringLiteral(" ·");
        auto* button = new QPushButton(caption);
        button->setAccessibleName(day.toString(Qt::ISODate));
        if (day == date) button->setObjectName(QStringLiteral("primary"));
        const int slot = offset + d - 1;
        days_->addWidget(button, slot / 7, slot % 7);
        days_->setColumnStretch(slot % 7, 1);
        connect(button, &QPushButton::clicked, this, [this, day] { showDate(day); });
    }
    refreshRecord();
}

void CalendarPage::refreshRecord() {
    clearWidgets(record_);
    record_->addWidget(text(selected_.toString(QStringLiteral("MM.dd")) + QStringLiteral("  /  穿搭记录"), "kicker"));
    const int idx = recordIndex(selected_);
    if (idx < 0) {
        record_->addWidget(text(QStringLiteral("这一天尚无穿搭记录。"), "muted"));
        return;
    }
    const auto& outfit = catalog_.outfits.at(idx);
    record_->addWidget(text(outfit.name, "sectionTitle"));
    record_->addWidget(text(outfit.reason, "muted"));
    auto* strip = new QWidget;
    auto* row = new QHBoxLayout(strip);
    row->setContentsMargins(0, 0, 0, 0);
    int count = 0;
    for (const auto& id : outfit.items) {
        const auto* garment = catalog_.find(id);
        if (!garment) continue;
        auto* tile = new QVBoxLayout;
        row->addLayout(tile, 1);
        auto* image = new QLabel;
        image->setAlignment(Qt::AlignCenter);
        const auto photo = catalog_.pixmap(*garment, QSize(96, 128));
        if (!photo.isNull()) image->setPixmap(photo);
        else image->setText(QStringLiteral("暂无图片"));
        tile->addWidget(image);
        auto* name = text(garment->name, "muted");
        name->setAlignment(Qt::AlignCenter);
        tile->addWidget(name);
        if (++count == 4) break;
    }
    record_->addWidget(strip);
}
