#include "overlay.hpp"
#include <QFont>
#include <QFontMetricsF>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QRadialGradient>
#include <QTextLayout>
#include <QTextOption>
#include <algorithm>
#include <array>
#include <cmath>

namespace overlay {
static double smooth(double value) {
    value = qBound(0.0,value,1.0);
    return value*value*(3-2*value);
}
QColor artworkAccent(const QImage &image, QColor fallback) {
    if (image.isNull()) return fallback;
    struct Bin { double weight=0,red=0,green=0,blue=0; };
    std::array<Bin,16> bins{};
    const auto sample = image.scaled(40,40,Qt::IgnoreAspectRatio,Qt::SmoothTransformation);
    for (int y=0;y<sample.height();y++) for (int x=0;x<sample.width();x++) {
        const auto color = sample.pixelColor(x,y);
        const double saturation = color.hsvSaturationF(), value = color.valueF();
        if (color.alphaF()<.5 || saturation<.18 || value<.12 || color.hsvHueF()<0) continue;
        const double weight = saturation*std::sqrt(value);
        auto &bin = bins[qMin(15,int(color.hsvHueF()*16))];
        bin.weight += weight; bin.red += color.redF()*weight;
        bin.green += color.greenF()*weight; bin.blue += color.blueF()*weight;
    }
    const auto best = std::max_element(bins.begin(),bins.end(),[](const Bin &a,const Bin &b){return a.weight<b.weight;});
    if (best->weight<2) return fallback;
    QColor average = QColor::fromRgbF(best->red/best->weight,best->green/best->weight,best->blue/best->weight);
    return QColor::fromHslF(average.hslHueF(),qBound(.45,average.hslSaturationF(),.75),.70);
}
QString timeLabel(double seconds) {
    if (!std::isfinite(seconds)) seconds=0;
    const qint64 value = qint64(qBound(0.0,seconds,359999.0));
    if (value>=3600) return QString("%1:%2:%3").arg(value/3600).arg(value/60%60,2,10,QChar('0')).arg(value%60,2,10,QChar('0'));
    return QString("%1:%2").arg(value/60).arg(value%60,2,10,QChar('0'));
}
static QString keyFor(const QJsonObject &track) {
    for (auto name : {"id","videoId","url"}) if (!track[name].toString().isEmpty()) return track[name].toString();
    return track["title"].toString()+QChar(0x1f)+track["artist"].toString();
}
void Card::show() { reset=true; }
void Card::preview(double now) { reset=true; previewUntil=now+8; }

QImage Card::paint(const Visual &visual, const Options &options, double age, double entrance) const {
    const int height = options.artwork ? (options.video ? VIDEO_HEIGHT : HEIGHT) : COMPACT_HEIGHT;
    QImage result(WIDTH,height,QImage::Format_RGBA8888_Premultiplied);
    result.fill(Qt::transparent);
    QPainter p(&result);
    p.setRenderHints(QPainter::Antialiasing|QPainter::SmoothPixmapTransform);
    const QColor accent = options.carbon ? QColor("#ff2456") : options.adaptive ? visual.accent : options.accent;
    const QRectF body(16,16,WIDTH-32,height-32);
    // Several translucent rings keep the shadow soft without a blur pass per frame.
    for (int ring=10;ring>=1;ring--) {
        QColor shadow=accent; shadow.setAlpha(2);
        p.setPen(QPen(shadow,ring*1.8)); p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(body.adjusted(2,3,-2,0),22,22);
    }
    const int alpha = int(255*qBound(0,options.opacity,100)/100.0);
    QLinearGradient background(0,16,WIDTH,height);
    QColor tint=accent.darker(650); tint.setAlpha(alpha);
    background.setColorAt(0,tint); background.setColorAt(1,QColor(15,17,23,alpha));
    p.setPen(QColor(255,255,255,24)); p.setBrush(background);
    p.drawRoundedRect(body,22,22);
    if (options.carbon) {
        const QColor red("#ff2456"), purple("#ad39ff");
        const double motion=options.animated ? age : 0;
        QPainterPath shell; shell.addRoundedRect(body,22,22);
        p.save(); p.setClipPath(shell);
        QLinearGradient base(0,0,WIDTH,height);
        base.setColorAt(0,QColor(13,10,19,alpha)); base.setColorAt(.5,QColor(5,5,9,alpha)); base.setColorAt(1,QColor(24,7,25,alpha));
        p.fillRect(body,base);
        // Tight crossed twill, shaded in alternating directions like woven carbon.
        for (int y=16;y<height;y+=8) for (int x=16;x<WIDTH;x+=8) {
            const bool diagonal=((x+y)/8)%4<2;
            QLinearGradient weave(x,y,x+8,y+8);
            weave.setColorAt(0,QColor(255,255,255,diagonal ? 16 : 3));
            weave.setColorAt(1,QColor(0,0,0,diagonal ? 16 : 65));
            p.fillRect(QRectF(x,y,diagonal ? 7 : 3,diagonal ? 3 : 7),weave);
        }
        for (int side=0;side<2;side++) {
            const double x=side ? WIDTH-23 : 23;
            QColor color=side ? purple : red;
            QPainterPath circuit; circuit.moveTo(x,46); circuit.lineTo(x,height*.38);
            circuit.lineTo(x+(side ? -6 : 6),height*.38+12); circuit.lineTo(x+(side ? -6 : 6),height-64);
            for (int halo=3;halo>=0;halo--) {
                QColor glow=color; glow.setAlpha(halo ? 16 : 190);
                p.setPen(QPen(glow,halo ? halo*3 : 1));p.drawPath(circuit);
            }
            const double travel=std::fmod(motion*.21+side*.47,1.0);
            const QPointF spark=circuit.pointAtPercent(travel);
            QRadialGradient flare(spark,12);color.setAlpha(180);flare.setColorAt(0,color);flare.setColorAt(1,Qt::transparent);
            p.setPen(Qt::NoPen);p.setBrush(flare);p.drawEllipse(spark,12,12);
            p.setBrush(Qt::white);p.drawEllipse(spark,1.3,1.3);
        }
        QRadialGradient bloom(QPointF(WIDTH,height-50),210);
        bloom.setColorAt(0,QColor(134,14,230,36));bloom.setColorAt(1,Qt::transparent);p.fillRect(body,bloom);
        p.restore();
        QLinearGradient rim(16,16,WIDTH-16,height-16);
        rim.setColorAt(0,red);rim.setColorAt(.4,QColor(88,17,64));rim.setColorAt(.7,purple);rim.setColorAt(1,red);
        p.setBrush(Qt::NoBrush);
        for (int halo=3;halo>=0;halo--) {
            p.setOpacity(halo ? .08 : .85);p.setPen(QPen(rim,halo ? halo*3 : 1.2));p.drawRoundedRect(body,22,22);
        }
        p.setOpacity(1);
        // Segmented corner brackets and a row of moving signal bars.
        p.setPen(QPen(red,2));p.drawLine(37,19,98,19);p.drawLine(19,38,19,76);
        p.setPen(QPen(purple,2));p.drawLine(WIDTH-98,height-19,WIDTH-37,height-19);p.drawLine(WIDTH-19,height-76,WIDTH-19,height-38);
        p.setPen(Qt::NoPen);
        for (int i=0;i<28;i++) {
            const double energy=.25+.75*std::pow(std::sin(i*.72+motion*2.7),2);
            p.setBrush(i<14 ? red : purple);
            p.setOpacity(.25+.6*energy);
            p.drawRoundedRect(QRectF(42+i*10,height-29-5*energy,5,2+5*energy),1,1);
        }
        p.setOpacity(1);
    }
    const int left=40, content=280, info=options.artwork ? (options.video ? 218 : 340) : 44;
    if (options.artwork) {
        const QRectF tile(left,32,content,options.video ? 158 : content);
        p.setPen(Qt::NoPen);
        for (int ring=12;ring>=1;ring--) {
            p.setBrush(QColor(0,0,0,3));
            p.drawRoundedRect(tile.adjusted(-ring/2.0,4-ring/3.0,ring/2.0,4+ring/3.0),16,16);
        }
        QPainterPath clip; clip.addRoundedRect(tile,14,14);
        p.save(); p.setClipPath(clip);
        p.fillRect(tile,options.video ? QColor(7,8,12) : accent.darker(220));
        const QImage &picture = options.video && !visual.video.isNull() ? visual.video : visual.art;
        if (!picture.isNull()) {
            if (options.video) {
                QSizeF fitted=picture.size(); fitted.scale(tile.size(),Qt::KeepAspectRatio);
                QRectF destination(tile.center()-QPointF(fitted.width()/2,fitted.height()/2),fitted);
                p.drawImage(destination,picture);
            } else {
                int side=qMin(picture.width(),picture.height());
                p.drawImage(tile,picture,QRect((picture.width()-side)/2,(picture.height()-side)/2,side,side));
            }
        } else {
            p.setPen(Qt::white); p.setFont(QFont(options.font,options.video ? 42 : 64));
            p.drawText(tile,Qt::AlignCenter,QString::fromUtf8("♫"));
        }
        if (entrance>.08 && entrance<.92) {
            double sweep=(entrance-.08)/.84, x=left-160+(content+320)*sweep;
            QLinearGradient light(x-95,32,x+95,312);
            light.setColorAt(0,Qt::transparent);
            light.setColorAt(.5,QColor(255,255,255,int(32*std::sin(sweep*3.141592653589793))));
            light.setColorAt(1,Qt::transparent); p.fillRect(tile,light);
        }
        p.restore();
        QLinearGradient highlight(left,32,left+content,tile.bottom());
        highlight.setColorAt(0,QColor(255,255,255,85)); highlight.setColorAt(.45,QColor(255,255,255,18));
        highlight.setColorAt(1,QColor(255,255,255,5));
        p.setBrush(Qt::NoBrush); p.setPen(QPen(highlight,1)); p.drawRoundedRect(tile,14,14);
    }
    p.save();
    p.setOpacity(smooth((entrance-.12)/.55));
    p.translate(0,10*(1-smooth((entrance-.12)/.7)));
    const auto track=visual.state["track"].toObject();
    const QString status=visual.state["status"].toString();
    p.setPen(accent); p.setFont(QFont(options.font,9,QFont::Bold));
    p.drawText(left,info,status=="Paused" ? "PAUSED" : status=="Loading" ? "LOADING NEXT SONG" : "NOW PLAYING");

    // QTextLayout preserves Unicode shaping and wraps at word boundaries, including long words.
    QFont titleFont(options.font,16,QFont::DemiBold);
    QTextLayout title(track["title"].toString(),titleFont);
    QTextOption wrap; wrap.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere); title.setTextOption(wrap);
    title.beginLayout();
    double textHeight=0;
    while (true) {
        auto line=title.createLine(); if (!line.isValid()) break;
        line.setLineWidth(content); line.setPosition(QPointF(0,textHeight)); textHeight+=line.height();
    }
    title.endLayout();
    const double viewport=58;
    double scroll=0;
    if (textHeight>viewport) {
        const double travel=textHeight-viewport;
        const double movement=qMax(2.0,travel/13.0);
        const double cycle=4+movement*2;
        const double phase=std::fmod(qMax(0.0,age),cycle);
        if (phase>2 && phase<2+movement) scroll=travel*(phase-2)/movement;
        else if (phase>=2+movement && phase<4+movement) scroll=travel;
        else if (phase>=4+movement) scroll=travel*(1-(phase-4-movement)/movement);
    }
    p.save(); p.setClipRect(QRectF(left,info+14,content,viewport)); p.setPen(Qt::white);
    title.draw(&p,QPointF(left,info+14-scroll)); p.restore();
    p.setFont(QFont(options.font,11)); p.setPen(QColor("#b9bac7"));
    p.drawText(QRect(left,info+78,content,24),Qt::AlignLeft,p.fontMetrics().elidedText(track["artist"].toString(),Qt::ElideRight,content));
    const double duration=qMax(0.0,visual.state["duration"].toDouble());
    const double position=qMax(0.0,visual.state["position"].toDouble());
    if (options.progress && duration>0) {
        p.setPen(Qt::NoPen); p.setBrush(QColor(255,255,255,24)); p.drawRoundedRect(QRectF(left,info+124,content,3),1.5,1.5);
        p.setBrush(accent); p.drawRoundedRect(QRectF(left,info+124,content*qBound(0.0,position/duration,1.0)*smooth((entrance-.25)/.75),3),1.5,1.5);
    }
    if (options.timestamps) {
        p.setPen(QColor("#a8aab9")); p.setFont(QFont(options.font,9));
        p.drawText(QRect(left,info+136,content/2,20),Qt::AlignLeft,timeLabel(duration>0?qMin(position,duration):position));
        p.drawText(QRect(left+content/2,info+136,content/2,20),Qt::AlignRight,duration>0 ? QString::fromUtf8("−")+timeLabel(qMax(0.0,duration-position)) : QString::fromUtf8("—"));
    }
    p.restore();
    if (options.carbon && options.artwork) {
        const int tileBottom=options.video ? 190 : 312;
        QLinearGradient rail(40,tileBottom,320,tileBottom);
        rail.setColorAt(0,QColor("#ff2456")); rail.setColorAt(1,QColor("#ad39ff"));
        p.setPen(QPen(rail,2));p.drawLine(51,tileBottom+5,309,tileBottom+5);
        p.setPen(QPen(QColor("#ff2456"),2));p.drawLine(35,45,35,68);p.drawLine(35,27,65,27);
        p.setPen(QPen(QColor("#ad39ff"),2));p.drawLine(325,tileBottom-10,325,tileBottom-33);p.drawLine(295,tileBottom+5,325,tileBottom+5);
    }
    return result;
}

