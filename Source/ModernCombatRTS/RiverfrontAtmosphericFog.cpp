#include "RiverfrontAtmosphericFog.h"
#include "RiverfrontEnvironment.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "SceneView.h"

float FRiverfrontAtmosphericFogConfig::GetEffectiveDensityPerCm() const
{
    if (FogDensity > 1e-7f)
    {
        return FogDensity;
    }
    const float SpanCm = FMath::Max(100.0f, GetFogEndCm() - GetFogStartCm());
    // Default natural atmospheric density curve calibrated so fog reaches ~96-98%
    // organically across [FogStart, FogEnd] before the final smooth horizon lock to 100%.
    if (FalloffModel == ERiverfrontFogFalloff::Exponential)
    {
        return 3.2f / SpanCm;
    }
    // Exponential Squared: exp(-(2.15)^2) ~= 0.01 (99% opaque at FogEnd)
    return 2.15f / SpanCm;
}

float FRiverfrontAtmosphericFogConfig::EvaluateFogAlpha(float DistanceCm) const
{
    if (!bEnabled)
    {
        return 0.0f;
    }
    const float StartCm = GetFogStartCm();
    const float EndCm = GetFogEndCm();
    if (DistanceCm <= StartCm)
    {
        return 0.0f;
    }
    if (DistanceCm >= EndCm)
    {
        return 1.0f;
    }

    const float SpanCm = FMath::Max(1.0f, EndCm - StartCm);
    const float D = DistanceCm - StartCm;
    if (FalloffModel == ERiverfrontFogFalloff::Linear)
    {
        return FMath::Clamp(D / SpanCm, 0.0f, 1.0f);
    }

    const float K = FMath::Max(GetEffectiveDensityPerCm(), 1e-6f);
    if (FalloffModel == ERiverfrontFogFalloff::Exponential)
    {
        const float Raw = 1.0f - FMath::Exp(-D * K);
        const float MaxVal = FMath::Max(1.0f - FMath::Exp(-SpanCm * K), 1e-4f);
        return FMath::Clamp(Raw / MaxVal, 0.0f, 1.0f);
    }

    // Exponential Squared
    const float X = D * K;
    const float XMax = SpanCm * K;
    const float Raw = 1.0f - FMath::Exp(-(X * X));
    const float MaxVal = FMath::Max(1.0f - FMath::Exp(-(XMax * XMax)), 1e-4f);
    return FMath::Clamp(Raw / MaxVal, 0.0f, 1.0f);
}

const TCHAR* FRiverfrontAtmosphericFogConfig::GetFalloffLabel() const
{
    switch (FalloffModel)
    {
    case ERiverfrontFogFalloff::Linear: return TEXT("Linear");
    case ERiverfrontFogFalloff::Exponential: return TEXT("Exponential");
    default: return TEXT("ExponentialSquared");
    }
}

FRiverfrontAtmosphericFogConfig FRiverfrontAtmosphericFogConfig::ForBiome(ERiverfrontMapKind MapKind, double SandboxSizeMetres)
{
    FRiverfrontAtmosphericFogConfig Cfg;
    Cfg.bEnabled = true;
    Cfg.FalloffModel = ERiverfrontFogFalloff::ExponentialSquared;
    Cfg.FarClipMarginMetres = 6.0f;
    Cfg.SkyHorizonHeight = 0.24f;
    Cfg.ShadowCullFogAlpha = 0.42f;
    Cfg.Lod1FogAlpha = 0.30f;
    Cfg.Lod2FogAlpha = 0.65f;

    if (MapKind == ERiverfrontMapKind::AfghanVillage)
    {
        // Warm sunlit Afghan valley dust/haze matching afternoon SkyAtmosphere horizon
        Cfg.FogStartMetres = 95.0f;
        Cfg.FogEndMetres = 225.0f;
        Cfg.FogDensity = 0.0f; // Auto-calibrated for smooth Exp2 saturation at FogEnd
        Cfg.FogColor = FLinearColor(0.76f, 0.72f, 0.64f, 1.0f);
        Cfg.SkyHorizonHeight = 0.25f;
    }
    else if (MapKind == ERiverfrontMapKind::Sandbox)
    {
        // Scale fog horizon cleanly with Sandbox size so small arenas stay crisp
        // and large 520x520 m CAS valleys get wide sightlines while hiding the map rim.
        const float HalfSpan = static_cast<float>(FMath::Clamp(SandboxSizeMetres, 40.0, 320.0));
        Cfg.FogStartMetres = FMath::Clamp(HalfSpan * 0.56f, 70.0f, 155.0f);
        Cfg.FogEndMetres = FMath::Clamp(HalfSpan * 1.24f, 175.0f, 325.0f);
        Cfg.FogDensity = 0.0f;
        Cfg.FogColor = FLinearColor(0.56f, 0.65f, 0.74f, 1.0f);
        Cfg.SkyHorizonHeight = 0.22f;
    }
    else if (MapKind == ERiverfrontMapKind::NaturalValley)
    {
        // Large-scale 1008x1008 m mountain-ringed valley: crisp eroded ridges framing horizon
        Cfg.FogStartMetres = 340.0f;
        Cfg.FogEndMetres = 780.0f;
        Cfg.FogDensity = 0.0f;
        Cfg.FogColor = FLinearColor(0.64f, 0.72f, 0.82f, 1.0f);
        Cfg.SkyHorizonHeight = 0.16f;
    }
    else
    {
        // Riverfront temperate valley mist
        Cfg.FogStartMetres = 92.0f;
        Cfg.FogEndMetres = 215.0f;
        Cfg.FogDensity = 0.0f;
        Cfg.FogColor = FLinearColor(0.54f, 0.64f, 0.73f, 1.0f);
        Cfg.SkyHorizonHeight = 0.24f;
    }

    Cfg.ApplyCommandLineOverrides();
    return Cfg;
}

