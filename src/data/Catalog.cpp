#include "Catalog.h"

#include <QCache>
#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QImageReader>
#include <QCryptographicHash>
#include <QFileInfo>
#include <QDateTime>
#include <QPixmapCache>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QSet>
#include <QLockFile>
#include <QSaveFile>
#include <QStandardPaths>
#include <QRegularExpression>
#include <QUuid>

namespace {
QDir catalogDir() {
    return QDir(QCoreApplication::applicationDirPath() + QStringLiteral("/resources/catalog"));
}

Garment decode(const QJsonObject& o) {
    Garment g{o["id"].toString(), o["name"].toString(), o["category"].toString(), o["color"].toString(),
              o["brand"].toString(), o["image"].toString(), o["subcategory"].toString(), o["season"].toString(), o["material"].toString()};
    auto list = [](const QJsonValue& value) {
        if (value.isString()) return Catalog::values(value.toString());
        QStringList result;
        for (const auto item : value.toArray()) {
            const auto text = item.toString().trimmed();
            if (!text.isEmpty() && !result.contains(text)) result.append(text);
        }
        return result;
    };
    g.season = list(o.contains("seasons") ? o["seasons"] : o["season"]).join("、");
    g.material = list(o.contains("materials") ? o["materials"] : o["material"]).join("、");
    g.styleTags = list(o["styleTags"]);
    const auto warmth = o["warmth"].toString();
    if (Catalog::warmthLevels().contains(warmth)) g.warmth = warmth;
    if (g.category == "包包及配饰") {
        const auto path = QDir::fromNativeSeparators(o["sourcePath"].toString());
        g.category = path.contains("/bags/") ? "包袋" : "配饰";
    } else if (g.category == "包" || g.category == "包包") g.category = "包袋";
    return g;
}

void auditExample(Garment& g) {
    // Catalog product names and verified local FILA product URL slugs only.
    if (g.subcategory.isEmpty()) for (const QString& term : QStringList{"半身裙","长裤","短裤","乐福鞋","凉鞋","休闲鞋","平底鞋","开衫","背心","衬衫","长袖上衣","短袖上衣","T 恤"})
        if (g.name.contains(term)) { g.subcategory = term; break; }
    if (g.id == "FS262RS11F001-665" || g.id == "FS262SK11F001-100") {
        if (g.subcategory.isEmpty()) g.subcategory = g.id == "FS262RS11F001-665" ? "网球背心" : "网球裙";
        if (g.styleTags.isEmpty()) g.styleTags << "运动";
    }
    if (!g.material.isEmpty()) return;
    if (g.name.contains("Corduroy", Qt::CaseInsensitive)) g.material = "灯芯绒";
    else if (g.name.contains("缎面")) g.material = "缎面";
    else if (g.name.contains("白18K金")) g.material = "白18K金";
    else if (g.name.contains("绿松石金项链")) g.material = "绿松石、金";
    else if (g.name.contains("黑缟玛瑙玫瑰金")) g.material = "黑缟玛瑙、玫瑰金";
}

QJsonObject attributes(const Garment& g) {
    return {{"name",g.name},{"category",g.category},{"subcategory",g.subcategory},{"brand",g.brand},{"color",g.color},
            {"seasons",QJsonArray::fromStringList(Catalog::values(g.season))},{"materials",QJsonArray::fromStringList(Catalog::values(g.material))},
            {"styleTags",QJsonArray::fromStringList(g.styleTags)},{"warmth",g.warmth}};
}
void applyAttributes(Garment& g, const Garment& from) {
    g.name=from.name; g.category=from.category; g.subcategory=from.subcategory; g.brand=from.brand; g.color=from.color;
    g.season=from.season; g.material=from.material; g.styleTags=from.styleTags; g.warmth=from.warmth;
}
bool readState(const QString& path,QJsonObject& state) {
    QFile f(path); if (!f.exists()) return true;
    if (!f.open(QIODevice::ReadOnly)) return false;
    const auto doc=QJsonDocument::fromJson(f.readAll()); if (!doc.isObject() || f.error()!=QFile::NoError) return false;
    state=doc.object();
    return (!state.contains("hidden") || state["hidden"].isArray()) && (!state.contains("edits") || state["edits"].isObject());
}
bool saveJson(const QString& path,const QJsonDocument& doc) {
    auto write=[](const QString& target,const QByteArray& bytes){ QSaveFile f(target); return f.open(QIODevice::WriteOnly) && f.write(bytes)==bytes.size() && f.commit(); };
    QFile previous(path);
    if (previous.exists()) {
        if (!previous.open(QIODevice::ReadOnly)) return false;
        const auto data=previous.readAll(); if (previous.error()!=QFile::NoError) return false;
        previous.close(); if (!write(path+".bak",data)) return false;
    }
    return write(path,doc.toJson());
}
bool inGroup(const Garment& g,Catalog::Examples group) {
    if (g.source!=Garment::Source::Example) return false;
    const bool accessory=g.category=="配饰" || g.category=="包袋";
    return group==Catalog::Examples::All || (group==Catalog::Examples::Accessories)==accessory;
}

bool readUser(const QString& path, QJsonArray& entries) {
    QFile file(path);
    if (!file.exists()) return true;
    if (!file.open(QIODevice::ReadOnly)) return false;
    const auto doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isArray() || file.error() != QFileDevice::NoError) return false;
    QSet<QString> ids;
    for (const auto entry : doc.array()) {
        const auto g = decode(entry.toObject());
        if (g.id.isEmpty() || g.name.isEmpty() || ids.contains(g.id) || QUuid(g.id).isNull() ||
            (!g.image.isEmpty() && g.image != "imports/" + g.id + ".png")) return false;
        ids.insert(g.id);
    }
    entries = doc.array();
    return true;
}
}

