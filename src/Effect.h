// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "effect/effect.h"
#include "geometry/HarmonicLUT.h"
#include <QFutureWatcher>
#include <array>
#include <optional>

#include <map>
#include <memory>

namespace KWin
{

class GLTexture;
class GLFramebuffer;
class GLShader;

class CrtEffect : public Effect
{
    Q_OBJECT

public:
    CrtEffect();
    ~CrtEffect() override;

    void reconfigure(ReconfigureFlags flags) override;
    void prePaintScreen(ScreenPrePaintData &data) override;
    void paintScreen(const RenderTarget &renderTarget, const RenderViewport &viewport,
                     int mask, const Region &deviceRegion, LogicalOutput *screen) override;

    bool isActive() const override;
    bool blocksDirectScanout() const override;
    int requestedEffectChainPosition() const override { return 0; }

    static bool supported();

private:
    struct OutputState
    {
        std::unique_ptr<GLTexture> texture;
        std::unique_ptr<GLFramebuffer> framebuffer;
    };

    void slotScreenRemoved(LogicalOutput *screen);
    void requestNativeGeometry();
    void startNativeGeometry();

    std::map<LogicalOutput *, OutputState> m_states;
    QFutureWatcher<CrtGeometry::LUT> m_nativeWatcher;
    std::array<double, 13> m_nativeSettings{};
    std::array<double, 13> m_workerSettings{};
    bool m_nativeHasSettings = false;
    double m_nativeOutputAspect = 0.0;
    LogicalOutput *m_nativeOutput = nullptr;
    std::optional<CrtGeometry::LUT> m_pendingNativeLut;

    std::unique_ptr<GLTexture> m_harmonicLut;
    bool m_harmonicLutAttempted = false;
    std::unique_ptr<GLShader> m_shader;
    bool m_valid = false;

    int m_locMvp = -1;
    int m_locResolution = -1;
    int m_locTexture = -1;
    int m_locHarmonicLut = -1;
    int m_locUseHarmonicLut = -1;
    int m_locUseHarmonicSdf = -1;
    int m_locPassthrough = -1;
    int m_locBrightness = -1;
    int m_locContrast = -1;
    int m_locGamma = -1;
    int m_locMaskType = -1;
    int m_locMaskStrength = -1;
    int m_locMaskSize = -1;
    int m_locColorScheme = -1;
    int m_locScanlineStrength = -1;
    int m_locScanlineSize = -1;
    int m_locScanlineBeam = -1;
    int m_locGlow = -1;
    int m_locGlowRadius = -1;
    int m_locSaturation = -1;
    int m_locRotationDegrees = -1;
    int m_locRotationCenter = -1;
    int m_locHorizontalPosition = -1;
    int m_locVerticalPosition = -1;
    int m_locHorizontalSize = -1;
    int m_locVerticalSize = -1;
    int m_locTopCurvature = -1;
    int m_locBottomCurvature = -1;
    int m_locLeftCurvature = -1;
    int m_locRightCurvature = -1;
    int m_locTopLeftRadius = -1;
    int m_locTopRightRadius = -1;
    int m_locBottomLeftRadius = -1;
    int m_locBottomRightRadius = -1;
    int m_locVignette = -1;
};

}