void FRiverfrontAtmosphericFogConfig::ApplyCommandLineOverrides()
{
    const TCHAR* Cmd = FCommandLine::Get();
    if (FParse::Param(Cmd, TEXT("NoDistanceFog")))
    {
        bEnabled = false;
    }
    FString ModeStr;
    if (FParse::Value(Cmd, TEXT("FogMode="), ModeStr))
    {
        if (ModeStr.Equals(TEXT("Linear"), ESearchCase::IgnoreCase))
        {
            FalloffModel = ERiverfrontFogFalloff::Linear;
        }
        else if (ModeStr.Equals(TEXT("Exp"), ESearchCase::IgnoreCase)
            || ModeStr.Equals(TEXT("Exponential"), ESearchCase::IgnoreCase))
        {
            FalloffModel = ERiverfrontFogFalloff::Exponential;
        }
        else if (ModeStr.Equals(TEXT("Exp2"), ESearchCase::IgnoreCase)
            || ModeStr.Equals(TEXT("ExponentialSquared"), ESearchCase::IgnoreCase))
        {
            FalloffModel = ERiverfrontFogFalloff::ExponentialSquared;
        }
    }
    float Val = 0.0f;
    if (FParse::Value(Cmd, TEXT("FogStart="), Val) && Val >= 5.0f)
    {
        FogStartMetres = Val;
    }
    if (FParse::Value(Cmd, TEXT("FogEnd="), Val) && Val >= 15.0f)
    {
        FogEndMetres = FMath::Max(FogStartMetres + 10.0f, Val);
    }
    if (FParse::Value(Cmd, TEXT("FogDensity="), Val) && Val > 0.0f)
    {
        FogDensity = Val;
    }
    if (FParse::Value(Cmd, TEXT("FarClipMargin="), Val) && Val >= 1.0f)
    {
        FarClipMarginMetres = Val;
    }
}

FRiverfrontFogViewExtension::FRiverfrontFogViewExtension(const FAutoRegister& AutoRegister, UWorld* InWorld)
    : FWorldSceneViewExtension(AutoRegister, InWorld)
{
}

void FRiverfrontFogViewExtension::SetFarClipConfig(bool bInEnabled, float InFarClipCm)
{
    bEnabled = bInEnabled;
    FarClipCm = FMath::Max(1500.0f, InFarClipCm);
}

bool FRiverfrontFogViewExtension::IsActiveThisFrame_Internal(const FSceneViewExtensionContext& Context) const
{
    if (!bEnabled || FarClipCm <= 1000.0f)
    {
        return false;
    }
    return FWorldSceneViewExtension::IsActiveThisFrame_Internal(Context);
}

void FRiverfrontFogViewExtension::SetupViewProjectionMatrix(FSceneViewProjectionData& InOutProjectionData)
{
    if (!IsFarClipActive())
    {
        return;
    }

    // Modify UE's infinite reversed-Z perspective projection matrix into a finite reversed-Z
    // perspective matrix whose far clipping plane sits cleanly at FarClipCm (= FogEnd + Margin).
    // Triangles beyond FarClipCm produce Z_ndc < 0 and are discarded by GPU hardware clipping before rasterization!
    FMatrix& M = InOutProjectionData.ProjectionMatrix;
    const bool bIsPerspective = (FMath::Abs(M.M[2][3] - 1.0) < 1e-3) && (M.M[3][2] > 0.0);
    if (!bIsPerspective)
    {
        return;
    }

    const double MinZ = FMath::Max(1.0, static_cast<double>(M.M[3][2]));
    const double MaxZ = FMath::Max(MinZ + 500.0, static_cast<double>(FarClipCm));
    M.M[2][2] = MinZ / (MinZ - MaxZ);
    M.M[3][2] = (-MaxZ * MinZ) / (MinZ - MaxZ);
}

void FRiverfrontFogViewExtension::SetupView(FSceneViewFamily& InViewFamily, FSceneView& InView)
{
    if (!IsFarClipActive())
    {
        return;
    }

    // Only apply far-plane frustum culling to the main perspective game camera view;
    // leave SkyLight real-time reflection captures, planar reflections, and scene captures untouched!
    if (InView.bIsSceneCapture || InView.bIsReflectionCapture || InView.bIsPlanarReflection || !InView.IsPerspectiveProjection())
    {
        return;
    }

    // Synchronize UE's 6-plane ViewFrustum far plane with FarClipCm so CPU/GPU frustum culling
    // skips draw calls for primitives whose bounds lie beyond the fog horizon.
    InView.SceneViewInitOptions.OverrideFarClippingPlaneDistance = FarClipCm;
    InView.UpdateProjectionMatrix(InView.ProjectionMatrixUnadjustedForRHI);
}