Catalog::Catalog(const QString& userDataRoot)
    : userRoot_(userDataRoot.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) : userDataRoot) {
    QJsonArray entries;
    if (readUser(QDir(userRoot_).filePath("wardrobe.json"), entries)) {
        for (const auto entry : entries) {
            auto garment = decode(entry.toObject());
            garment.source = Garment::Source::Personal;
            records_[garment.id] = garment;
            order_.append(garment.id);
            garments.append(garment);
        }
    } else qWarning() << "Invalid user wardrobe; changes will be blocked.";
    QFile file(catalogDir().filePath(QStringLiteral("catalog.json")));
    if (!file.open(QIODevice::ReadOnly)) {
        qWarning() << "Cannot open catalog:" << file.fileName();
        return;
    }
    QJsonParseError error;
    const auto doc = QJsonDocument::fromJson(file.readAll(), &error);
    if (error.error != QJsonParseError::NoError || !doc.isObject()) {
        qWarning() << "Invalid catalog JSON:" << error.errorString();
        return;
    }
    const auto root = doc.object();
    QSet<QString> ids;
    for (const auto value : root.value("garments").toArray()) {
        const auto o = value.toObject();
        auto g = decode(o);
        if (g.id.isEmpty() || ids.contains(g.id) || isPersonal(g.id)) {
            qWarning() << "Empty or duplicate garment ID:" << g.id;
            continue;
        }
        ids.insert(g.id);
        auditExample(g);
        records_[g.id] = g;
        order_.append(g.id);
    }
    for (const auto value : root.value("outfits").toArray()) {
        const auto o = value.toObject();
        Outfit outfit{o.value("name").toString(), o.value("reason").toString(), {},
                      QDate::fromString(o.value("date").toString(), Qt::ISODate)};
        outfit.scene = o.value("scene").toString();
        for (const auto tag : o.value("tags").toArray()) outfit.tags.append(tag.toString());
        for (const auto item : o.value("items").toArray()) {
            const auto id = item.toString();
            if (!ids.contains(id)) {
                qWarning() << "Unknown garment in outfit:" << outfit.name << id;
                outfit.items.clear();
                break;
            }
            outfit.items.append(id);
        }
        if (!outfit.items.isEmpty()) originalOutfits_.append(outfit);
    }
    QJsonObject state;
    if (readState(QDir(userRoot_).filePath("examples.json"), state)) {
        for (const auto id : state["hidden"].toArray()) hidden_.insert(id.toString());
        const auto edits = state["edits"].toObject();
        for (auto it = edits.begin(); it != edits.end(); ++it) {
            auto record = records_.find(it.key());
            if (record != records_.end() && record->second.source == Garment::Source::Example)
                applyAttributes(record->second, decode(it.value().toObject()));
        }
    }
    rebuild();
}

