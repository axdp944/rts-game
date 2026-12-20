#pragma once

#include "CoreMinimal.h"
#include "SceneViewExtension.h"

enum class ERiverfrontMapKind : uint8;

enum class ERiverfrontFogFalloff : uint8
{
    Linear = 0,
    Exponential = 1,
    ExponentialSquared = 2,
};

struct FRiverfrontAtmosphericFogConfig
{
    bool bEnabled = true;
    ERiverfrontFogFalloff FalloffModel = ERiverfrontFogFalloff::ExponentialSquared;
    float FogStartMetres = 95.0f;
    float FogEndMetres = 225.0f;
    // Density in 1/cm for Exponential / ExponentialSquared falloff.
    // If <= 0, auto-calibrated so the exponential curve smoothly saturates toward FogEnd.
    float FogDensity = 0.0f;
    // Safety margin beyond 100% fog opacity where the camera far clipping plane sits.
    float FarClipMarginMetres = 6.0f;
    // Linear HDR horizon fog color matched to biome SkyAtmosphere.
    FLinearColor FogColor = FLinearColor(0.56f, 0.66f, 0.76f, 1.0f);
    // Normalized ray elevation (0..1) over which the skybox blends seamlessly into FogColor.
    float SkyHorizonHeight = 0.24f;
    // Fog opacity thresholds inside [FogStart, FogEnd] for progressive LOD & shadow culling.
    float ShadowCullFogAlpha = 0.42f;
    float Lod1FogAlpha = 0.30f;
    float Lod2FogAlpha = 0.65f;

    float GetFogStartCm() const { return FMath::Max(100.0f, FogStartMetres * 100.0f); }
    float GetFogEndCm() const { return FMath::Max(GetFogStartCm() + 500.0f, FogEndMetres * 100.0f); }
    float GetFarClipCm() const { return GetFogEndCm() + FMath::Max(100.0f, FarClipMarginMetres * 100.0f); }
    float GetEffectiveDensityPerCm() const;
    float EvaluateFogAlpha(float DistanceCm) const;
    const TCHAR* GetFalloffLabel() const;

    static FRiverfrontAtmosphericFogConfig ForBiome(ERiverfrontMapKind MapKind, double SandboxSizeMetres = 80.0);
    void ApplyCommandLineOverrides();
};

struct FRiverfrontDistanceCullStats
{
    int32 TotalUnits = 0;
    int32 VisibleUnits = 0;
    int32 DistanceCulledUnits = 0;
    int32 ShadowsDisabledUnits = 0;
    int32 AnimLod1Units = 0;
    int32 AnimLod2Units = 0;
    int32 HismBatchesSynced = 0;
    float FogStartMetres = 0.0f;
    float FogEndMetres = 0.0f;
    float FarClipMetres = 0.0f;
    ERiverfrontFogFalloff FalloffModel = ERiverfrontFogFalloff::ExponentialSquared;
    bool bEnabled = false;
};

/**
 * Synchronizes the perspective camera's hardware far clipping plane AND UE's 6-plane
 * view-frustum culling bounds with the atmospheric fog horizon (farClip = fogEnd + margin).
 */
class FRiverfrontFogViewExtension final : public FWorldSceneViewExtension
{
public:
    FRiverfrontFogViewExtension(const FAutoRegister& AutoRegister, UWorld* InWorld);

    void SetFarClipConfig(bool bInEnabled, float InFarClipCm);
    float GetActiveFarClipCm() const { return FarClipCm; }
    bool IsFarClipActive() const { return bEnabled && FarClipCm > 1000.0f; }

    // ISceneViewExtension interface
    virtual void SetupViewFamily(FSceneViewFamily& InViewFamily) override {}
    virtual void SetupView(FSceneViewFamily& InViewFamily, FSceneView& InView) override;
    virtual void SetupViewProjectionMatrix(FSceneViewProjectionData& InOutProjectionData) override;
    virtual void BeginRenderViewFamily(FSceneViewFamily& InViewFamily) override {}
    virtual bool IsActiveThisFrame_Internal(const FSceneViewExtensionContext& Context) const override;

private:
    bool bEnabled = true;
    float FarClipCm = 23100.0f;
};
