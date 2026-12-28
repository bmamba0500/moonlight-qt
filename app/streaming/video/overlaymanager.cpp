#include "overlaymanager.h"
#include "path.h"

#include <QColor>
#include <QFont>
#include <QFontMetricsF>
#include <QImage>
#include <QPainter>
#include <QPainterPath>
#include <QString>
#include <QStringList>
#include <QVector>
#include <QtMath>

#include <string.h>

using namespace Overlay;

namespace {

struct HudRow {
    QColor labelColor;
    QString label;
    QString value;
    QColor valueColor;
    QString detail;
};

QFont makeHudFont(const QStringList& families, int pixelSize, QFont::Weight weight)
{
    QFont font;
    font.setFamilies(families);
    font.setPixelSize(pixelSize);
    font.setWeight(weight);
    font.setStyleStrategy(QFont::PreferAntialias);
    return font;
}

QColor latencyColor(double ms, double warnMs, double critMs)
{
    if (ms >= critMs) {
        return QColor(255, 86, 86);
    }
    if (ms >= warnMs) {
        return QColor(255, 209, 102);
    }
    return QColor(245, 247, 250);
}

QColor dropRateColor(double pct)
{
    if (pct >= 2.0) {
        return QColor(255, 86, 86);
    }
    if (pct >= 0.5) {
        return QColor(255, 209, 102);
    }
    return QColor(245, 247, 250);
}

} // namespace

OverlayManager::OverlayManager() :
    m_Renderer(nullptr),
    m_FontData(Path::readDataFile("ModeSeven.ttf")),
    m_HasPerfStats(false)
{
    memset(m_Overlays, 0, sizeof(m_Overlays));

    m_Overlays[OverlayType::OverlayDebug].color = {0xD0, 0xD0, 0x00, 0xFF};
    m_Overlays[OverlayType::OverlayDebug].fontSize = 20;

    m_Overlays[OverlayType::OverlayStatusUpdate].color = {0xCC, 0x00, 0x00, 0xFF};
    m_Overlays[OverlayType::OverlayStatusUpdate].fontSize = 36;

    if (TTF_Init() != 0) {
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                    "TTF_Init() failed: %s",
                    TTF_GetError());
        return;
    }
}

OverlayManager::~OverlayManager()
{
    for (int i = 0; i < OverlayType::OverlayMax; i++) {
        if (m_Overlays[i].surface != nullptr) {
            SDL_FreeSurface(m_Overlays[i].surface);
        }
        if (m_Overlays[i].font != nullptr) {
            TTF_CloseFont(m_Overlays[i].font);
        }
    }

    TTF_Quit();
}

bool OverlayManager::isOverlayEnabled(OverlayType type)
{
    return m_Overlays[type].enabled;
}

char* OverlayManager::getOverlayText(OverlayType type)
{
    return m_Overlays[type].text;
}

void OverlayManager::updateOverlayText(OverlayType type, const char* text)
{
    SDL_utf8strlcpy(m_Overlays[type].text, text, sizeof(m_Overlays[0].text));
    setOverlayTextUpdated(type);
}

int OverlayManager::getOverlayMaxTextLength()
{
    return sizeof(m_Overlays[0].text);
}

int OverlayManager::getOverlayFontSize(OverlayType type)
{
    return m_Overlays[type].fontSize;
}

SDL_Surface* OverlayManager::getUpdatedOverlaySurface(OverlayType type)
{
    return (SDL_Surface*)SDL_AtomicSetPtr((void**)&m_Overlays[type].surface, nullptr);
}

void OverlayManager::setOverlayTextUpdated(OverlayType type)
{
    if (m_Overlays[type].enabled) {
        notifyOverlayUpdated(type);
    }
}

void OverlayManager::setOverlayState(OverlayType type, bool enabled)
{
    bool stateChanged = m_Overlays[type].enabled != enabled;

    m_Overlays[type].enabled = enabled;

    if (stateChanged) {
        if (!enabled) {
            m_Overlays[type].text[0] = 0;
        }

        notifyOverlayUpdated(type);
    }
}

SDL_Color OverlayManager::getOverlayColor(OverlayType type)
{
    return m_Overlays[type].color;
}

void OverlayManager::setPerfStatsConfig(const PerfStatsConfig& config)
{
    QMutexLocker locker(&m_PerfStatsLock);
    m_PerfStatsConfig = config;
}

