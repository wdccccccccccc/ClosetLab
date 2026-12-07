#include "widgets/CityPicker.h"
#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLineEdit>
#include <QListWidget>
#include <QProcess>
#include <QPushButton>
#include <QSet>
#include <QSettings>
#include <QTemporaryDir>
#include <QTimer>
#include <QtTest>

namespace {
void require(bool ok, const char* message) { if (!ok) qFatal("%s", message); }
void configure(const QString& dir) {
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, dir);
    QSettings::setPath(QSettings::IniFormat, QSettings::SystemScope, dir);
}
QString select(int phase) {
    QString label = "untouched"; double lat = -1, lon = -2;
    QTimer::singleShot(0, [=] {
        auto* d = qobject_cast<QDialog*>(QApplication::activeModalWidget()); require(d, "modal");
        auto* list = d->findChild<QListWidget*>("cityResults");
        auto* mode = d->findChild<QComboBox*>("cityMode"); auto* province = d->findChild<QComboBox*>("cityProvince");
        auto* city = d->findChild<QComboBox*>("cityPrefecture"); auto* search = d->findChild<QLineEdit*>("citySearch");
        auto* star = d->findChild<QPushButton*>("cityFavorite"); auto* buttons = d->findChild<QDialogButtonBox*>();
        require(province->count() == 35, "34 province groups");
        if (phase == 2) {
            require(list->currentItem()->data(Qt::UserRole + 1) == "6587793", "saved id restored on restart");
            mode->setCurrentIndex(2); require(list->count() == 1 && list->currentItem()->data(Qt::UserRole + 1) == "6587793", "favorite restored on restart");
            star->click(); require(list->count() == 0 && !buttons->button(QDialogButtonBox::Ok)->isEnabled(), "removed last pending favorite");
            buttons->button(QDialogButtonBox::Cancel)->click(); return;
        }
        require(mode->currentIndex() == 1 && list->count() == 6, "hot cities");
        search->setText("朝阳区");
        QSet<QString> paths; for (int i = 0; i < list->count(); ++i) paths.insert(list->item(i)->text());
        require(paths.contains("吉林 / 长春市 / 朝阳区  ·  行政区代表点") && paths.contains("北京市 / 朝阳区  ·  行政区代表点"), "homonyms distinct");
        province->setCurrentIndex(province->findData("吉林")); city->setCurrentIndex(city->findData("长春市"));
        require(list->count() == 1 && list->currentItem()->data(Qt::UserRole + 1) == "6587793", "province-prefecture-district");
        star->click(); buttons->button(phase == 1 ? QDialogButtonBox::Ok : QDialogButtonBox::Cancel)->click();
    });
    bool accepted = CityPicker::choose(nullptr, label, lat, lon);
    require(accepted == (phase == 1), "confirmation state");
    if (accepted) require(label == "吉林 / 长春市 / 朝阳区" && lat == 43.68333 && lon == 125.3, "source coordinates and path");
    else require(label == "untouched" && lat == -1 && lon == -2, "cancel preserves arguments");
    return label;
}
}
int main(int argc, char** argv) {
    QApplication app(argc, argv);
    if (app.arguments().size() == 3 && app.arguments()[1] == "--restart") {
        configure(app.arguments()[2]); select(2);
        QSettings s(QSettings::IniFormat,QSettings::UserScope,"ClosetLab","ClosetLab");
        require(s.value("today/location/favorites").toStringList() == QStringList{"6587793"}, "cancel preserves saved favorites"); return 0;
    }
    QTemporaryDir dir; require(dir.isValid(), "isolated settings directory"); configure(dir.path());
    QFile f(":/cities/locations.json"); require(f.open(QIODevice::ReadOnly), "offline resource linked");
    const auto rows = QJsonDocument::fromJson(f.readAll()).array(); QSet<QString> regions, ids;
    for (const auto& row : rows) { auto a = row.toArray(); require(a.size() == 8 && !ids.contains(a[0].toString()), "unique source ids"); ids.insert(a[0].toString()); regions.insert(a[1].toString()); }
    require(rows.size() >= 3000 && regions.size() == 34 && regions.contains("香港") && regions.contains("澳门") && regions.contains("台湾"), "national snapshot coverage");
    select(0); QSettings s(QSettings::IniFormat,QSettings::UserScope,"ClosetLab","ClosetLab"); require(s.allKeys().isEmpty(), "cancel writes nothing");
    select(1); s.sync(); require(s.value("today/location/label") == "吉林 / 长春市 / 朝阳区" && s.value("today/location/lat").toDouble() == 43.68333 && s.value("today/location/lon").toDouble() == 125.3, "persisted coordinates");
    return QProcess::execute(app.applicationFilePath(), {"--restart", dir.path()});
}