// A deterministic, bounded-cost transition: no per-frame random state or blur passes.
// Strips assemble along curved paths, followed by a travelling light and orbiting sparks.
static QImage cinematic(const QImage &card, QColor accent, double progress, bool leaving) {
    const double t=qBound(0.0,progress,1.0);
    QImage output(card.size(),QImage::Format_RGBA8888_Premultiplied); output.fill(Qt::transparent);
    if ((leaving && t>=1) || (!leaving && t<=0)) return output;
    if (!leaving && t>=1) return card;
    QPainter p(&output); p.setRenderHints(QPainter::Antialiasing|QPainter::SmoothPixmapTransform);
    const double w=card.width(), h=card.height(), pi=3.141592653589793;
    constexpr int strips=24;
    for (int i=0;i<strips;i++) {
        const double delay=.24*(leaving ? (strips-1-i) : i)/(strips-1);
        const double phase=qBound(0.0,(t-delay)/.76,1.0);
        const double reveal=leaving ? 1-smooth(phase) : 1-std::pow(1-phase,3);
        if (reveal<=0) continue;
        const double unrest=1-reveal, direction=i%2 ? 1 : -1;
        const double y=h*i/strips, bottom=h*(i+1)/strips;
        p.save(); p.setOpacity(smooth(reveal/.55));
        p.translate(w/2+direction*unrest*(38+22*std::sin(i*1.7)),h/2+unrest*(leaving ? -36 : 46));
        p.rotate(direction*unrest*5); p.scale(1-.18*unrest,1-.06*unrest); p.translate(-w/2,-h/2);
        p.drawImage(QRectF(0,y,w,bottom-y),card,QRectF(0,y,w,bottom-y)); p.restore();
    }
    const double envelope=std::pow(std::sin(pi*t),2);
    // A clipped diagonal gleam travels across the assembled card.
    p.save();
    p.setCompositionMode(QPainter::CompositionMode_SourceAtop);
    const double sweep=(leaving ? 1-t : t)*(w+h*.45+160)-80;
    QLinearGradient beam(sweep-60,0,sweep+60,h*.35);
    beam.setColorAt(0,Qt::transparent); beam.setColorAt(.5,QColor(255,255,255,int(100*envelope))); beam.setColorAt(1,Qt::transparent);
    p.fillRect(output.rect(),beam); p.restore();
    p.setCompositionMode(QPainter::CompositionMode_Plus);
    for (int i=0;i<32;i++) {
        const double seed=i*2.3999632297;
        const double orbit=seed+(leaving ? -t : t)*1.8;
        const double radius=(leaving ? t : 1-t);
        QPointF center(w/2+std::cos(orbit)*(w*.34+radius*30),h/2+std::sin(orbit)*(h*.40+radius*20));
        const double sparkle=envelope*(.35+.65*std::pow(std::sin(seed+t*7),2));
        QColor glow=accent; glow.setAlphaF(.18*sparkle);
        QRadialGradient halo(center,7); halo.setColorAt(0,glow); halo.setColorAt(1,Qt::transparent);
        p.setPen(Qt::NoPen); p.setBrush(halo); p.drawEllipse(center,7,7);
        glow.setAlphaF(.9*sparkle); p.setBrush(glow); p.drawEllipse(center,1.2,1.2);
        if (i%5==0) {
            p.setPen(QPen(glow,.8)); p.drawLine(center-QPointF(4,0),center+QPointF(4,0));
            p.drawLine(center-QPointF(0,4),center+QPointF(0,4));
        }
    }
    return output;
}