void OverlayManager::updatePerfStats(const PerfStatsData& stats)
{
    {
        QMutexLocker locker(&m_PerfStatsLock);
        m_LastPerfStats = stats;
        m_HasPerfStats = true;
    }

    if (m_Overlays[OverlayDebug].enabled) {
        notifyOverlayUpdated(OverlayDebug);
    }
}

void OverlayManager::setOverlayRenderer(IOverlayRenderer* renderer)
{
    QWriteLocker lock(&m_OverlayRendererLock);
    m_Renderer = renderer;
}

void OverlayManager::notifyOverlayUpdated(OverlayType type)
{
    QReadLocker lock(&m_OverlayRendererLock);

    if (m_Renderer == nullptr) {
        return;
    }

    SDL_Surface* newSurface = nullptr;

    if (type == OverlayDebug && m_Overlays[type].enabled) {
        PerfStatsConfig cfg;
        PerfStatsData data;
        bool hasData;
        {
            QMutexLocker statsLock(&m_PerfStatsLock);
            cfg = m_PerfStatsConfig;
            data = m_LastPerfStats;
            hasData = m_HasPerfStats;
        }

        if (hasData) {
            newSurface = RenderPerfOverlayMsiStyle(data, cfg);
        }
    }
    else if (m_Overlays[type].enabled) {
        // Construct the required font to render status overlays
        if (m_Overlays[type].font == nullptr) {
            if (m_FontData.isEmpty()) {
                SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,
                             "SDL overlay font failed to load");
                return;
            }

            m_Overlays[type].font = TTF_OpenFontRW(SDL_RWFromConstMem(m_FontData.constData(), m_FontData.size()),
                                                   1,
                                                   m_Overlays[type].fontSize);
            if (m_Overlays[type].font == nullptr) {
                SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                            "TTF_OpenFont() failed: %s",
                            TTF_GetError());
                return;
            }
        }

        newSurface = RenderTextOutlinedWrapped(m_Overlays[type].font,
                                               m_Overlays[type].text,
                                               m_Overlays[type].color,
                                               {0, 0, 0, 255},
                                               4,
                                               1024);
    }

    // Exchange the old surface with the new one
    SDL_Surface* oldSurface = (SDL_Surface*)SDL_AtomicSetPtr(
        (void**)&m_Overlays[type].surface,
        newSurface);

    // Notify the renderer
    m_Renderer->notifyOverlayUpdated(type);

    // Free the old surface
    if (oldSurface != nullptr) {
        SDL_FreeSurface(oldSurface);
    }
}

