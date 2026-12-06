#include "CalendarPage.h"

#include <QComboBox>
#include <QFrame>
#include <QIcon>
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
    page->setSpacing(14);
    page->addWidget(text(QStringLiteral("WARDROBE JOURNAL  /  DAILY EDIT"), "kicker"));
    page->addWidget(text(QStringLiteral("穿搭日历"), "pageTitle"));
    page->addWidget(text(QStringLiteral("把想穿的搭配放进日历。日期旁的小图来自当天的搭配，计划与收录记录分别标注。"), "muted"));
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

QList<int> CalendarPage::recorded(QDate date) const {
    QList<int> result;
    for (int i = 0; i < catalog_.outfits.size(); ++i)
        if (catalog_.outfits.at(i).date == date) result.append(i);
    return result;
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
        auto* button = new QPushButton(caption);
        button->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        button->setMinimumHeight(44);
        const auto records = recorded(day);
        const int idx = plans_.value(day, records.isEmpty() ? -1 : records.first());
        if (idx >= 0) {
            const auto& outfit = catalog_.outfits.at(idx);
            button->setToolTip(outfit.name);
            for (const auto& id : outfit.items) {
                if (const auto* garment = catalog_.find(id)) {
                    button->setIcon(QIcon(catalog_.pixmap(*garment, QSize(30, 36))));
                    button->setIconSize(QSize(30, 36));
                    break;
                }
            }
        }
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
    record_->addWidget(text(selected_.toString(QStringLiteral("MM.dd")) + QStringLiteral("  /  当日手帐"), "kicker"));
    const auto records = recorded(selected_);
    for (int idx : records) appendOutfit(idx, QStringLiteral("目录收录 · 有日期的搭配"));
    if (records.isEmpty()) record_->addWidget(text(QStringLiteral("这一天没有已收录的日期记录。"), "muted"));
    const int planned = plans_.value(selected_, -1);
    if (planned >= 0) appendOutfit(planned, QStringLiteral("本次会话 · 计划搭配"));
    if (catalog_.outfits.isEmpty()) {
        record_->addWidget(text(QStringLiteral("目录中暂无可安排的搭配。"), "muted"));
        return;
    }
    record_->addWidget(text(QStringLiteral("从已收录搭配中安排计划。仅在本次会话有效，不计入穿着历史。"), "muted"));
    auto* editor = new QWidget;
    auto* actions = new QHBoxLayout(editor);
    actions->setContentsMargins(0, 0, 0, 0);
    auto* choice = new QComboBox;
    choice->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    choice->setAccessibleName(QStringLiteral("选择计划搭配"));
    for (const auto& outfit : catalog_.outfits) choice->addItem(outfit.name);
    if (planned >= 0) choice->setCurrentIndex(planned);
    actions->addWidget(choice, 1);
    auto* save = new QPushButton(planned >= 0 ? QStringLiteral("更新计划") : QStringLiteral("安排到这天"));
    save->setObjectName(QStringLiteral("primary"));
    actions->addWidget(save);
    connect(save, &QPushButton::clicked, this, [this, choice] {
        plans_.insert(selected_, choice->currentIndex());
        showDate(selected_);
    });
    if (planned >= 0) {
        auto* remove = new QPushButton(QStringLiteral("移除计划"));
        actions->addWidget(remove);
        connect(remove, &QPushButton::clicked, this, [this] {
            plans_.remove(selected_);
            showDate(selected_);
        });
    }
    record_->addWidget(editor);
}

void CalendarPage::appendOutfit(int idx, const QString& source) {
    const auto& outfit = catalog_.outfits.at(idx);
    record_->addWidget(text(source, "kicker"));
    record_->addWidget(text(outfit.name, "sectionTitle"));
    record_->addWidget(text(outfit.reason, "muted"));
    auto* strip = new QWidget;
    auto* row = new QGridLayout(strip);
    row->setContentsMargins(0, 0, 0, 0);
    int count = 0;
    for (const auto& id : outfit.items) {
        const auto* garment = catalog_.find(id);
        if (!garment) continue;
        auto* tile = new QVBoxLayout;
        row->addLayout(tile, count / 3, count % 3);
        auto* image = new QLabel;
        image->setAlignment(Qt::AlignCenter);
        const auto photo = catalog_.pixmap(*garment, QSize(96, 128));
        if (!photo.isNull()) image->setPixmap(photo);
        else image->setText(QStringLiteral("暂无图片"));
        tile->addWidget(image);
        auto* name = text(garment->name, "muted");
        name->setAlignment(Qt::AlignCenter);
        tile->addWidget(name);
        ++count;
    }
    record_->addWidget(strip);
}
