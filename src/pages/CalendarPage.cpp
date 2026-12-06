#include "CalendarPage.h"

#include "StudioPage.h"
#include <QComboBox>
#include <QDateEdit>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLineEdit>
#include <QMessageBox>
#include <QPainter>
#include <algorithm>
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

CalendarPage::CalendarPage(const Catalog& catalog, QWidget* parent, const QString& journalDirectory)
    : QWidget(parent), store_(journalDirectory), catalog_(catalog), selected_(QDate::currentDate()) {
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
    auto* spread = new QHBoxLayout;
    page->addLayout(spread, 1);
    spread->addWidget(calendar, 5, Qt::AlignTop);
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
    spread->addWidget(diary, 3, Qt::AlignTop);
    if (!store_.error().isEmpty()) page->addWidget(text(store_.error(), "muted"));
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
    QMap<QDate, QList<const JournalRecord*>> month;
    int count = 0;
    for (const auto& r : store_.records()) if (r.date.year() == date.year() && r.date.month() == date.month()) { month[r.date].append(&r); ++count; }
    monthLabel_->setText(date.toString("yyyy.MM") + QString("  /  个人 %1 套").arg(count));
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
        if (month.contains(day)) {
            const auto& list = month[day];
            button->setIcon(thumbnail(list.first()->layers, {32,40}));
            button->setIconSize({24,30});
            button->setStyleSheet("padding: 2px;");
            button->setText(caption + QString("\n%1 套").arg(list.size()));
            button->setToolTip(list.first()->title);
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
    int personal = 0;
    for (const auto& r : store_.records()) if (r.date == selected_) { appendRecord(r); ++personal; }
    if (!personal) record_->addWidget(text("尚无个人存档 · 在工作室或今日搭配中保存。", "muted"));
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
        const auto photo = catalog_.pixmap(*garment, QSize(54, 68));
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

QPixmap CalendarPage::thumbnail(const QList<JournalLayer>& layers, QSize size) const {
    QPixmap result(size); result.fill(QColor("#fffaf0"));
    QPainter p(&result); p.setRenderHint(QPainter::SmoothPixmapTransform);
    const double zoom = std::min(size.width() / 480., size.height() / 600.);
    p.translate((size.width() - 480 * zoom) / 2, (size.height() - 600 * zoom) / 2); p.scale(zoom, zoom);
    auto sorted = layers;
    std::stable_sort(sorted.begin(), sorted.end(), [](const auto& a, const auto& b){ return a.z < b.z; });
    for (const auto& l : sorted) {
        p.save(); p.translate(l.pos); p.rotate(l.rotation); p.scale(l.scale, l.scale);
        if (const auto* garment = catalog_.find(l.garmentId)) {
            const auto image = catalog_.pixmap(*garment, {156,186});
            const auto s = image.deviceIndependentSize(); p.drawPixmap(QPointF(-s.width()/2, -s.height()/2), image);
        } else { p.fillRect(QRect(-78,-93,156,186), QColor("#dacbbd")); p.drawText(QRect(-78,-93,156,186), Qt::AlignCenter, "缺件"); }
        p.restore();
    }
    return result;
}

void CalendarPage::appendRecord(const JournalRecord& r) {
    auto* card = new QWidget;
    auto* box = new QVBoxLayout(card);
    auto* top = new QHBoxLayout; box->addLayout(top);
    auto* image = new QLabel; image->setPixmap(thumbnail(r.layers,{64,80})); top->addWidget(image);
    auto* caption = new QVBoxLayout; top->addLayout(caption, 1);
    caption->addWidget(text("PERSONAL LOOK  /  个人存档", "kicker"));
    caption->addWidget(text(r.title, "sectionTitle"));
    QStringList missing;
    for (const auto& l : r.layers) if (!catalog_.find(l.garmentId)) missing << l.garmentId;
    caption->addWidget(text(missing.isEmpty() ? QString("%1 个图层").arg(r.layers.size()) : "缺件 · " + missing.join("、"), "muted"));
    auto* actions = new QHBoxLayout; box->addLayout(actions);
    auto* edit = new QPushButton("工作室编辑"); auto* rename = new QPushButton("改名 / 日期"); auto* del = new QPushButton("删除存档");
    actions->addWidget(edit); actions->addWidget(rename); actions->addWidget(del);
    edit->setEnabled(studio_ != nullptr);
    connect(edit, &QPushButton::clicked, this, [this, id=r.id] {
        const auto* entry = store_.find(id);
        if (entry && studio_ && studio_->restoreRecord(*entry)) emit openStudioRequested();
    });
    connect(rename, &QPushButton::clicked, this, [this, id=r.id] {
        if (const auto* entry = store_.find(id)) { auto copy = *entry; editAndSave(copy); }
    });
    connect(del, &QPushButton::clicked, this, [this, id=r.id, title=r.title] {
        if (QMessageBox::question(this,"删除个人存档", "确定删除「" + title + "」？", QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) return;
        if (!store_.remove(id)) QMessageBox::warning(this,"删除失败",store_.error());
        else showDate(selected_);
    });
    record_->addWidget(card);
}

bool CalendarPage::editAndSave(JournalRecord& r) {
    QWidget* owner = (studio_ && studio_->isVisible()) ? static_cast<QWidget*>(studio_.data()) : this;
    if (r.layers.isEmpty()) { QMessageBox::information(owner,"无法存档","请先添加至少一件单品。"); return false; }
    QDialog dialog(owner); dialog.setWindowTitle(r.id.isEmpty() ? "保存个人搭配" : "更新个人存档");
    QFormLayout form(&dialog); QLineEdit name(r.title); QDateEdit date(r.date); date.setCalendarPopup(true); date.setDisplayFormat("yyyy-MM-dd");
    form.addRow("搭配名称", &name); form.addRow("记录日期", &date);
    QDialogButtonBox buttons(QDialogButtonBox::Save | QDialogButtonBox::Cancel); form.addRow(&buttons);
    auto* save = buttons.button(QDialogButtonBox::Save); save->setEnabled(!name.text().trimmed().isEmpty());
    connect(&name, &QLineEdit::textChanged, &dialog, [save](const QString& value){ save->setEnabled(!value.trimmed().isEmpty()); });
    connect(&buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(&buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted) return false;
    r.title = name.text().trimmed(); r.date = date.date();
    if (!store_.save(r)) { QMessageBox::warning(owner,"保存失败",store_.error()); return false; }
    showDate(r.date); return true;
}

void CalendarPage::saveFromToday(const QString& title, const QStringList& ids) {
    JournalRecord r{{}, title, QDate::currentDate(), journalLayout(ids)};
    editAndSave(r);
}

void CalendarPage::bindStudio(StudioPage* studio) {
    if (studio_) disconnect(studio_, &StudioPage::saveJournalRequested, this, nullptr);
    studio_ = studio; refreshRecord();
    if (!studio) return;
    connect(studio, &StudioPage::saveJournalRequested, this, [this, studio](bool asCopy) {
        JournalRecord r{{}, "我的搭配", selected_, {}};
        if (!asCopy && !studio->editingId().isEmpty()) {
            const auto* old = store_.find(studio->editingId());
            if (!old) { QMessageBox::warning(studio,"无法更新","原记录已删除，请选择另存一套。"); return; }
            r = *old;
        }
        r.layers = studio->composition();
        if (editAndSave(r)) { studio->markSaved(r.id); emit studio->openCalendarRequested(); }
    });
}