SDL_Surface* OverlayManager::RenderPerfOverlayMsiStyle(const PerfStatsData& stats, const PerfStatsConfig& config)
{
    const bool zh = config.chinese;

    // MSI Afterburner / RTSS inspired palette
    const QColor colOrange(255, 153, 0);     // Video stream & bitrate
    const QColor colCyan(0, 216, 255);       // Frame rates
    const QColor colPurple(199, 146, 234);   // Host processing
    const QColor colGreen(77, 240, 90);      // Network health
    const QColor colYellow(255, 209, 102);   // Decode / queue / render timing
    const QColor colValue(245, 247, 250);    // Bright white values
    const QColor colDetail(159, 176, 195);   // Subtle unit / secondary detail

    QVector<HudRow> rows;
    rows.reserve(12);

    if (stats.hasStreamInfo && config.showVideoStream) {
        rows.push_back({
            colOrange,
            zh ? QStringLiteral("视频流") : QStringLiteral("STREAM"),
            QStringLiteral("%1x%2  %3").arg(stats.width).arg(stats.height).arg(stats.totalFps, 0, 'f', 1),
            colValue,
            QStringLiteral("FPS  %1").arg(stats.codec)
        });
    }

    if (stats.hasBitrate && config.showBitrate) {
        rows.push_back({
            colOrange,
            zh ? QStringLiteral("码率") : QStringLiteral("BITRATE"),
            QStringLiteral("%1").arg(stats.avgMbps, 0, 'f', 1),
            colValue,
            zh ? QStringLiteral("Mbps  (峰值 %1)").arg(stats.peakMbps, 0, 'f', 1)
               : QStringLiteral("Mbps  (pk %1)").arg(stats.peakMbps, 0, 'f', 1)
        });
    }

    if (stats.hasFpsStats && config.showIncomingFps) {
        rows.push_back({
            colCyan,
            zh ? QStringLiteral("接收帧率") : QStringLiteral("NET FPS"),
            QStringLiteral("%1").arg(stats.receivedFps, 0, 'f', 1),
            colValue,
            QStringLiteral("FPS")
        });
    }

    if (stats.hasFpsStats && config.showDecodingFps) {
        rows.push_back({
            colCyan,
            zh ? QStringLiteral("解码帧率") : QStringLiteral("DEC FPS"),
            QStringLiteral("%1").arg(stats.decodedFps, 0, 'f', 1),
            colValue,
            QStringLiteral("FPS")
        });
    }

    if (stats.hasFpsStats && config.showRenderingFps) {
        rows.push_back({
            colCyan,
            zh ? QStringLiteral("渲染帧率") : QStringLiteral("REN FPS"),
            QStringLiteral("%1").arg(stats.renderedFps, 0, 'f', 1),
            colValue,
            QStringLiteral("FPS")
        });
    }

    if (stats.hasHostLatency && config.showHostLatency) {
        rows.push_back({
            colPurple,
            zh ? QStringLiteral("主机延迟") : QStringLiteral("HOST LAT"),
            QStringLiteral("%1").arg(stats.avgHostLatMs, 0, 'f', 1),
            latencyColor(stats.avgHostLatMs, 12.0, 25.0),
            zh ? QStringLiteral("ms  (%1/%2)").arg(stats.minHostLatMs, 0, 'f', 1).arg(stats.maxHostLatMs, 0, 'f', 1)
               : QStringLiteral("ms  (min %1 / max %2)").arg(stats.minHostLatMs, 0, 'f', 1).arg(stats.maxHostLatMs, 0, 'f', 1)
        });
    }

    if (stats.hasRenderStats && config.showNetDropped) {
        rows.push_back({
            colGreen,
            zh ? QStringLiteral("网络丢帧") : QStringLiteral("NET DROP"),
            QStringLiteral("%1%").arg(stats.netDropPct, 0, 'f', 2),
            dropRateColor(stats.netDropPct),
            QString()
        });
    }

    if (stats.hasRenderStats && config.showJitterDropped) {
        rows.push_back({
            colGreen,
            zh ? QStringLiteral("抖动丢帧") : QStringLiteral("JIT DROP"),
            QStringLiteral("%1%").arg(stats.jitterDropPct, 0, 'f', 2),
            dropRateColor(stats.jitterDropPct),
            QString()
        });
    }

    if (stats.hasRenderStats && config.showNetworkLatency) {
        if (stats.hasRtt) {
            rows.push_back({
                colGreen,
                zh ? QStringLiteral("网络延迟") : QStringLiteral("NET LAT"),
                QStringLiteral("%1").arg(stats.rttMs),
                latencyColor(stats.rttMs, 30.0, 60.0),
                zh ? QStringLiteral("ms  (方差 %1)").arg(stats.rttVarianceMs)
                   : QStringLiteral("ms  (±%1)").arg(stats.rttVarianceMs)
            });
        }
        else {
            rows.push_back({
                colGreen,
                zh ? QStringLiteral("网络延迟") : QStringLiteral("NET LAT"),
                QStringLiteral("N/A"),
                colDetail,
                QString()
            });
        }
    }

    if (stats.hasRenderStats && config.showDecodeTime) {
        rows.push_back({
            colYellow,
            zh ? QStringLiteral("解码耗时") : QStringLiteral("DEC TIME"),
            QStringLiteral("%1").arg(stats.decodeTimeMs, 0, 'f', 2),
            latencyColor(stats.decodeTimeMs, 8.0, 16.0),
            QStringLiteral("ms")
        });
    }

    if (stats.hasRenderStats && config.showQueueDelay) {
        rows.push_back({
            colYellow,
            zh ? QStringLiteral("队列延迟") : QStringLiteral("QUEUE"),
            QStringLiteral("%1").arg(stats.queueDelayMs, 0, 'f', 2),
            latencyColor(stats.queueDelayMs, 8.0, 16.0),
            QStringLiteral("ms")
        });
    }

    if (stats.hasRenderStats && config.showRenderTime) {
        rows.push_back({
            colYellow,
            zh ? QStringLiteral("渲染耗时") : QStringLiteral("REN TIME"),
            QStringLiteral("%1").arg(stats.renderTimeMs, 0, 'f', 2),
            latencyColor(stats.renderTimeMs, 10.0, 20.0),
            QStringLiteral("ms")
        });
    }

    if (rows.isEmpty()) {
        return nullptr;
    }

    // System fonts with CJK fallback (zero bundled font bloat)
    const QStringList labelFamilies = {
        QStringLiteral("PingFang SC"),
        QStringLiteral("Hiragino Sans GB"),
        QStringLiteral("SF Pro Text"),
        QStringLiteral("Helvetica Neue")
    };
    const QStringList monoFamilies = {
        QStringLiteral("SF Mono"),
        QStringLiteral("Menlo"),
        QStringLiteral("PingFang SC"),
        QStringLiteral("Hiragino Sans GB")
    };

    const QFont headerFont = makeHudFont(labelFamilies, 14, QFont::Bold);
    const QFont badgeFont = makeHudFont(labelFamilies, 12, QFont::DemiBold);
    const QFont labelFont = makeHudFont(labelFamilies, 16, QFont::Bold);
    const QFont valueFont = makeHudFont(monoFamilies, 16, QFont::Bold);
    const QFont detailFont = makeHudFont(monoFamilies, 14, QFont::Normal);

    const QFontMetricsF headerFm(headerFont);
    const QFontMetricsF badgeFm(badgeFont);
    const QFontMetricsF labelFm(labelFont);
    const QFontMetricsF valueFm(valueFont);
    const QFontMetricsF detailFm(detailFont);

    const QString headerTitle = QStringLiteral("MOONLIGHT");
    const QString headerBadge = zh ? QStringLiteral("性能监控") : QStringLiteral("OSD MONITOR");

    qreal maxLabelW = 0.0;
    qreal maxValueW = 0.0;
    qreal maxDetailW = 0.0;
    for (const HudRow& r : rows) {
        maxLabelW = qMax(maxLabelW, labelFm.horizontalAdvance(r.label));
        maxValueW = qMax(maxValueW, valueFm.horizontalAdvance(r.value));
        if (!r.detail.isEmpty()) {
            maxDetailW = qMax(maxDetailW, detailFm.horizontalAdvance(r.detail));
        }
    }

    const int outerMargin = 14;
    const int accentBarW = 4;
    const int padLeft = 14;
    const int padRight = 16;
    const int padTop = 10;
    const int padBottom = 10;
    const int colGap1 = 16;
    const int colGap2 = maxDetailW > 0.0 ? 8 : 0;
    const int headerH = 22;
    const int dividerGap = 8;
    const int rowH = 24;

    const qreal headerMinW = headerFm.horizontalAdvance(headerTitle) + 12 + badgeFm.horizontalAdvance(headerBadge);
    const qreal bodyW = maxLabelW + colGap1 + maxValueW + colGap2 + maxDetailW;
    const int cardW = accentBarW + padLeft + qCeil(qMax(headerMinW, bodyW)) + padRight;
    const int cardH = padTop + headerH + dividerGap + rows.size() * rowH + padBottom;

    const int imgW = cardW + outerMargin * 2;
    const int imgH = cardH + outerMargin * 2;

    // Straight (non-premultiplied) ARGB32 matches Metal's SourceAlpha blend mode
    // and SDL_PIXELFORMAT_ARGB8888 byte order on little-endian macOS.
    QImage img(imgW, imgH, QImage::Format_ARGB32);
    img.fill(Qt::transparent);

    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);

    const QRectF cardRect(outerMargin, outerMargin, cardW, cardH);

    // Clip rounded card background
    QPainterPath cardPath;
    cardPath.addRoundedRect(cardRect, 7.0, 7.0);
    p.save();
    p.setClipPath(cardPath);

    // Classic MSI Afterburner / RTSS dark translucent backdrop
    p.fillRect(cardRect, QColor(12, 15, 22, 198));

    // Left vertical orange accent stripe
    p.fillRect(QRectF(cardRect.left(), cardRect.top(), accentBarW, cardRect.height()),
               QColor(255, 140, 0, 240));

    // Subtle top highlight sheen
    p.fillRect(QRectF(cardRect.left() + accentBarW, cardRect.top(), cardRect.width() - accentBarW, 1.0),
               QColor(255, 255, 255, 36));
    p.restore();

    // Thin outer border
    p.setPen(QPen(QColor(255, 255, 255, 42), 1.0));
    p.setBrush(Qt::NoBrush);
    p.drawPath(cardPath);

    const qreal contentX = cardRect.left() + accentBarW + padLeft;
    const qreal contentRight = cardRect.right() - padRight;

    // Header bar
    const qreal headerBaselineY = cardRect.top() + padTop + headerH - 5;
    p.setFont(headerFont);
    p.setPen(QColor(255, 153, 0));
    p.drawText(QPointF(contentX, headerBaselineY), headerTitle);

    p.setFont(badgeFont);
    p.setPen(QColor(175, 190, 208));
    const qreal badgeW = badgeFm.horizontalAdvance(headerBadge);
    p.drawText(QPointF(contentRight - badgeW, headerBaselineY), headerBadge);

    // Divider line
    const qreal divY = cardRect.top() + padTop + headerH + 2;
    p.setPen(QPen(QColor(255, 140, 0, 110), 1.0));
    p.drawLine(QPointF(contentX, divY), QPointF(contentRight, divY));

    // Rows
    const qreal valueX = contentX + maxLabelW + colGap1;
    const qreal detailX = valueX + maxValueW + colGap2;

    qreal y = cardRect.top() + padTop + headerH + dividerGap;
    for (int i = 0; i < rows.size(); ++i) {
        const HudRow& r = rows[i];
        const qreal baselineY = y + rowH - 5;

        // Faint alternating row tint for easy horizontal scanning
        if (i % 2 == 1) {
            p.fillRect(QRectF(cardRect.left() + accentBarW + 1, y, cardW - accentBarW - 2, rowH),
                       QColor(255, 255, 255, 10));
        }

        // Category label (with 1px shadow)
        p.setFont(labelFont);
        p.setPen(QColor(0, 0, 0, 180));
        p.drawText(QPointF(contentX + 1, baselineY + 1), r.label);
        p.setPen(r.labelColor);
        p.drawText(QPointF(contentX, baselineY), r.label);

        // Numeric value (right-aligned within value column for crisp alignment)
        p.setFont(valueFont);
        const qreal vw = valueFm.horizontalAdvance(r.value);
        const qreal vDrawX = valueX + (maxValueW - vw);
        p.setPen(QColor(0, 0, 0, 190));
        p.drawText(QPointF(vDrawX + 1, baselineY + 1), r.value);
        p.setPen(r.valueColor);
        p.drawText(QPointF(vDrawX, baselineY), r.value);

        // Detail / Unit
        if (!r.detail.isEmpty()) {
            p.setFont(detailFont);
            p.setPen(QColor(0, 0, 0, 170));
            p.drawText(QPointF(detailX + 1, baselineY + 1), r.detail);
            p.setPen(colDetail);
            p.drawText(QPointF(detailX, baselineY), r.detail);
        }

        y += rowH;
    }

    p.end();

    SDL_Surface* surface = SDL_CreateRGBSurfaceWithFormat(0, img.width(), img.height(), 32, SDL_PIXELFORMAT_ARGB8888);
    if (surface == nullptr) {
        return nullptr;
    }

    const int copyBytes = qMin(static_cast<int>(img.bytesPerLine()), surface->pitch);
    uint8_t* dst = static_cast<uint8_t*>(surface->pixels);
    for (int row = 0; row < img.height(); ++row) {
        memcpy(dst + row * surface->pitch, img.constScanLine(row), copyBytes);
    }

    return surface;
}

