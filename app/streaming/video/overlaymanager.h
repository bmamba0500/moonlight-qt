#pragma once

#include <QByteArray>
#include <QMutex>
#include <QReadWriteLock>
#include <QString>

#include "SDL_compat.h"
#include <SDL_ttf.h>

namespace Overlay {

enum OverlayType {
    OverlayDebug,
    OverlayStatusUpdate,
    OverlayMax
};

struct PerfStatsConfig {
    bool chinese = true;
    bool showVideoStream = true;
    bool showBitrate = true;
    bool showIncomingFps = true;
    bool showDecodingFps = true;
    bool showRenderingFps = true;
    bool showHostLatency = true;
    bool showNetDropped = true;
    bool showJitterDropped = true;
    bool showNetworkLatency = true;
    bool showDecodeTime = true;
    bool showQueueDelay = true;
    bool showRenderTime = true;
};

struct PerfStatsData {
    bool hasStreamInfo = false;
    int width = 0;
    int height = 0;
    double totalFps = 0.0;
    QString codec;

    bool hasBitrate = false;
    double avgMbps = 0.0;
    double peakMbps = 0.0;
    unsigned int bwWindowSec = 0;

    bool hasFpsStats = false;
    double receivedFps = 0.0;
    double decodedFps = 0.0;
    double renderedFps = 0.0;

    bool hasHostLatency = false;
    float minHostLatMs = 0.0f;
    float maxHostLatMs = 0.0f;
    float avgHostLatMs = 0.0f;

    bool hasRenderStats = false;
    float netDropPct = 0.0f;
    float jitterDropPct = 0.0f;
    bool hasRtt = false;
    unsigned int rttMs = 0;
    unsigned int rttVarianceMs = 0;
    double decodeTimeMs = 0.0;
    double queueDelayMs = 0.0;
    double renderTimeMs = 0.0;
};

class IOverlayRenderer
{
public:
    virtual ~IOverlayRenderer() = default;

    virtual void notifyOverlayUpdated(OverlayType type) = 0;
};

class OverlayManager
{
public:
    OverlayManager();
    ~OverlayManager();

    bool isOverlayEnabled(OverlayType type);
    char* getOverlayText(OverlayType type);
    void updateOverlayText(OverlayType type, const char* text);
    int getOverlayMaxTextLength();
    void setOverlayTextUpdated(OverlayType type);
    void setOverlayState(OverlayType type, bool enabled);
    SDL_Color getOverlayColor(OverlayType type);
    int getOverlayFontSize(OverlayType type);
    SDL_Surface* getUpdatedOverlaySurface(OverlayType type);

    void setPerfStatsConfig(const PerfStatsConfig& config);
    void updatePerfStats(const PerfStatsData& stats);

    void setOverlayRenderer(IOverlayRenderer* renderer);

private:
    void notifyOverlayUpdated(OverlayType type);
    SDL_Surface* RenderTextOutlinedWrapped(TTF_Font* font, const char* text, SDL_Color textColor, SDL_Color outlineColor, int outlineWidth, int wrapWidth);
    SDL_Surface* RenderPerfOverlayMsiStyle(const PerfStatsData& stats, const PerfStatsConfig& config);

    struct {
        bool enabled;
        int fontSize;
        SDL_Color color;
        char text[1024];

        TTF_Font* font;
        SDL_Surface* surface;
    } m_Overlays[OverlayMax];
    IOverlayRenderer* m_Renderer;
    QByteArray m_FontData;
    QReadWriteLock m_OverlayRendererLock;

    QMutex m_PerfStatsLock;
    PerfStatsConfig m_PerfStatsConfig;
    PerfStatsData m_LastPerfStats;
    bool m_HasPerfStats;
};

}
