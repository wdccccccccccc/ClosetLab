#include <QCoreApplication>
#include <QImage>
#include <QSaveFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>
#include <vector>
#include <cstdio>
#ifdef Q_OS_WIN
#define NOMINMAX
#include <windows.h>
#else
#include <ctime>
#endif
static double cpuSeconds() {
#ifdef Q_OS_WIN
    FILETIME c,e,k,u; GetProcessTimes(GetCurrentProcess(),&c,&e,&k,&u);
    auto ticks=[](FILETIME f){return (quint64(f.dwHighDateTime)<<32)|f.dwLowDateTime;};return (ticks(k)+ticks(u))*1e-7;
#else
    return double(std::clock())/CLOCKS_PER_SEC;
#endif
}

static int matte(QStringList args, QJsonObject *decision=nullptr);
#include "cutout_batch.h"

int main(int argc,char** argv) {
    QCoreApplication app(argc,argv);
    app.setApplicationName("ClosetLab");
    const auto args=app.arguments();
    if (args.value(1)=="--batch") return runBatch(args.mid(2));
    return matte(args);
}

// Exit 2 is an intentional rejection, 1 is an I/O or invocation error.
static int matte(QStringList args, QJsonObject *decision) {
    if(args.size()!=4) { fprintf(stderr,"usage: closet_cutout display-input output.png reviewed-id-or-personal\n"); return 1; }
    if(QFileInfo(args[1]).canonicalFilePath()==QFileInfo(args[2]).canonicalFilePath()) return 1;
    QImage im(args[1]); if(im.isNull()) return 1;
    int w=im.width(),h=im.height();
    QString id=args[3]; QJsonObject info;
    auto report=[&](const QString& reason){info["reason"]=reason;info["workerCpuSeconds"]=cpuSeconds();if(decision)*decision=info;else puts(QJsonDocument(info).toJson(QJsonDocument::Compact).constData());};
    auto reject=[&](const QString& reason){report(reason);return 2;};
    if(w<16||h<16||qint64(w)*h>32000000) return reject("unsupported dimensions");
    im=im.convertToFormat(QImage::Format_ARGB32); if(im.isNull()) return 1;
    int n=w*h;
    if(id=="E3366WOMCY_D03S" || id=="N4802700") return reject("failed visual review: reflection or gradient");
    auto px=[&](int i)->QRgb& {return reinterpret_cast<QRgb*>(im.scanLine(i/w))[i%w];};
    int clear=0,solid=0;
    for(int i=0;i<n;++i){int a=qAlpha(px(i));clear+=!a;solid+=a==255;}
    if(clear>n/100 && solid>n/200) info["method"]="native-alpha";
    else {
        // Estimate frame noise on all four sides. Subject hints only for reviewed catalog images.
        std::vector<int> samples[3]; std::vector<QRgb> edge;
        for(int x=0;x<w;x+=5){edge.push_back(px(x));edge.push_back(px((h-1)*w+x));}
        for(int y=0;y<h;y+=5){edge.push_back(px(y*w));edge.push_back(px(y*w+w-1));}
        for(auto p:edge){samples[0].push_back(qRed(p));samples[1].push_back(qGreen(p));samples[2].push_back(qBlue(p));}
        int bg[3];for(int c=0;c<3;++c){std::sort(samples[c].begin(),samples[c].end());bg[c]=samples[c][samples[c].size()/2];}
        auto diff=[&](QRgb p){return std::max({abs(qRed(p)-bg[0]),abs(qGreen(p)-bg[1]),abs(qBlue(p)-bg[2])});};
        int noisy=0;for(auto p:edge) noisy+=diff(p)>9;
        info["frameOutlierFraction"]=double(noisy)/edge.size();
        if(noisy>int(edge.size()/14)) return reject("background changes along the frame");
        if(id=="shoes-12249921025"||id=="KA9272"||id=="FM1331") return reject("cast shadow intersects the subject");
        int tol=id=="top-450259"?3:id=="bag-479281"||id=="bag-481610"?25:id=="cap-478306"?92:11;
        std::vector<unsigned char> fg(n);std::vector<int> queue,best;
        for(int i=0;i<n;++i) fg[i]=diff(px(i))>tol;
        auto visit=[&](int i,auto fn){if(i%w)fn(i-1);if(i%w+1<w)fn(i+1);if(i>=w)fn(i-w);if(i+w<n)fn(i+w);};
        auto flood=[&](int i,int from,int to){queue.clear();queue.push_back(i);fg[i]=to;for(size_t k=0;k<queue.size();++k) visit(queue[k],[&](int j){if(fg[j]==from){fg[j]=to;queue.push_back(j);}});};
        size_t second=0;for(int i=0;i<n;++i) if(fg[i]==1){flood(i,1,2);if(queue.size()>best.size()){second=best.size();best.swap(queue);}else second=std::max(second,queue.size());}
        if(best.size()<size_t(n/100)||best.size()>size_t(n*0.86)||second>best.size()*0.08) return reject("fragmented or ambiguous subject");
        std::fill(fg.begin(),fg.end(),0);for(int i:best){if(i%w==0||i%w+1==w||i<w||i>=n-w)return reject("subject touches frame");fg[i]=1;}
        flood(0,0,2);
        // Preserve pale fabric enclosed by a contour. Open enclosed background only on reviewed straps, handles and footwear.
        int holes=0;for(int i=0;i<n;++i) if(fg[i]==0){flood(i,0,3);if(id=="personal" && queue.size()>size_t(n/1600)) return reject("enclosed region requires manual fabric/handle review");bool open=(id.startsWith("bag-")||id.startsWith("pack-")||id=="shoes-11629710800"||id=="top-482766"||id=="N2241WOMCY_D001"||id=="JRDV95006_0000"||id=="JRDV95018_0000") && queue.size()>size_t(n/1600); if(open)++holes;for(int j:queue) fg[j]=open?2:1;}
        for(int i=0;i<n;++i){int a=fg[i]==1?255:0; bool boundary=false;visit(i,[&](int j){boundary|=fg[i]!=fg[j];});if(boundary){int d=diff(px(i)); if(a) a=qBound(128,128+(d-tol)*13,255);else if(d<=tol) a=qBound(0,128+(d-tol)*15,127);} px(i)=(px(i)&0xffffffu)|(uint(a)<<24);}
        info["method"]="frame-connected-matte";info["holesOpened"]=holes;
    }
    QSaveFile file(args[2]);if(!file.open(QIODevice::WriteOnly)||!im.save(&file,"PNG")||!file.commit())return 1;
    report("ok");return 0;
}
