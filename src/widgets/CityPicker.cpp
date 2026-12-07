#include "CityPicker.h"
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSettings>
#include <QSignalBlocker>
#include <QVBoxLayout>

namespace {
struct Place {
    QString id, province, city, path, search, kind;
    double lat, lon;
};
const QList<Place>& places() {
    static const QList<Place> index = [] {
        QList<Place> entries;
        QFile f(":/cities/locations.json");
        if (!f.open(QIODevice::ReadOnly)) return entries;
        for (const auto& value : QJsonDocument::fromJson(f.readAll()).array()) {
            const auto a = value.toArray();
            if (a.size() != 8) continue;
            QStringList path{a[1].toString(), a[2].toString(), a[3].toString()};
            path.removeAll(QString()); path.removeDuplicates();
            QString label = path.join(" / ");
            const QString type = a[6].toString();
            QString kind = type.startsWith("PPL") ? "城区代表点" : "行政区代表点";
            entries.append({a[0].toString(), a[1].toString(), a[2].toString(), label,
                            path.join("") + " " + a[7].toString(), kind,
                            a[4].toString().toDouble(), a[5].toString().toDouble()});
        }
        return entries;
    }();
    return index;
}
}

bool CityPicker::choose(QWidget* parent, QString& label, double& lat, double& lon) {
    QDialog d(parent); d.setWindowTitle("选择天气位置"); d.resize(560, 480);
    QSettings settings(QSettings::defaultFormat(), QSettings::UserScope, "ClosetLab", "ClosetLab");
    settings.beginGroup("today/location");
    QStringList favorites = settings.value("favorites").toStringList();
    QString selected = settings.value("id").toString();
    const QStringList popular{"1816670", "1796236", "1809858", "1815286", "1791247", "1814906"};
    const auto& data = places();
    auto* layout = new QVBoxLayout(&d);
    auto* search = new QLineEdit; search->setObjectName("citySearch");
    search->setPlaceholderText("搜索全国位置：地名、区县或拼音"); layout->addWidget(search);
    auto* filters = new QHBoxLayout; layout->addLayout(filters);
    auto combo = [&](const char* id) { auto* c = new QComboBox; c->setObjectName(id); filters->addWidget(c); return c; };
    auto* mode = combo("cityMode"); mode->addItems({"全国", "热门", "收藏"});
    auto* province = combo("cityProvince"); auto* city = combo("cityPrefecture");
    province->addItem("全部省级地区", ""); city->addItem("全部地市", "");
    for (const auto& p : data) if (province->findData(p.province) < 0) province->addItem(p.province, p.province);
    mode->setCurrentIndex(selected.isEmpty() ? 1 : 0);
    auto* list = new QListWidget; list->setObjectName("cityResults"); layout->addWidget(list, 1);
    auto* status = new QLabel; layout->addWidget(status);
    auto* footer = new QHBoxLayout; layout->addLayout(footer);
    auto* star = new QPushButton; star->setObjectName("cityFavorite"); footer->addWidget(star); footer->addStretch();
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    auto* ok = buttons->button(QDialogButtonBox::Ok); ok->setText("使用此位置"); buttons->button(QDialogButtonBox::Cancel)->setText("取消");
    footer->addWidget(buttons);
    layout->addWidget(new QLabel("地名与坐标：GeoNames · CC BY 4.0（离线快照，未收录的区县不补点）"));
    auto index = [&] { return list->currentItem() ? list->currentItem()->data(Qt::UserRole).toInt() : -1; };
    auto updateButtons = [&] {
        const int i = index(); ok->setEnabled(i >= 0); star->setEnabled(i >= 0);
        star->setText(i >= 0 && favorites.contains(data[i].id) ? "移除收藏" : "收藏位置");
    };
    auto refresh = [&] {
        list->clear(); int keep = -1;
        const QStringList terms = search->text().simplified().split(' ', Qt::SkipEmptyParts);
        for (int i = 0; i < data.size(); ++i) {
            const auto& p = data[i];
            if (mode->currentIndex() == 1 && !popular.contains(p.id)) continue;
            if (mode->currentIndex() == 2 && !favorites.contains(p.id)) continue;
            if (province->currentIndex() > 0 && p.province != province->currentData().toString()) continue;
            if (city->currentIndex() > 0 && p.city != city->currentData().toString()) continue;
            bool matches = true;
            for (const auto& t : terms) if (!p.search.contains(t, Qt::CaseInsensitive)) { matches = false; break; }
            if (!matches) continue;
            auto* item = new QListWidgetItem(p.path + "  ·  " + p.kind, list);
            item->setData(Qt::UserRole, i); item->setData(Qt::UserRole + 1, p.id);
            if (p.id == selected) keep = list->count() - 1;
        }
        list->setCurrentRow(keep >= 0 ? keep : (list->count() ? 0 : -1));
        status->setText(list->count() ? QString("%1 个位置").arg(list->count()) : "没有匹配的位置，可更改筛选或搜索词");
        updateButtons();
    };
    QObject::connect(list, &QListWidget::currentRowChanged, &d, updateButtons);
    QObject::connect(province, &QComboBox::currentIndexChanged, &d, [&] {
        QSignalBlocker block(city); city->clear(); city->addItem("全部地市", "");
        for (const auto& p : data) if (p.province == province->currentData().toString() && !p.city.isEmpty() && city->findData(p.city) < 0) city->addItem(p.city, p.city);
        if (province->currentIndex() > 0) { QSignalBlocker b(mode); mode->setCurrentIndex(0); }
        refresh();
    });
    QObject::connect(mode, &QComboBox::currentIndexChanged, &d, [&] {
        if (mode->currentIndex() != 0) {
            QSignalBlocker b(province), c(city), s(search); province->setCurrentIndex(0); city->clear(); city->addItem("全部地市", ""); search->clear();
        }
        refresh();
    });
    QObject::connect(city, &QComboBox::currentIndexChanged, &d, refresh);
    QObject::connect(search, &QLineEdit::textChanged, &d, [&] { QSignalBlocker b(mode); mode->setCurrentIndex(0); refresh(); });
    QObject::connect(star, &QPushButton::clicked, &d, [&] {
        const int i = index(); if (i < 0) return;
        selected = data[i].id;
        if (!favorites.removeAll(selected)) favorites.append(selected);
        if (mode->currentIndex() == 2) refresh(); else updateButtons();
    });
    QObject::connect(buttons, &QDialogButtonBox::accepted, &d, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    QObject::connect(list, &QListWidget::itemDoubleClicked, &d, &QDialog::accept);
    refresh();
    if (d.exec() != QDialog::Accepted || index() < 0) return false;
    const auto& p = data[index()]; label = p.path; lat = p.lat; lon = p.lon;
    settings.setValue("id", p.id); settings.setValue("label", label);
    settings.setValue("lat", lat); settings.setValue("lon", lon); settings.setValue("favorites", favorites);
    return true;
}