const Garment* Catalog::find(const QString& id) const {
    for (const auto& g : garments) if (g.id == id) {
        const auto archived = findArchived(id);
        return archived ? archived : &g;
    }
    return nullptr;
}

const Garment* Catalog::findArchived(const QString& id) const {
    const auto it = records_.find(id);
    return it == records_.end() ? nullptr : &it->second;
}

bool Catalog::isPersonal(const QString& id) const {
    const auto* g = findArchived(id);
    return g && g->source == Garment::Source::Personal;
}

QStringList Catalog::warmthLevels() { return {"未知", "轻薄", "适中", "厚实"}; }

void Catalog::rebuild() {
    garments.clear(); outfits.clear();
    for (const auto& id : order_) if (isPersonal(id) || !hidden_.contains(id)) garments.append(records_.at(id));
    for (const auto& outfit : originalOutfits_) {
        bool available = true;
        for (const auto& id : outfit.items) if (hidden_.contains(id)) { available = false; break; }
        if (available) outfits.append(outfit);
    }
}

QStringList Catalog::values(const QString& text) {
    QStringList result;
    for (const auto& part : text.split(QRegularExpression("[,，、;；]+"), Qt::SkipEmptyParts)) {
        const auto value = part.trimmed();
        if (!value.isEmpty() && !result.contains(value)) result.append(value);
    }
    return result;
}

QStringList Catalog::categories() { return {"上衣", "下装", "外套", "连衣裙", "鞋履", "包袋", "配饰"}; }

QStringList Catalog::subcategories(const QString& category) {
    if (category == "包袋") return {"双肩包", "单肩包", "手提包", "斜挎包", "托特包"};
    if (category == "配饰") return {"帽子", "围巾", "腰带", "首饰", "眼镜", "手套"};
    return {};
}

bool Catalog::addGarment(Garment g, const QString& sourceImage, QString* id, QString* error) {
    auto fail = [error](const QString& why) { if (error) *error = why; return false; };
    g.name = g.name.trimmed();
    if (!warmthLevels().contains(g.warmth)) return fail("请选择有效厚薄。 ");
    g.season=values(g.season).join("、"); g.material=values(g.material).join("、"); g.styleTags=values(g.styleTags.join("、"));
    if (g.name.isEmpty() || !categories().contains(g.category)) return fail("请输入名称并选择分类。");
    const auto subs = subcategories(g.category);
    if (!subs.isEmpty() && !subs.contains(g.subcategory)) return fail("请选择对应的子类别。");
    QDir dir(userRoot_);
    if (userRoot_.isEmpty() || !dir.mkpath(".")) return fail("无法创建衣橱目录。");
    QLockFile lock(dir.filePath("wardrobe.lock"));
    if (!lock.tryLock(0)) return fail("衣橱正被其他窗口写入，请稍后再试。");
    const auto path = dir.filePath("wardrobe.json");
    QJsonArray entries;
    if (!readUser(path, entries)) return fail("原衣橱文件无法读取，未覆盖原记录。");
    g.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    g.image.clear();
    if (!sourceImage.isEmpty()) {
        QImageReader reader(sourceImage);
        reader.setAutoTransform(true);
        const auto image = reader.read();
        if (image.isNull()) return fail("无法读取所选图片。");
        g.image = "imports/" + g.id + ".png";
        QSaveFile copy(dir.filePath(g.image));
        if (!dir.mkpath("imports") || !copy.open(QIODevice::WriteOnly) || !image.save(&copy, "PNG") || !copy.commit())
            return fail("无法保存图片副本。");
    }
    entries.append(QJsonObject{{"id",g.id},{"name",g.name},{"category",g.category},{"subcategory",g.subcategory},
                               {"color",g.color},{"brand",g.brand},{"image",g.image},{"seasons",QJsonArray::fromStringList(values(g.season))},
                               {"materials",QJsonArray::fromStringList(values(g.material))},{"styleTags",QJsonArray::fromStringList(g.styleTags)}});
    auto item = entries.last().toObject(); item["warmth"] = g.warmth; entries.replace(entries.size()-1,item);
    if (!saveJson(path,QJsonDocument(entries))) {
        if (!g.image.isEmpty()) QFile::remove(dir.filePath(g.image));
        return fail("衣橱保存失败，原记录未改动。");
    }
    g.source = Garment::Source::Personal;
    records_[g.id] = g;
    order_.append(g.id);
    garments.append(g);
    if (id) *id = g.id;
    return true;
}