SDL_Surface* OverlayManager::RenderTextOutlinedWrapped(TTF_Font* font, const char* text, SDL_Color textColor, SDL_Color outlineColor, int outlineWidth, int wrapWidth) {
    if (text == nullptr || text[0] == '\0') {
        return nullptr;
    }

    int oldOutline = TTF_GetFontOutline(font);
    TTF_SetFontOutline(font, outlineWidth);

    for (const QString& line : QString(text).split('\n')) {
        int extent, count;
        if (TTF_MeasureUTF8(font, line.toUtf8(), wrapWidth, &extent, &count) == 0 && count < line.size()) {
            TTF_SetFontOutline(font, oldOutline);
            return TTF_RenderUTF8_Blended_Wrapped(font, text, textColor, wrapWidth);
        }
    }

    auto outlineSurface = TTF_RenderUTF8_Blended_Wrapped(font, text, outlineColor, wrapWidth);
    TTF_SetFontOutline(font, 0);
    auto textSurface = TTF_RenderUTF8_Blended_Wrapped(font, text, textColor, wrapWidth);
    TTF_SetFontOutline(font, oldOutline);

    if (outlineSurface == nullptr || textSurface == nullptr) {
        SDL_FreeSurface(outlineSurface);
        SDL_FreeSurface(textSurface);
        return nullptr;
    }

    SDL_Rect dst = { outlineWidth, outlineWidth, textSurface->w, textSurface->h };
    SDL_BlitSurface(textSurface, nullptr, outlineSurface, &dst);

    SDL_FreeSurface(textSurface);
    return outlineSurface;
}
