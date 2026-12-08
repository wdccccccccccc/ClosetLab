#include "CalendarPage.h"

#include "StudioPage.h"
#include "WorkDetail.h"
#include <QComboBox>
#include <QDateEdit>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QFileDialog>
#include <QFileInfo>
#include <QImageReader>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QSpinBox>
#include <QSignalBlocker>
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
#include <QScrollBar>
#include <QVBoxLayout>

namespace {
QLabel* text(const QString& value, const char* role) {
    auto* label = new QLabel(value);
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    label->setObjectName(QString::fromLatin1(role));
    return label;
}
QPixmap photo(const QString& path, QSize size = {}) {
    QImageReader reader(path); reader.setAutoTransform(true);
    if (size.isValid() && reader.size().isValid()) reader.setScaledSize(reader.size().scaled(size, Qt::KeepAspectRatio));
    return QPixmap::fromImage(reader.read());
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
    scroll_ = new QScrollArea;
    scroll_->setWidgetResizable(true);
    scroll_->setFrameShape(QFrame::NoFrame);
    root->addWidget(scroll_);
    auto* body = new QWidget;
    scroll_->setWidget(body);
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
    jump_ = new QDateEdit(selected_); jump_->setObjectName("journalMonth"); jump_->setDisplayFormat("yyyy 年 MM 月");
    jump_->setKeyboardTracking(false); jump_->setDateRange(QDate(1,1,1), QDate(9999,12,31));
    jump_->setAccessibleName("跳转年月"); nav->addWidget(jump_);
    connect(jump_, &QDateEdit::dateChanged, this, [this](QDate d){ showDate(d); });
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
    if (!date.isValid() || date < jump_->minimumDate() || date > jump_->maximumDate()) return;
    { QSignalBlocker block(jump_); jump_->setDate(date); }
    const int position = date == selected_ ? scroll_->verticalScrollBar()->value() : -1;
    selected_ = date;
    QMap<QDate, QList<const JournalRecord*>> month;
    int count = 0;
    for (const auto& r : store_.records()) {
        for (const auto& linked : r.diary ? QList<QDate>{r.date} : r.calendarDates)
            if (linked.year() == date.year() && linked.month() == date.month()) { month[linked].append(&r); ++count; }
    }
    int diaries = 0; for (const auto& day : month) for (const auto* r : day) if (r->diary) ++diaries;
    monthLabel_->setText(date.toString("yyyy.MM") + QString("  /  搭配 %1 套 · 手记 %2 篇").arg(count - diaries).arg(diaries));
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
            QPixmap cover;
            for (const auto* r : list) { for (const auto& key : r->photos) { cover = photo(store_.photoPath(key), {64,80}); if (!cover.isNull()) break; } if (!cover.isNull()) break; }
            if (cover.isNull()) for (const auto* r : list) if (!r->layers.isEmpty()) { cover = WorkDetail::render(catalog_, r->layers, {32,40}); break; }
            button->setIcon(QIcon(cover));
            button->setIconSize({24,30});
            button->setStyleSheet("padding: 2px;");
            button->setText(caption + QString("\n%1 条").arg(list.size()));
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
    if (position >= 0) {
        scroll_->widget()->layout()->activate();
        scroll_->verticalScrollBar()->setValue(position);
    }
}

void CalendarPage::refreshRecord() {
    clearWidgets(record_);
    record_->addWidget(text(selected_.toString(QStringLiteral("MM.dd")) + QStringLiteral("  /  当日手帐"), "kicker"));
    auto* add = new QPushButton("写穿着手记"); record_->addWidget(add);
    connect(add, &QPushButton::clicked, this, [this]{ JournalRecord r{{}, "穿着手记", selected_, {}}; r.diary = true; editAndSave(r); });
    int personal = 0;
    for (const auto& r : store_.records()) if (r.diary ? r.date == selected_ : r.calendarDates.contains(selected_)) { appendRecord(r); ++personal; }
    if (!personal) record_->addWidget(text("尚无个人存档 · 在工作室或今日搭配中保存。", "muted"));
    const auto records = recorded(selected_);
    for (int idx : records) appendOutfit(idx, QStringLiteral("目录示例 · 非实际穿着"));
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

void CalendarPage::refreshWorks() { showDate(selected_); }

void CalendarPage::scheduleWork(QString id) {
    const auto* entry = store_.find(id); if (!entry || entry->diary) return;
    QDialog dlg(this); dlg.setWindowTitle("添加日历日期"); QFormLayout form(&dlg);
    QDateEdit date(selected_); date.setCalendarPopup(true); date.setDateRange(jump_->minimumDate(),jump_->maximumDate()); form.addRow(entry->title,&date);
    QDialogButtonBox buttons(QDialogButtonBox::Save|QDialogButtonBox::Cancel); form.addRow(&buttons);
    connect(&buttons,&QDialogButtonBox::accepted,&dlg,&QDialog::accept); connect(&buttons,&QDialogButtonBox::rejected,&dlg,&QDialog::reject);
    if (dlg.exec()!=QDialog::Accepted) return;
    entry = store_.find(id); if (!entry || entry->calendarDates.contains(date.date())) return;
    auto copy = *entry; copy.calendarDates.append(date.date());
    if (!store_.save(copy)) { QMessageBox::warning(this,"添加失败",store_.error()); return; }
    showDate(date.date()); emit worksChanged();
}

void CalendarPage::editWork(const QString& id) {
    const auto* entry = store_.find(id);
    if (entry && studio_ && studio_->restoreRecord(*entry)) {
        editingWork_ = id; editingDate_ = selected_; emit openStudioRequested();
    }
}

void CalendarPage::appendRecord(const JournalRecord& r) {
    auto* card = new QWidget;
    auto* box = new QVBoxLayout(card);
    auto* top = new QHBoxLayout;
    if (!r.diary) {
        auto* view = new QPushButton("作品详情");
        view->setIcon(QIcon(WorkDetail::render(catalog_,r.layers,{104,130})));
        view->setIconSize({104,130});
        box->addWidget(view);
        connect(view,&QPushButton::clicked,this,[this,id=r.id,day=selected_]{
            const auto* entry = store_.find(id); if (!entry) return;
            const auto action = WorkDetail::open(this,catalog_,*entry,day,studio_ != nullptr);
            if (action == WorkDetail::Edit) { editWork(id); return; }
            if (action == WorkDetail::Close) return;
            if (!(action == WorkDetail::Delete ? store_.remove(id) : store_.unlinkCalendar(id,day))) { QMessageBox::warning(this,"未能修改作品",store_.error()); return; }
            refreshWorks(); emit worksChanged();
        });
    } else if (!r.layers.isEmpty()) { auto* image = new QLabel; image->setPixmap(WorkDetail::render(catalog_,r.layers,{64,80})); top->addWidget(image); }
    box->addLayout(top);
    auto* caption = new QVBoxLayout; top->addLayout(caption, 1);
    caption->addWidget(text(r.diary ? "穿着手记 · 本人记录" : "个人搭配存档 · 非穿着历史", "kicker"));
    caption->addWidget(text(r.title, "sectionTitle"));
    QStringList missing;
    for (const auto& l : r.layers) if (!catalog_.find(l.garmentId)) missing << l.garmentId;
    if (r.diary) {
        QStringList names;
        for (const auto& id : r.wornIds) { const auto* g = catalog_.find(id); names << (g ? g->name : "缺件 · " + id); }
        caption->addWidget(text(names.isEmpty() ? "实际穿着：未填写" : "实际穿着：" + names.join("、"), "muted"));
        QStringList info; if (!r.scene.isEmpty()) info << "场景：" + r.scene; if (!r.weather.isEmpty()) info << "天气：" + r.weather;
        if (r.rating) info << QString("评分：%1/5").arg(r.rating); if (!r.notes.isEmpty()) info << r.notes;
        if (!info.isEmpty()) caption->addWidget(text(info.join("\n"), "muted"));
        for (const auto& key : r.photos) {
            const auto path = store_.photoPath(key); const auto pix = photo(path,{120,120});
            if (pix.isNull()) { box->addWidget(text("照片缺失或无法解码", "muted")); continue; }
            auto* view = new QPushButton("查看大图"); view->setIcon(QIcon(pix)); view->setIconSize(pix.size()); box->addWidget(view);
            connect(view, &QPushButton::clicked, this, [this,path]{
                auto pix = photo(path); if (pix.isNull()) { QMessageBox::warning(this,"查看照片","照片缺失或损坏。"); return; }
                QDialog dlg(this); dlg.setWindowTitle("原图 · 仅本地"); QVBoxLayout layout(&dlg); QScrollArea scroll; QLabel image; image.setPixmap(pix); image.resize(pix.size()); scroll.setWidget(&image); layout.addWidget(&scroll); dlg.resize(800,600); dlg.exec(); scroll.takeWidget();
            });
        }
    } else caption->addWidget(text(missing.isEmpty() ? QString("%1 个图层").arg(r.layers.size()) : "缺件 · " + missing.join("、"), "muted"));
    auto* actions = new QHBoxLayout; box->addLayout(actions);
    auto* edit = new QPushButton("工作室编辑"); auto* rename = new QPushButton("改名 / 日期"); auto* del = new QPushButton("删除存档");
    actions->addWidget(edit); actions->addWidget(rename); actions->addWidget(del);
    edit->setVisible(!r.diary); edit->setEnabled(studio_ != nullptr && !r.diary);
    if (r.diary) rename->setText("编辑手记");
    else {
        del->setText("移出此日期"); auto* schedule = new QPushButton("添加日期"); box->addWidget(schedule);
        connect(schedule,&QPushButton::clicked,this,[this,id=r.id]{scheduleWork(id);});
    }
    connect(edit, &QPushButton::clicked, this, [this, id=r.id] {
        editWork(id);
    });
    connect(rename, &QPushButton::clicked, this, [this, id=r.id] {
        if (const auto* entry = store_.find(id)) { auto copy = *entry; copy.date = selected_; editAndSave(copy); }
    });
    connect(del, &QPushButton::clicked, this, [this, id=r.id, title=r.title, diary=r.diary, day=selected_] {
        const QString prompt = diary ? "确定删除「" + title + "」？" : "仅从 " + day.toString(Qt::ISODate) + " 移出「" + title + "」？作品和其他关联将保留。";
        if (QMessageBox::question(this,diary ? "删除个人存档" : "移出此日期",prompt, QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) return;
        if (!(diary ? store_.remove(id) : store_.unlinkCalendar(id,day))) QMessageBox::warning(this,"操作失败",store_.error());
        else { refreshWorks(); emit worksChanged(); }
    });
    record_->addWidget(card);
}

bool CalendarPage::editAndSave(JournalRecord& r) {
    QWidget* owner = (studio_ && studio_->isVisible()) ? static_cast<QWidget*>(studio_.data()) : this;
    if (!r.diary && r.layers.isEmpty()) { QMessageBox::information(owner,"无法存档","请先添加至少一件单品。"); return false; }
    QDialog dialog(owner); dialog.setWindowTitle(r.id.isEmpty() ? "保存个人搭配" : "更新个人存档");
    QFormLayout form(&dialog); QLineEdit name(r.title); QDateEdit date(r.date); date.setCalendarPopup(true); date.setDisplayFormat("yyyy-MM-dd");
    date.setDateRange(jump_->minimumDate(), jump_->maximumDate()); date.setDate(r.date.isValid() ? r.date : selected_);
    form.addRow(r.diary ? "手记标题" : "搭配名称", &name); form.addRow("记录日期", &date);
    QLineEdit scene(r.scene), weather(r.weather); QPlainTextEdit notes(r.notes); QSpinBox rating;
    QListWidget closet, photos; QPushButton add("添加本地原图…"), remove("移除选中照片");
    if (r.diary) {
        dialog.setWindowTitle("穿着手记 · 仅保存在本机");
        auto garment = [&](const QString& id, const QString& label) { auto* item = new QListWidgetItem(label, &closet); item->setData(Qt::UserRole,id); item->setCheckState(r.wornIds.contains(id) ? Qt::Checked : Qt::Unchecked); };
        for (const auto& g : catalog_.garments) if (catalog_.isPersonal(g.id)) garment(g.id, "我的衣橱 · " + g.name);
        for (const auto& id : r.wornIds) if (!catalog_.isPersonal(id)) garment(id, "缺件 · " + id);
        closet.setMaximumHeight(100); form.addRow("实际穿着（个人衣橱）", &closet);
        if (!closet.count()) form.addRow(text("尚无个人单品，可先在衣橱添加；示例不会记为实际穿着。", "muted"));
        form.addRow("场景（选填）", &scene); form.addRow("天气（选填）", &weather);
        notes.setMaximumHeight(80); form.addRow("笔记（选填）", &notes);
        rating.setRange(0,5); rating.setSpecialValueText("未评分"); rating.setValue(r.rating); form.addRow("评分", &rating);
        for (const auto& key : r.photos) { auto pix = photo(store_.photoPath(key), {48,48}); auto* item = new QListWidgetItem(QIcon(pix), pix.isNull() ? "照片缺失或损坏" : "已保存原图", &photos); item->setData(Qt::UserRole,key); }
        photos.setMaximumHeight(90); form.addRow("照片（仅本机）", &photos); form.addRow(&add, &remove);
        connect(&add, &QPushButton::clicked, &dialog, [&]{ for (const auto& path : QFileDialog::getOpenFileNames(&dialog,"选择本地照片",{},"图片 (*.png *.jpg *.jpeg *.webp *.bmp);;所有文件 (*)")) { auto* item = new QListWidgetItem(QFileInfo(path).fileName(), &photos); item->setData(Qt::UserRole+1,path); } });
        connect(&remove, &QPushButton::clicked, &dialog, [&]{ if (photos.currentRow() >= 0 && QMessageBox::question(&dialog,"移除照片","保存手记时删除此本地副本？", QMessageBox::Yes|QMessageBox::No, QMessageBox::No)==QMessageBox::Yes) delete photos.takeItem(photos.currentRow()); });
    }
    QDialogButtonBox buttons(QDialogButtonBox::Save | QDialogButtonBox::Cancel); form.addRow(&buttons);
    auto* save = buttons.button(QDialogButtonBox::Save); save->setEnabled(!name.text().trimmed().isEmpty());
    connect(&name, &QLineEdit::textChanged, &dialog, [save](const QString& value){ save->setEnabled(!value.trimmed().isEmpty()); });
    connect(&buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(&buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted) return false;
    if (!r.diary) {
        if (r.date != date.date()) r.calendarDates.removeAll(r.date);
        if (!r.calendarDates.contains(date.date())) r.calendarDates.append(date.date());
    }
    r.title = name.text().trimmed(); r.date = date.date();
    QStringList imports;
    if (r.diary) {
        r.scene = scene.text(); r.weather = weather.text(); r.notes = notes.toPlainText(); r.rating = rating.value(); r.wornIds.clear(); r.photos.clear();
        for (int i=0; i<closet.count(); ++i) if (closet.item(i)->checkState()==Qt::Checked) r.wornIds << closet.item(i)->data(Qt::UserRole).toString();
        for (int i=0; i<photos.count(); ++i) { auto* item = photos.item(i); if (item->data(Qt::UserRole).isValid()) r.photos << item->data(Qt::UserRole).toString(); else imports << item->data(Qt::UserRole+1).toString(); }
    }
    if (!store_.save(r, imports)) { QMessageBox::warning(owner,"保存失败",store_.error()); return false; }
    showDate(r.date); emit worksChanged(); return true;
}

void CalendarPage::saveFromToday(const QString& title, const QStringList& ids) {
    JournalRecord r{{}, title, QDate::currentDate(), journalLayout(ids)};
    editAndSave(r);
}

void CalendarPage::refreshCatalog() {
    plans_.clear(); // Session plans refer to catalogue indices, not persistent outfit IDs.
    showDate(selected_);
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
            if (editingWork_ == r.id && r.calendarDates.contains(editingDate_)) r.date = editingDate_;
            else if (r.calendarDates.contains(selected_)) r.date = selected_;
        }
        r.layers = studio->composition();
        if (editAndSave(r)) { editingWork_ = r.id; editingDate_ = r.date; studio->markSaved(r.id); emit studio->openCalendarRequested(); }
    });
}