int Catalog::exampleCount(Examples group,bool hidden) const {
    int count=0;
    for (const auto& entry:records_) if (inGroup(entry.second,group) && hidden_.contains(entry.first)==hidden) ++count;
    return count;
}

bool Catalog::setExamplesHidden(Examples group,bool hide,QString* error) {
    auto fail=[error] { if (error) *error="未能更新示例设置；原记录保留。"; return false; };
    QDir dir(userRoot_); if (!dir.mkpath(".")) return fail();
    QLockFile lock(dir.filePath("wardrobe.lock")); if (!lock.tryLock(0)) return fail();
    const auto path=dir.filePath("examples.json"); QJsonObject state;
    if (!readState(path,state)) return fail();
    QSet<QString> next;
    for (auto v:state["hidden"].toArray()) next.insert(v.toString());
    for (const auto& entry:records_) if (inGroup(entry.second,group)) {
        if (hide) next.insert(entry.first); else next.remove(entry.first);
    }
    auto ids=next.values(); ids.sort(); state["hidden"]=QJsonArray::fromStringList(ids);
    if (!saveJson(path,QJsonDocument(state))) return fail();
    hidden_=next; rebuild(); return true;
}

bool Catalog::updateGarment(const Garment& input,QString* error) {
    auto fail=[error]{ if(error) *error="属性无效或衣橱无法写入；原记录保留。"; return false; };
    auto record=records_.find(input.id);
    if (record==records_.end() || input.name.trimmed().isEmpty() || !categories().contains(input.category) || !warmthLevels().contains(input.warmth)) return fail();
    auto patch=attributes(input); patch["name"]=input.name.trimmed(); patch["styleTags"]=QJsonArray::fromStringList(values(input.styleTags.join("、")));
    QDir dir(userRoot_); if (!dir.mkpath(".")) return fail();
    QLockFile lock(dir.filePath("wardrobe.lock")); if (!lock.tryLock(0)) return fail();
    if (isPersonal(input.id)) {
        const auto path=dir.filePath("wardrobe.json"); QJsonArray entries;
        if (!readUser(path,entries)) return fail();
        int i=0; for (;i<entries.size();++i) if (entries[i].toObject()["id"].toString()==input.id) break;
        if (i==entries.size()) return fail();
        auto original=entries[i].toObject(); for(auto it=patch.begin();it!=patch.end();++it) original[it.key()]=it.value();
        entries.replace(i,original); if (!saveJson(path,QJsonDocument(entries))) return fail();
    } else {
        const auto path=dir.filePath("examples.json"); QJsonObject state; if (!readState(path,state)) return fail();
        auto edits=state["edits"].toObject(); edits[input.id]=patch; state["edits"]=edits;
        if (!saveJson(path,QJsonDocument(state))) return fail();
    }
    applyAttributes(record->second,decode(patch)); rebuild(); return true;
}

namespace {
QString containedFile(const QDir& root, const QString& relative) {
    const auto path = root.filePath(relative);
    const auto base = QFileInfo(root.absolutePath()).canonicalFilePath();
    const auto real = QFileInfo(path).canonicalFilePath();
    if (base.isEmpty() || real != base + '/' + relative) return {};
    return path;
}
}
QString Catalog::imagePath(const Garment& g) const {
    if (g.source == Garment::Source::Personal) {
        return !QUuid(g.id).isNull() && g.image == "imports/" + g.id + ".png" ? containedFile(QDir(userRoot_),g.image) : QString();
    }
    const auto path = QDir::cleanPath(g.image);
    return path == g.image && path.startsWith("images/") ? containedFile(catalogDir(),path) : QString();
}