QImage Card::frame(const QJsonObject &input, const QImage &art, bool connected, const Options &o, double now, const QImage &video, const QString &videoKey) {
    lastDisplay=false;
    const int height=o.artwork ? (o.video ? VIDEO_HEIGHT : HEIGHT) : COMPACT_HEIGHT;
    auto blank=[height](){ QImage image(WIDTH,height,QImage::Format_RGBA8888_Premultiplied); image.fill(Qt::transparent); return image; };
    auto hide=[&]() {
        if (!o.animated || lastFrame.isNull()) { exitStarted=-1; lastFrame={}; return blank(); }
        if (exitStarted<0) exitStarted=now;
        double progress=(now-exitStarted)/qMax(.1,o.duration);
        if (progress>=1) { lastFrame={}; return blank(); }
        lastDisplay=true;
        return cinematic(lastFrame,o.carbon ? QColor("#ad39ff") : o.adaptive ? current.accent : o.accent,progress,true);
    };
    QJsonObject state=input;
    QImage image=art;
    bool preview=previewing(now);
    if (preview) {
        connected=true;
        if (state["track"].toObject().isEmpty()) {
            state=QJsonObject{{"track",QJsonObject{{"id","preview"},{"title","Midnight in Motion"},{"artist","The Night Session"}}},{"duration",240},{"position",87}};
        }
        state["status"]="Playing";
    }
    QString status=state["status"].toString();
    bool ready=connected && (status=="Playing" || (status=="Paused" && o.paused));
    if (!ready) {
        // Keep the old visual through a short loading gap so the next song can crossfade.
        if (connected && status=="Loading" && visible && !current.key.isEmpty() && now-lastReady<15) {
            state=current.state; state["status"]="Loading"; image=current.art;
        } else { visible=false; return hide(); }
    } else {
        lastReady=now;
        const auto key=keyFor(state["track"].toObject());
        if (key!=pendingKey) { pendingKey=key; pendingSince=now; }
        // Give the asynchronous artwork loader a moment before fading to a placeholder.
        if (key!=current.key && !state["track"].toObject()["artwork"].toString().isEmpty() && image.isNull() && now-pendingSince<.7 && visible) {
            state=current.state; state["status"]="Loading"; image=current.art;
        }
    }
    auto track=state["track"].toObject();
    if (track.isEmpty()) { visible=false; return hide(); }
    QString key=keyFor(track);
    const bool holding=state["status"].toString()=="Loading";
    const bool usableVideo=holding ? !current.video.isNull() : o.video && videoKey==key && !video.isNull();
    QString signature=QString::number(usableVideo)+key+QChar(0x1f)+track["title"].toString()+QChar(0x1f)+track["artist"].toString()+QString::number(image.cacheKey())+QString::number(o.accent.rgba());
    bool newTrack=key!=current.key;
    bool expired=o.briefly && now-entered>=o.displaySeconds+qMax(.1,o.duration) && !preview;
    if (reset || !visible || (newTrack && expired)) {
        entered=now; previous={}; changed=-100; reset=false; changingTrack=false;
    } else if (signature!=current.signature) {
        previous=current; changed=now;
        if (newTrack) { entered=now; changingTrack=true; }
    }
    if (signature!=current.signature) {
        current.art=image; current.key=key; current.signature=signature;
        current.accent=artworkAccent(image,o.accent);
    }
    if (!holding) current.video=usableVideo ? video : QImage{};
    current.state=state;
    visible=true;
    double entrance=o.animated ? qBound(0.0,(now-entered)/qMax(.1,o.duration),1.0) : 1;
    // Track crossfades should not replay the full slide/scale entrance.
    if (changingTrack) entrance=1;
    if (o.briefly && !preview && now-entered>=o.displaySeconds) return hide();
    exitStarted=-1;
    lastDisplay=true;
    QImage card=paint(current,o,now-entered,entrance);
    double blend=o.animated ? smooth((now-changed)/.55) : 1;
    if (!previous.key.isEmpty() && blend<1) {
        QImage old=paint(previous,o,now-entered,1);
        QPainter composite(&old);
        // Plus blends premultiplied pixels linearly without a dark midpoint.
        composite.setCompositionMode(QPainter::CompositionMode_DestinationIn); composite.fillRect(old.rect(),QColor(0,0,0,int(255*(1-blend))));
        composite.setCompositionMode(QPainter::CompositionMode_Plus); composite.setOpacity(blend); composite.drawImage(0,0,card); composite.end();
        card=old;
    }
    lastFrame=o.animated ? cinematic(card,o.carbon ? QColor("#ad39ff") : o.adaptive ? current.accent : o.accent,entrance,false) : card;
    return lastFrame;
}
}
