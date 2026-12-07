#pragma once
#include <QCryptographicHash>
#include <QDir>
#include <QJsonArray>
#include <QLockFile>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QUuid>

namespace {
#ifdef Q_OS_WIN
volatile LONG batchStop=0;
BOOL WINAPI cancelBatch(DWORD event) {
    if(event!=CTRL_C_EVENT && event!=CTRL_BREAK_EVENT) return FALSE;
    InterlockedExchange(&batchStop,1); return TRUE;
}
bool cancelled(){ return InterlockedCompareExchange(&batchStop,0,0)!=0; }
#else
bool cancelled(){return false;}
#endif
bool safePath(const QString &root, const QString &rel) {
    QString path=root;
    for (const auto &part : rel.split('/')) {
        if (part.isEmpty() || part.endsWith('.') || part.endsWith(' ') || part.contains(QRegularExpression(R"([\\:"<>|?*\x00-\x1f])")) ||
            part.contains(QRegularExpression("^(CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9])([.]|$)",QRegularExpression::CaseInsensitiveOption))) return false;
        path=QDir(path).filePath(part);
#ifdef Q_OS_WIN
        auto attr=GetFileAttributesW(reinterpret_cast<const wchar_t*>(QDir::toNativeSeparators(path).utf16()));
        if (attr!=INVALID_FILE_ATTRIBUTES && (attr&FILE_ATTRIBUTE_REPARSE_POINT)) return false;
#else
        if (QFileInfo(path).isSymLink()) return false;
#endif
    }
    return true;
}
QString sha(const QString &path) {
    QFile f(path); QCryptographicHash h(QCryptographicHash::Sha256);
    return f.open(QIODevice::ReadOnly) && h.addData(&f) ? QString::fromLatin1(h.result().toHex()) : QString();
}
QJsonDocument json(const QString &path) {
    QFile f(path); return f.open(QIODevice::ReadOnly)?QJsonDocument::fromJson(f.readAll()):QJsonDocument();
}
bool publish(const QString &path,const QByteArray &data) {
    QSaveFile f(path); return f.open(QIODevice::WriteOnly) && f.write(data)==data.size() && f.commit();
}
int runBatch(QStringList args) {
    auto fail=[](QString why){fprintf(stderr,"%s\n",qPrintable(why));return 1;};
    const QString usage="closet_cutout --batch [--personal] (--all | --id ID [--id ID ...]) [--redo | --delete]   (Ctrl+C cancels)";
    bool personal=false,all=false,redo=false,del=false; QSet<QString> ids;
    while (!args.isEmpty()) { auto a=args.takeFirst();
        if(a=="--id" && !args.isEmpty()) ids.insert(args.takeFirst()); else if(a=="--personal") personal=true;
        else if(a=="--all") all=true; else if(a=="--redo") redo=true; else if(a=="--delete") del=true; else return fail(usage);
    }
    if(all!=ids.isEmpty() || (redo&&del) || (all&&del)) return fail(usage);
    const QDir app(QCoreApplication::applicationDirPath());
    const QDir user(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation));
    const auto local=QFileInfo(user.absolutePath()); if(!safePath(local.absolutePath(),local.fileName())) return fail("unsafe user data root");
    const QString catRel="resources/catalog/", outRel=personal?"cutouts/v2":"example-cutouts/v2";
    if(!safePath(user.path(),outRel) || !safePath(personal?user.path():app.path(),personal?QStringLiteral("wardrobe.json"):catRel+"catalog.json")) return fail("unsafe directory");
    auto doc=json(personal?user.filePath("wardrobe.json"):app.filePath(catRel+"catalog.json"));
    if(personal?!doc.isArray():!doc.object()["garments"].isArray()) return fail("invalid catalog");
    const auto entries=personal?doc.array():doc.object()["garments"].toArray(); QJsonArray selected; QSet<QString> seen;
    for(auto v:entries){auto g=v.toObject();auto id=g["id"].toString();
        if(!QRegularExpression("^[A-Za-z0-9_{}-]+$").match(id).hasMatch() || seen.contains(id.toLower()) || !safePath(user.path(),outRel+'/'+id+".json")) return fail("invalid or duplicate ID");
        seen.insert(id.toLower()); if(personal && (QUuid(id).isNull() || (!g["image"].toString().isEmpty() && g["image"].toString()!="imports/"+id+".png"))) return fail("invalid wardrobe entry");
        if(ids.remove(id) || (all && !g["image"].toString().isEmpty())) selected.append(g);
    }
    if(!ids.isEmpty()) return fail("unknown ID");
    QDir out(user.filePath(outRel)); if(!out.mkpath(".")) return fail("cannot create output directory");
    if(!safePath(out.path(),"batch.lock")) return fail("unsafe lock");
    QLockFile lock(out.filePath("batch.lock")); if(!lock.tryLock()) return fail("batch already running");
#ifdef Q_OS_WIN
    SetConsoleCtrlHandler(cancelBatch,TRUE);
#endif
    int index=0; for(auto item:selected){if(cancelled()) return 130; auto g=item.toObject();QString id=g["id"].toString(),image=g["image"].toString();
        fprintf(stdout,"[%d/%d] %s ",++index,int(selected.size()),qPrintable(id));fflush(stdout);
        const auto manifest=out.filePath(id+".json");
        if(del){
            if(personal){if(QFileInfo::exists(manifest)&&!QFile::remove(manifest)) return fail("cannot delete manifest");}
            else if(!publish(manifest,QJsonDocument(QJsonObject{{"id",id},{"status","deleted"},{"version","v2"}}).toJson())) return fail("cannot disable bundled result");
            QRegularExpression match("^"+QRegularExpression::escape(id)+"-[0-9a-f]{64}[.]png$");
            for(auto name:out.entryList(QDir::Files)) if(match.match(name).hasMatch() && (!safePath(out.path(),name)||!QFile::remove(out.filePath(name)))) return fail("cannot remove result");
            puts("deleted");continue;
        }
        const QDir root=personal?user:app; const auto inputRel=personal?image:catRel+image;
        if ((!personal && (!image.startsWith("images/products/") || image.startsWith("images/products/cutouts/"))) || !safePath(root.path(),inputRel)) return fail("unsafe input");
        const auto input=root.filePath(inputRel), hash=sha(input); if(hash.isEmpty()) return fail("missing input");
        const auto source=personal?hash:g["sha256"].toString(); if(!QRegularExpression("^[a-f0-9]{64}$").match(source).hasMatch()) return fail("missing original asset fingerprint");
        const auto name=id+'-'+hash+".png"; if(!safePath(out.path(),name)) return fail("unsafe output");
        const auto dst=out.filePath(name); auto prev=json(manifest).object();
        const QString base=catRel+"images/products/cutouts/v2/"+id+".json";
        if(!personal && !safePath(app.path(),base)) return fail("unsafe packaged review");
        auto review=personal?QJsonObject():json(app.filePath(base)).object();
        bool reviewed=!personal && review["id"]==id && review["version"]=="v2" && review["displaySha256"]==hash && review["sourceSha256"]==source && review["status"]=="accepted";
        if(!redo && prev["id"]==id && prev["version"]=="v2" && prev["displaySha256"]==hash && prev["sourceSha256"]==source &&
           (prev["status"]=="rejected" || ((reviewed||personal) && prev["status"]=="accepted" && prev["rgbMatchesSource"].toBool() && !prev["outputSha256"].toString().isEmpty() && sha(dst)==prev["outputSha256"].toString()))) { puts("cached"); continue; }
        QTemporaryDir tmp(out.filePath("work-XXXXXX")); if(!tmp.isValid()) return fail("cannot stage result");
        const auto candidate=tmp.filePath("candidate.png"); QJsonObject row{{"id",id},{"version","v2"},{"sourceSha256",source},{"displaySha256",hash}};
        int rc=2; if(personal||reviewed) {
            QJsonObject decision; rc=matte({{},input,candidate,personal?QStringLiteral("personal"):id}, &decision);
            for(auto it=decision.begin();it!=decision.end();++it) row[it.key()]=it.value();
        } else row["reason"]=review["status"]=="rejected"?review["reason"].toString():QStringLiteral("no matching packaged image review");
        if(rc!=0 && rc!=2) return fail("image processing failed");
        if(!rc){QImage src(input),cut(candidate); if(cut.isNull()||cut.size()!=src.size()) return fail("invalid candidate dimensions");
            src=src.convertToFormat(QImage::Format_ARGB32);cut=cut.convertToFormat(QImage::Format_ARGB32); int clear=0,opaque=0,soft=0;
            for(int y=0;y<src.height();++y){const auto *s=reinterpret_cast<const QRgb*>(src.constScanLine(y)),*c=reinterpret_cast<const QRgb*>(cut.constScanLine(y));
                for(int x=0;x<src.width();++x){if((s[x]&0xffffff)!=(c[x]&0xffffff))return fail("source RGB mismatch");int a=qAlpha(c[x]);if(!a)++clear;else if(a==255)++opaque;else ++soft;}}
            if(!clear||!opaque)return fail("invalid alpha");row["rgbMatchesSource"]=true;row["alphaPixels"]=QJsonObject{{"clear",clear},{"opaque",opaque},{"soft",soft}};
            row["dimensions"]=QJsonArray{src.width(),src.height()};row["outputSha256"]=sha(candidate);
        }
        if(cancelled()) return 130;
        if(sha(input)!=hash)return fail("input changed during processing");
        if(!rc){QFile f(candidate);if(!f.open(QIODevice::ReadOnly)||!publish(dst,f.readAll()))return fail("cannot publish candidate");}
        row["status"]=rc?"rejected":"accepted";row["displaySha256After"]=hash;row["displayUnchanged"]=true;
        if(!publish(manifest,QJsonDocument(row).toJson()))return fail("cannot publish manifest");
        puts(rc?"rejected":"accepted");fflush(stdout);
    } return 0;
}
}