namespace {
QByteArray fileDigest(const QString& path) {
    QFile file(path);
    QCryptographicHash hash(QCryptographicHash::Sha256);
    return !path.isEmpty() && file.open(QIODevice::ReadOnly) && hash.addData(&file) ? hash.result().toHex() : QByteArray();
}
QString acceptedCut(const Garment& g, const QString& userRoot_, const QString& path, const QByteArray& canvasDigest = {}, QString* cutDigest = nullptr) {
    QString cut;
    if (QRegularExpression(QStringLiteral("^[A-Za-z0-9_{}-]+$")).match(g.id).hasMatch()) {
        QDir root(userRoot_);
        QString prefix = "cutouts/v2/";
        if (g.source == Garment::Source::Example) {
            prefix = "example-cutouts/v2/";
            if (!QFileInfo::exists(root.filePath(prefix + g.id + ".json"))) {
                root = catalogDir(); prefix = "images/products/cutouts/v2/";
            }
        }
        QFile manifest(containedFile(root,prefix + g.id + ".json"));
        if (!manifest.fileName().isEmpty() && manifest.open(QIODevice::ReadOnly)) {
            const auto entry = QJsonDocument::fromJson(manifest.readAll()).object();
            const auto digest = entry["displaySha256"].toString();
            const auto outputDigest = entry["outputSha256"].toString();
            static const QRegularExpression hashFormat("^[a-f0-9]{64}$");
            if (entry["id"] == g.id && entry["version"] == "v2" && entry["status"] == "accepted" && entry["rgbMatchesSource"].toBool() && hashFormat.match(digest).hasMatch() && hashFormat.match(outputDigest).hasMatch()) {
                // pixmap() runs on the GUI thread. Avoid hashing a multi-MB unchanged photo on every repaint.
                struct Signature { qint64 size; QDateTime modified; QByteArray hash; };
                static QCache<QString, Signature> signatures(256);
                auto fingerprint = [](const QString& file) {
                    const QFileInfo fileInfo(file);
                    auto* sig = signatures.object(file);
                    if (sig && sig->size == fileInfo.size() && sig->modified == fileInfo.lastModified()) return sig->hash;
                    auto value = fileDigest(file);
                    signatures.insert(file, new Signature{fileInfo.size(), fileInfo.lastModified(), value});
                    return value;
                };
                const auto candidate = containedFile(root,prefix + g.id + '-' + digest + ".png");
                if (!path.isEmpty() && !candidate.isEmpty() && (canvasDigest.isEmpty() ? fingerprint(path) : canvasDigest) == digest.toLatin1() &&
                    (canvasDigest.isEmpty() ? fingerprint(candidate) : fileDigest(candidate)) == outputDigest.toLatin1()) {
                    cut = candidate;
                    if (cutDigest) *cutDigest = outputDigest;
                }
            }
        }
    }
    return cut;
}
}

QPixmap Catalog::pixmap(const Garment& g, QSize size, bool originalOnly) const {
    if (size.isEmpty()) return {};
    const auto path = imagePath(g);
    QPixmap source;
    const QString cut = originalOnly ? QString() : acceptedCut(g,userRoot_,path);
    const auto key = QStringLiteral("catalog:%1:%2:%3:%4:%5x%6").arg(path, cut).arg(QFileInfo(path).lastModified().toMSecsSinceEpoch()).arg(QFileInfo(cut).lastModified().toMSecsSinceEpoch()).arg(size.width()).arg(size.height());
    if (QPixmapCache::find(key, &source)) return source;
    auto read = [&](const QString& relative, QSize limit) {
        QImageReader reader(relative);
        const QSize native = reader.size();
        if (!native.isValid()) return QPixmap();
        reader.setScaledSize(native.scaled(limit, Qt::KeepAspectRatio));
        return QPixmap::fromImage(reader.read());
    };
    const int padding=qMax(1,qMin(size.width(),size.height())/16);
    const QSize inner(qMax(1,size.width()-2*padding),qMax(1,size.height()-2*padding));
    if (!cut.isEmpty()) source = read(cut, inner);
    if (source.isNull() && !path.isEmpty()) {
        source = read(path, inner.boundedTo(QSize(720,720)));
    }
    if (!source.isNull()) {
        QPixmap framed(source.size()+QSize(2*padding,2*padding)); framed.fill(Qt::transparent);
        QPainter painter(&framed); painter.drawPixmap(padding,padding,source); painter.end();
        QPixmapCache::insert(key, framed);
        return framed;
    }
    QPixmap placeholder(size);
    placeholder.fill(Qt::transparent);
    QPainter p(&placeholder);
    p.setRenderHint(QPainter::Antialiasing);
    const qreal scale = qMin(size.width(), size.height()) / 100.0;
    p.translate(size.width() / 2.0, size.height() / 2.0);
    p.scale(scale, scale);
    p.setPen(QPen(QColor("#a59e96"), 2.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawArc(QRectF(-5, -19, 10, 10), -90 * 16, 270 * 16);
    QPolygonF hanger;
    hanger << QPointF(0, -9) << QPointF(0, -5) << QPointF(-24, 10) << QPointF(24, 10) << QPointF(0, -5);
    p.drawPolyline(hanger);
    return placeholder;
}

QPixmap Catalog::canvasPixmap(const Garment& g) const {
    const QSize logical(156,186);
    const int padding = 9;
    const auto path = imagePath(g);
    const auto digest = fileDigest(path);
    QString cutDigest;
    const auto cut = digest.isEmpty() ? QString() : acceptedCut(g,userRoot_,path,digest,&cutDigest);
    const auto key = QStringLiteral("canvas:%1:%2:%3:%4").arg(path,QString::fromLatin1(digest),cut,cutDigest);
    static QCache<QString,QPixmap> cache(64*1024); // KiB, independent of thumbnail eviction.
    if (auto* cached = cache.object(key)) return *cached;
    QImage original = digest.isEmpty() ? QImage() : QImageReader(path).read();
    if (original.isNull()) {
        auto placeholder = pixmap(g,logical*6,true);
        placeholder.setDevicePixelRatio(6);
        return placeholder;
    }
    QImage image = original;
    if (!cut.isEmpty()) {
        QImageReader reader(cut);
        if (reader.size() == original.size()) {
            auto matte = reader.read();
            if (!matte.isNull() && matte.hasAlphaChannel()) {
                matte = matte.convertToFormat(QImage::Format_ARGB32);
                original = original.convertToFormat(QImage::Format_ARGB32);
                bool clear = false, opaque = false, matches = true;
                for (int y=0; y<matte.height() && matches; ++y) {
                    const auto* row = reinterpret_cast<const QRgb*>(matte.constScanLine(y));
                    const auto* src = reinterpret_cast<const QRgb*>(original.constScanLine(y));
                    for (int x=0; x<matte.width(); ++x) {
                        clear |= qAlpha(row[x]) == 0;
                        opaque |= qAlpha(row[x]) == 255;
                        if (qAlpha(row[x]) && ((row[x]^src[x]) & 0xffffff)) { matches=false; break; }
                    }
                }
                if (clear && opaque && matches) image = matte;
            }
        }
    }
    const QSize content = image.size().scaled(logical-QSize(2*padding,2*padding),Qt::KeepAspectRatio).expandedTo(QSize(1,1));
    const int density = qBound(1,qMin(image.width()/content.width(),image.height()/content.height()),8);
    QPixmap framed((content+QSize(2*padding,2*padding))*density);
    framed.fill(Qt::transparent);
    QPainter painter(&framed);
    painter.drawImage(QPoint(padding*density,padding*density),image.scaled(content*density,Qt::IgnoreAspectRatio,Qt::SmoothTransformation));
    painter.end();
    framed.setDevicePixelRatio(density);
    cache.insert(key,new QPixmap(framed),qMax(1,framed.width()*framed.height()*4/1024));
    return framed;
}
