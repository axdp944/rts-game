#include "RiverfrontGame.h"

#include "Common/UdpSocketBuilder.h"
#include "Engine/World.h"
#include "Interfaces/IPv4/IPv4Address.h"
#include "Interfaces/IPv4/IPv4Endpoint.h"
#include "RiverfrontEnvironment.h"
#include "RiverfrontUnit.h"
#include "Sockets.h"
#include "SocketSubsystem.h"

namespace
{
FString EscapeJson(const FString& In)
{
    FString Out;
    Out.Reserve(In.Len() + 8);
    for (TCHAR Ch : In)
    {
        if (Ch == TEXT('\\')) Out += TEXT("\\\\");
        else if (Ch == TEXT('"')) Out += TEXT("\\\"");
        else if (Ch == TEXT('\n') || Ch == TEXT('\r')) Out += TEXT(" ");
        else if (Ch >= 32) Out.AppendChar(Ch);
    }
    return Out;
}

const TCHAR* UnitTypeTag(ERiverfrontUnitType Type)
{
    switch (Type)
    {
    case ERiverfrontUnitType::Infantry:   return TEXT("infantry");
    case ERiverfrontUnitType::SniperTeam: return TEXT("sniper");
    case ERiverfrontUnitType::Armor:      return TEXT("armor");
    case ERiverfrontUnitType::Humvee:     return TEXT("humvee");
    case ERiverfrontUnitType::Mortar:     return TEXT("mortar");
    case ERiverfrontUnitType::BlackHawk:  return TEXT("blackhawk");
    case ERiverfrontUnitType::Apache:     return TEXT("apache");
    case ERiverfrontUnitType::DShK:       return TEXT("dshk");
    case ERiverfrontUnitType::Technical:  return TEXT("technical");
    default:                              return TEXT("unit");
    }
}

const TCHAR* MortarStateTag(EMortarDeployState State)
{
    switch (State)
    {
    case EMortarDeployState::Deployed:    return TEXT("deployed");
    case EMortarDeployState::Packed:      return TEXT("packed");
    case EMortarDeployState::Deploying:   return TEXT("deploying");
    case EMortarDeployState::Undeploying: return TEXT("undeploying");
    default:                              return TEXT("");
    }
}

bool MatchUnitCallsign(const ARiverfrontUnit& Unit, const FString& QueryUpper)
{
    const FString CallUpper = Unit.GetCallsign().ToUpper();
    if (CallUpper == QueryUpper || CallUpper.StartsWith(QueryUpper + TEXT(" ")) || CallUpper.StartsWith(QueryUpper))
    {
        return true;
    }
    // Strip spaces/hyphens so "ALPHA1" matches "ALPHA 1"
    const FString CompactCall = CallUpper.Replace(TEXT(" "), TEXT("")).Replace(TEXT("-"), TEXT(""));
    const FString CompactQuery = QueryUpper.Replace(TEXT(" "), TEXT("")).Replace(TEXT("-"), TEXT(""));
    if (CompactCall == CompactQuery || CompactCall.StartsWith(CompactQuery))
    {
        return true;
    }
    if ((QueryUpper.Contains(TEXT("SNIPER")) || QueryUpper.Contains(TEXT("MARKSMAN"))) && Unit.IsSniperTeam())
    {
        return true;
    }
    if ((QueryUpper.Contains(TEXT("MORTAR")) || QueryUpper.Contains(TEXT("STEEL RAIN"))) && Unit.IsMortar())
    {
        return true;
    }
    if ((QueryUpper.Contains(TEXT("HUMVEE")) || QueryUpper.Contains(TEXT("JACKAL"))) && Unit.IsHumvee())
    {
        return true;
    }
    if ((QueryUpper.Contains(TEXT("BLACKHAWK")) || QueryUpper.Contains(TEXT("CHALK")) || QueryUpper.Contains(TEXT("CHOPPER")))
        && Unit.IsBlackHawk())
    {
        return true;
    }
    if ((QueryUpper.Contains(TEXT("ARMOR")) || QueryUpper.Contains(TEXT("TANK")) || QueryUpper.Contains(TEXT("ROVER")))
        && Unit.IsVehicle() && !Unit.IsHumvee() && !Unit.IsAircraft() && !Unit.IsTechnical())
    {
        return true;
    }
    return false;
}

TOptional<ERiverfrontAttackPosture> ParsePostureToken(const FString& Name)
{
    const FString Lower = Name.TrimStartAndEnd().ToLower();
    if (Lower == TEXT("defensive") || Lower == TEXT("defense") || Lower == TEXT("hold")) return ERiverfrontAttackPosture::Defensive;
    if (Lower == TEXT("tactical") || Lower == TEXT("advance")) return ERiverfrontAttackPosture::Tactical;
    if (Lower == TEXT("aggressive") || Lower == TEXT("assault")) return ERiverfrontAttackPosture::Aggressive;
    if (Lower == TEXT("stealth") || Lower == TEXT("sneak") || Lower == TEXT("recon")) return ERiverfrontAttackPosture::Stealth;
    return {};
}

struct FRiverfrontGridSpotResult
{
    FVector2D Position = FVector2D::ZeroVector;
    FVector2D FacingDir = FVector2D(1.0, 0.0);
    FString ReasonLabel;
    bool bMatchedFeature = false;
    bool bUseCoverMove = false;
    bool bSoftCover = false;
};

bool CoverMatchesFeature(ERiverfrontCoverType Type, ERiverfrontGridFeature Feature)
{
    switch (Feature)
    {
    case ERiverfrontGridFeature::Treeline:
        return Type == ERiverfrontCoverType::TreeTrunk || Type == ERiverfrontCoverType::FallenTrunk;
    case ERiverfrontGridFeature::House:
        return Type == ERiverfrontCoverType::AfghanHouse;
    case ERiverfrontGridFeature::Wall:
        return Type == ERiverfrontCoverType::JerseyWall || Type == ERiverfrontCoverType::SandbagEmplacement
            || Type == ERiverfrontCoverType::HescoBastion;
    case ERiverfrontGridFeature::Rock:
        return Type == ERiverfrontCoverType::NaturalBoulder || Type == ERiverfrontCoverType::RubblePile;
    case ERiverfrontGridFeature::Foxhole:
        return Type == ERiverfrontCoverType::Foxhole;
    case ERiverfrontGridFeature::Cover:
        return true;
    default:
        return false;
    }
}

bool ConcealmentMatchesFeature(ERiverfrontConcealmentType Type, ERiverfrontGridFeature Feature)
{
    switch (Feature)
    {
    case ERiverfrontGridFeature::Treeline:
        return Type == ERiverfrontConcealmentType::WoodlandCopse;
    case ERiverfrontGridFeature::Brush:
        return Type == ERiverfrontConcealmentType::DenseBrush || Type == ERiverfrontConcealmentType::TallGrass
            || Type == ERiverfrontConcealmentType::Cornfield || Type == ERiverfrontConcealmentType::WoodlandCopse;
    default:
        return false;
    }
}

bool FindShieldedCoverStand(const ARiverfrontEnvironment& Env, const FBox2D& Bounds, const FBox2D& SquareSearch,
    FVector2D ThreatDir, float Clearance, FVector2D& OutPos)
{
    const FVector2D Center = Bounds.GetCenter();
    const FVector2D Half = Bounds.GetExtent();
    const FVector2D Back = -ThreatDir.GetSafeNormal();
    const FVector2D Side(-Back.Y, Back.X);
    const double Pad = Clearance + 0.65;
    const FVector2D Dirs[4] = { Back, Side, -Side, -Back };
    for (const FVector2D& Dir : Dirs)
    {
        const double Reach = FMath::Abs(Dir.X) * Half.X + FMath::Abs(Dir.Y) * Half.Y + Pad;
        const FVector2D Candidate = Center + Dir * Reach;
        if (SquareSearch.IsInsideOrOn(Candidate) && Env.CanMoveTo(Candidate, Clearance))
        {
            OutPos = Candidate;
            return true;
        }
    }
    return false;
}

FRiverfrontGridSpotResult ResolveTacticalPointInGridSquare(const ARiverfrontEnvironment& Env,
    const FBox2D& SquareBounds, ERiverfrontGridFeature WantedFeature, FVector2D UnitPos,
    FVector2D ThreatDir, float Clearance, bool bPreferConcealment, bool bIsInfantry)
{
    FRiverfrontGridSpotResult Best;
    Best.Position = SquareBounds.GetCenter();
    Best.FacingDir = ThreatDir.IsNearlyZero() ? FVector2D(1.0, 0.0) : ThreatDir.GetSafeNormal();
    Best.ReasonLabel = TEXT("GRID CENTER");

    const FBox2D SearchBox = SquareBounds.ExpandBy(2.5);
    const FVector2D Center = SquareBounds.GetCenter();

    // Baseline square elevation so high-ground scoring is local to this 50m square
    double MeanZ = 0.0;
    int32 ZCount = 0;
    for (int32 ix = 0; ix < 5; ++ix)
    {
        for (int32 iy = 0; iy < 5; ++iy)
        {
            const FVector2D P(
                FMath::Lerp(SquareBounds.Min.X, SquareBounds.Max.X, (ix + 0.5) / 5.0),
                FMath::Lerp(SquareBounds.Min.Y, SquareBounds.Max.Y, (iy + 0.5) / 5.0));
            MeanZ += Env.SurfaceZ(P);
            ++ZCount;
        }
    }
    MeanZ /= FMath::Max(1, ZCount);

    double BestScore = -1e9;
    auto Consider = [&](FVector2D Pos, double Score, const FString& Label, bool bCoverMove, bool bSoft, bool bMatched)
    {
        if (Score > BestScore)
        {
            BestScore = Score;
            Best.Position = Pos;
            Best.FacingDir = ThreatDir.IsNearlyZero() ? FVector2D(1.0, 0.0) : ThreatDir.GetSafeNormal();
            Best.ReasonLabel = Label;
            Best.bUseCoverMove = bCoverMove && bIsInfantry;
            Best.bSoftCover = bSoft;
            Best.bMatchedFeature = bMatched;
        }
    };

    auto RunScan = [&](ERiverfrontGridFeature Filter)
    {
        const bool bExplicit = (Filter != ERiverfrontGridFeature::None);
        // 1. Cover entries (walls, boulders, foxholes, trees, wrecks, Afghan compound houses)
        if (!bExplicit || Filter == ERiverfrontGridFeature::Cover || Filter == ERiverfrontGridFeature::Wall
            || Filter == ERiverfrontGridFeature::Rock || Filter == ERiverfrontGridFeature::Foxhole
            || Filter == ERiverfrontGridFeature::Treeline || Filter == ERiverfrontGridFeature::House)
        {
            for (const FRiverfrontCoverEntry& Entry : Env.GetCoverEntries())
            {
                if (Entry.DamageStage >= 2 || !SearchBox.IsInsideOrOn(Entry.Center)) continue;
                if (bExplicit && !CoverMatchesFeature(Entry.Type, Filter)) continue;
                FVector2D Spot;
                if (!FindShieldedCoverStand(Env, Entry.Bounds, SearchBox, ThreatDir, Clearance, Spot)) continue;
                const double ElevBonus = (Env.SurfaceZ(Spot) - MeanZ) * 8.0;
                const double CoverVal = (1.0 - Entry.SmallArmsMult) * 78.0;
                const double DistPenalty = FVector2D::Distance(Spot, Center) * 0.25 + FVector2D::Distance(Spot, UnitPos) * 0.04;
                const bool bSoft = (Entry.Type == ERiverfrontCoverType::TreeTrunk || Entry.Type == ERiverfrontCoverType::FallenTrunk
                    || Entry.Type == ERiverfrontCoverType::NaturalBoulder);
                const FString Tag = bExplicit ? FString(RiverfrontGrid::FeatureLabel(Filter))
                    : FString::Printf(TEXT("OPT: %s"), ARiverfrontEnvironment::CoverTypeLabel(Entry.Type));
                Consider(Spot, 35.0 + CoverVal + ElevBonus - DistPenalty, Tag, true, bSoft, bExplicit);
            }
        }

        // 2. Multi-storey Houses
        if (!bExplicit || Filter == ERiverfrontGridFeature::House || Filter == ERiverfrontGridFeature::Cover)
        {
            for (const FRiverfrontHouse& House : Env.GetHouses())
            {
                if (House.bCollapsed || !SearchBox.IsInsideOrOn(House.Center)) continue;
                FVector2D Spot;
                if (!FindShieldedCoverStand(Env, House.Bounds(), SearchBox, ThreatDir, Clearance, Spot)) continue;
                const double ElevBonus = (Env.SurfaceZ(Spot) - MeanZ) * 8.0;
                const double DistPenalty = FVector2D::Distance(Spot, Center) * 0.20 + FVector2D::Distance(Spot, UnitPos) * 0.04;
                Consider(Spot, (Filter == ERiverfrontGridFeature::House ? 120.0 : 88.0) + ElevBonus - DistPenalty,
                    bExplicit ? TEXT("HOUSE") : TEXT("OPT: HOUSE COVER"), true, false, bExplicit);
            }
        }

        // 3. Concealment zones (WoodlandCopse / treeline, DenseBrush, TallGrass, Cornfield)
        if (!bExplicit || Filter == ERiverfrontGridFeature::Treeline || Filter == ERiverfrontGridFeature::Brush)
        {
            for (const FRiverfrontConcealmentEntry& Conc : Env.GetConcealmentEntries())
            {
                if (!SearchBox.IsInsideOrOn(Conc.Center)) continue;
                if (bExplicit && !ConcealmentMatchesFeature(Conc.Type, Filter)) continue;
                FVector2D Spot = Conc.Center;
                if (!Env.CanMoveTo(Spot, Clearance))
                {
                    if (!FindShieldedCoverStand(Env, Conc.Bounds, SearchBox, ThreatDir, Clearance, Spot)) continue;
                }
                const double ElevBonus = (Env.SurfaceZ(Spot) - MeanZ) * 8.0;
                const double ConcWeight = (bPreferConcealment || bExplicit) ? 98.0 : 56.0;
                const double ConcVal = (1.0 - Conc.DetectionMult) * ConcWeight;
                const double DistPenalty = FVector2D::Distance(Spot, Center) * 0.22;
                const FString Tag = bExplicit ? FString(RiverfrontGrid::FeatureLabel(Filter))
                    : FString::Printf(TEXT("OPT: %s"), ARiverfrontEnvironment::ConcealmentTypeLabel(Conc.Type));
                Consider(Spot, 26.0 + ConcVal + ElevBonus - DistPenalty, Tag, bIsInfantry, true, bExplicit);
            }
        }

        // 4. Paved Roads (when explicitly requested)
        if (Filter == ERiverfrontGridFeature::Road)
        {
            for (const FBox2D& Paved : Env.GetPavedAreas())
            {
                if (!SearchBox.Intersect(Paved)) continue;
                const FVector2D Spot(
                    FMath::Clamp(Center.X, Paved.Min.X, Paved.Max.X),
                    FMath::Clamp(Center.Y, Paved.Min.Y, Paved.Max.Y));
                if (!Env.CanMoveTo(Spot, Clearance)) continue;
                Consider(Spot, 70.0 - FVector2D::Distance(Spot, Center) * 0.3, TEXT("ROAD"), false, false, true);
            }
        }

        // 5. High ground / elevation samples (for HighGround feature OR open-square tactical fallback)
        if (!bExplicit || Filter == ERiverfrontGridFeature::HighGround)
        {
            const int32 GridN = (Filter == ERiverfrontGridFeature::HighGround) ? 9 : 7;
            for (int32 ix = 0; ix < GridN; ++ix)
            {
                for (int32 iy = 0; iy < GridN; ++iy)
                {
                    const FVector2D Spot(
                        FMath::Lerp(SquareBounds.Min.X + 2.0, SquareBounds.Max.X - 2.0, (ix + 0.5) / GridN),
                        FMath::Lerp(SquareBounds.Min.Y + 2.0, SquareBounds.Max.Y - 2.0, (iy + 0.5) / GridN));
                    if (!Env.CanMoveTo(Spot, Clearance)) continue;
                    const double DeltaZ = Env.SurfaceZ(Spot) - MeanZ;
                    const double Score = (Filter == ERiverfrontGridFeature::HighGround)
                        ? (60.0 + DeltaZ * 26.0 - FVector2D::Distance(Spot, Center) * 0.12)
                        : (22.0 + DeltaZ * 16.0 - FVector2D::Distance(Spot, Center) * 0.18);
                    const FString Tag = (Filter == ERiverfrontGridFeature::HighGround)
                        ? TEXT("HIGH GROUND")
                        : (DeltaZ > 0.6 ? TEXT("OPT: HIGH GROUND") : TEXT("OPT: TACTICAL"));
                    Consider(Spot, Score, Tag, false, false, bExplicit);
                }
            }
        }
    };

    if (WantedFeature != ERiverfrontGridFeature::None)
    {
        RunScan(WantedFeature);
        if (BestScore > -1e8)
        {
            return Best;
        }
        // Requested landmark not found in this major square — fall back to best tactical position in same square
        RunScan(ERiverfrontGridFeature::None);
        Best.ReasonLabel = FString::Printf(TEXT("NO %s -> %s"), RiverfrontGrid::FeatureLabel(WantedFeature), *Best.ReasonLabel);
        return Best;
    }

    RunScan(ERiverfrontGridFeature::None);
    return Best;
}
}

void ARiverfrontController::InitVoiceCommandSocket()
{
    ShutdownVoiceCommandSocket();
    const FIPv4Endpoint RxEndpoint(FIPv4Address(127, 0, 0, 1), RiverfrontVoiceRxPort);
    VoiceRxSocket = FUdpSocketBuilder(TEXT("RiverfrontVoiceRx"))
        .AsNonBlocking()
        .AsReusable()
        .BoundToEndpoint(RxEndpoint)
        .WithReceiveBufferSize(65536)
        .Build();
    VoiceTxSocket = FUdpSocketBuilder(TEXT("RiverfrontVoiceTx"))
        .AsNonBlocking()
        .AsReusable()
        .Build();
    if (Environment)
    {
        const bool bHideForShowcase = bCaptureCQCShowcase || bCaptureCASQRFProof || bCaptureTerrainProof || bHudCollapsed;
        const bool bShowMaj = !bHideForShowcase && (GridOverlayMode == ERiverfrontGridOverlayMode::MajorOnly
            || GridOverlayMode == ERiverfrontGridOverlayMode::MajorAndMinor);
        const bool bShowMin = !bHideForShowcase && GridOverlayMode == ERiverfrontGridOverlayMode::MajorAndMinor;
        Environment->SetHoloGridOverlayVisibility(bShowMaj, bShowMin);
    }
    if (VoiceRxSocket)
    {
        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_VOICE_NET listening=127.0.0.1:%d tx=127.0.0.1:%d"),
            RiverfrontVoiceRxPort, RiverfrontVoiceTxPort);
        SendVoiceDaemonPacket("{\"cmd\":\"ping\"}");
    }
    else
    {
        UE_LOG(LogTemp, Warning, TEXT("RIVERFRONT_VOICE_NET failed to bind 127.0.0.1:%d"), RiverfrontVoiceRxPort);
    }
}

void ARiverfrontController::ShutdownVoiceCommandSocket()
{
    if (bVoicePTTActive)
    {
        SendVoiceDaemonPacket("{\"cmd\":\"ptt_stop\"}");
        bVoicePTTActive = false;
    }
    ISocketSubsystem* Sub = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
    if (Environment)
    {
        const bool bHideForShowcase = bCaptureCQCShowcase || bCaptureCASQRFProof || bCaptureTerrainProof || bHudCollapsed;
        const bool bShowMaj = !bHideForShowcase && (GridOverlayMode == ERiverfrontGridOverlayMode::MajorOnly
            || GridOverlayMode == ERiverfrontGridOverlayMode::MajorAndMinor);
        const bool bShowMin = !bHideForShowcase && GridOverlayMode == ERiverfrontGridOverlayMode::MajorAndMinor;
        Environment->SetHoloGridOverlayVisibility(bShowMaj, bShowMin);
    }
    if (VoiceRxSocket)
    {
        VoiceRxSocket->Close();
        if (Sub) Sub->DestroySocket(VoiceRxSocket);
        VoiceRxSocket = nullptr;
    }
    if (VoiceTxSocket)
    {
        VoiceTxSocket->Close();
        if (Sub) Sub->DestroySocket(VoiceTxSocket);
        VoiceTxSocket = nullptr;
    }
}

void ARiverfrontController::SendVoiceDaemonPacket(const char* Payload)
{
    if (!VoiceTxSocket || !Payload)
    {
        return;
    }
    ISocketSubsystem* Sub = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
    if (!Sub)
    {
        return;
    }
    TSharedRef<FInternetAddr> Addr = Sub->CreateInternetAddr();
    bool bValid = false;
    Addr->SetIp(TEXT("127.0.0.1"), bValid);
    Addr->SetPort(RiverfrontVoiceTxPort);
    int32 BytesSent = 0;
    const int32 Len = FCStringAnsi::Strlen(Payload);
    VoiceTxSocket->SendTo(reinterpret_cast<const uint8*>(Payload), Len, BytesSent, *Addr);
}

void ARiverfrontController::SendVoiceDaemonJson(const FString& JsonPayload)
{
    const FTCHARToUTF8 Utf8(*JsonPayload);
    if (Utf8.Length() <= 0 || !VoiceTxSocket)
    {
        return;
    }
    ISocketSubsystem* Sub = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
    if (!Sub)
    {
        return;
    }
    TSharedRef<FInternetAddr> Addr = Sub->CreateInternetAddr();
    bool bValid = false;
    Addr->SetIp(TEXT("127.0.0.1"), bValid);
    Addr->SetPort(RiverfrontVoiceTxPort);
    int32 BytesSent = 0;
    VoiceTxSocket->SendTo(reinterpret_cast<const uint8*>(Utf8.Get()), Utf8.Length(), BytesSent, *Addr);
}

FString ARiverfrontController::BuildBattlefieldStateJson(double Now, const TCHAR* CmdName, const FString& ExtraJsonFields) const
{
    if (!Environment)
    {
        return FString();
    }
    const FBox2D Bounds = Environment->GetPlayableBounds();
    const double SpanX = FMath::Max(1.0, Bounds.Max.X - Bounds.Min.X);
    const double SpanY = FMath::Max(1.0, Bounds.Max.Y - Bounds.Min.Y);
    const int32 MaxMajE = RiverfrontGridOriginMajorEasting + FMath::Max(0, FMath::CeilToInt(SpanX / RiverfrontGridMajorSizeM) - 1);
    const int32 MaxMajN = RiverfrontGridOriginMajorNorthing + FMath::Max(0, FMath::CeilToInt(SpanY / RiverfrontGridMajorSizeM) - 1);
    const TCHAR* MapTag = Environment->IsNaturalValley() ? TEXT("NaturalValley")
        : (Environment->IsAfghanVillage() ? TEXT("AfghanVillage")
            : (Environment->IsSandbox() ? TEXT("Sandbox") : TEXT("Riverfront")));
    const bool bRadioBusy = (Now < MortarRadioUntil || Now < ApacheRadioUntil);

    FString Out;
    Out.Reserve(2048);
    Out += FString::Printf(
        TEXT("{\"cmd\":\"%s\",\"map\":\"%s\",\"time\":%.1f,\"paused\":%s,\"autonomy_mode\":\"%s\",\"radio_busy\":%s,\"selected\":\"%s\",\"grid_min\":[%d,%d],\"grid_max\":[%d,%d],\"mortar_ammo\":%d"),
        CmdName, MapTag, Now,
        bTacticalPaused ? TEXT("true") : TEXT("false"),
        bMissionCommandInitiative ? TEXT("initiative") : TEXT("strict"),
        bRadioBusy ? TEXT("true") : TEXT("false"),
        Selected ? *EscapeJson(Selected->GetCallsign()) : TEXT(""),
        RiverfrontGridOriginMajorEasting, RiverfrontGridOriginMajorNorthing,
        MaxMajE, MaxMajN, MortarAmmo);
    if (!ExtraJsonFields.IsEmpty())
    {
        Out += TEXT(",");
        Out += ExtraJsonFields;
    }

    Out += TEXT(",\"allies\":[");
    bool bFirstAlly = true;
    for (const ARiverfrontUnit* U : Units)
    {
        if (!U || !U->IsAlive() || U->IsEmbarked() || U->IsAIControlledAsset() || U->GetSide() != ERiverfrontSide::Allied)
        {
            continue;
        }
        if (!bFirstAlly) Out += TEXT(",");
        bFirstAlly = false;
        const FVector2D Pos = U->GetGroundPosition();
        const int32 HpPct = FMath::Clamp(FMath::RoundToInt(100.0 * U->GetCombat().Health / FMath::Max(1, U->GetCombat().MaxHealth)), 0, 100);
        const int32 Wia = U->IsInfantry() ? (U->GetIncapacitatedSoldierCount() + U->GetWoundedSoldierCount()) : 0;
        const int32 AmmoPct = U->IsMortar() ? FMath::Clamp(FMath::RoundToInt(100.0 * MortarAmmo / FMath::Max(1, RiverfrontMortarDefaultAmmo)), 0, 100) : 100;
        const TCHAR* PostureStr = U->IsInfantry() ? ARiverfrontUnit::AttackPostureLabel(U->GetAttackPosture()) : TEXT("STANDARD");
        const TCHAR* MortarStr = U->IsMortar() ? MortarStateTag(U->GetMortarDeployState()) : TEXT("");
        const bool bInCombat = (U->GetEffectiveEngagementTarget() != nullptr) || U->IsRecentlyFiring(Now);
        Out += FString::Printf(
            TEXT("{\"callsign\":\"%s\",\"type\":\"%s\",\"grid4\":\"%s\",\"grid6\":\"%s\",\"hp_pct\":%d,\"wia\":%d,\"ammo_pct\":%d,\"smoke\":%d,\"posture\":\"%s\",\"in_cover\":%s,\"suppressed\":%s,\"pinned\":%s,\"moving\":%s,\"in_combat\":%s,\"mortar_state\":\"%s\"}"),
            *EscapeJson(U->GetCallsign()), UnitTypeTag(U->GetUnitType()),
            *RiverfrontGrid::WorldToGrid4(Pos, Bounds), *RiverfrontGrid::WorldToGrid6(Pos, Bounds),
            HpPct, Wia, AmmoPct, U->IsInfantry() ? U->GetSmokeGrenadeCount() : 0, PostureStr,
            U->IsInCoverCue(Now) ? TEXT("true") : TEXT("false"),
            U->IsSuppressed(Now) ? TEXT("true") : TEXT("false"),
            U->IsPinned(Now) ? TEXT("true") : TEXT("false"),
            U->IsMoving() ? TEXT("true") : TEXT("false"),
            bInCombat ? TEXT("true") : TEXT("false"),
            MortarStr);
    }

    // Strictly respect Fog of War: ONLY include enemies currently spotted for the player!
    Out += TEXT("],\"enemies\":[");
    bool bFirstEnemy = true;
    for (const ARiverfrontUnit* E : Units)
    {
        if (!E || !E->IsAlive() || E->IsEmbarked() || E->GetSide() != ERiverfrontSide::Opfor || !IsUnitSpottedForPlayer(*E))
        {
            continue;
        }
        if (!bFirstEnemy) Out += TEXT(",");
        bFirstEnemy = false;
        const FVector2D Pos = E->GetGroundPosition();
        const int32 HpPct = FMath::Clamp(FMath::RoundToInt(100.0 * E->GetCombat().Health / FMath::Max(1, E->GetCombat().MaxHealth)), 0, 100);
        Out += FString::Printf(
            TEXT("{\"callsign\":\"%s\",\"type\":\"%s\",\"grid4\":\"%s\",\"grid6\":\"%s\",\"hp_pct\":%d,\"in_cover\":%s}"),
            *EscapeJson(E->GetCallsign()), UnitTypeTag(E->GetUnitType()),
            *RiverfrontGrid::WorldToGrid4(Pos, Bounds), *RiverfrontGrid::WorldToGrid6(Pos, Bounds),
            HpPct, E->IsInCoverCue(Now) ? TEXT("true") : TEXT("false"));
    }
    Out += TEXT("]}");
    return Out;
}

void ARiverfrontController::SendVoiceOrderResult(double Now, const FString& Unit, bool bOk, const FString& Grid,
    const FString& Spot, const FString& Intent, const FString& Reason, const FString& Transcript, bool bSkipReadback)
{
    if (!IsVoiceDaemonConnected(Now) || !Environment)
    {
        return;
    }
    const FString Extra = FString::Printf(
        TEXT("\"unit\":\"%s\",\"ok\":%s,\"grid\":\"%s\",\"spot\":\"%s\",\"intent\":\"%s\",\"reason\":\"%s\",\"transcript\":\"%s\",\"skip_readback\":%s"),
        *EscapeJson(Unit), bOk ? TEXT("true") : TEXT("false"),
        *EscapeJson(Grid), *EscapeJson(Spot), *EscapeJson(Intent),
        *EscapeJson(Reason), *EscapeJson(Transcript), bSkipReadback ? TEXT("true") : TEXT("false"));
    SendVoiceDaemonJson(BuildBattlefieldStateJson(Now, TEXT("order_result"), Extra));
}

void ARiverfrontController::PollAndEmitTacticalTriggers(double Now)
{
    if (!Environment || bBoardMenu || bOperational || bEncounterEnded || bTacticalPaused || !IsVoiceDaemonConnected(Now))
    {
        return;
    }
    auto EmitTrigger = [&](const FString& UnitName, const TCHAR* TriggerKind, const FString& Detail)
    {
        const FString Extra = FString::Printf(
            TEXT("\"unit\":\"%s\",\"trigger\":\"%s\",\"detail\":\"%s\""),
            *EscapeJson(UnitName), TriggerKind, *EscapeJson(Detail));
        SendVoiceDaemonJson(BuildBattlefieldStateJson(Now, TEXT("tactical_trigger"), Extra));
    };

    const FBox2D Bounds = Environment->GetPlayableBounds();
    for (const ARiverfrontUnit* U : Units)
    {
        if (!U || !U->IsAlive() || U->IsEmbarked() || U->IsAIControlledAsset() || U->GetSide() != ERiverfrontSide::Allied)
        {
            continue;
        }
        const TWeakObjectPtr<const ARiverfrontUnit> Key(U);
        const bool bPinnedNow = U->IsInfantry() && U->IsPinned(Now);
        const bool bWasPinned = LastTriggerPinned.FindRef(Key);
        LastTriggerPinned.Add(Key, bPinnedNow);
        if (bPinnedNow && !bWasPinned)
        {
            EmitTrigger(U->GetCallsign(), TEXT("pinned"),
                FString::Printf(TEXT("Pinned under heavy fire at AB %s"), *RiverfrontGrid::WorldToGrid4(U->GetGroundPosition(), Bounds)));
            return;
        }

        const int32 WiaNow = U->IsInfantry() ? (U->GetIncapacitatedSoldierCount() + U->GetWoundedSoldierCount()) : 0;
        const int32 WiaPrev = LastTriggerWia.FindRef(Key);
        LastTriggerWia.Add(Key, WiaNow);
        if (WiaNow > WiaPrev)
        {
            EmitTrigger(U->GetCallsign(), TEXT("wia"),
                FString::Printf(TEXT("Man down (%d WIA) at AB %s"), WiaNow, *RiverfrontGrid::WorldToGrid4(U->GetGroundPosition(), Bounds)));
            return;
        }

        const bool bPendingDefNow = U->IsInfantry() && U->HasPendingArrivalPosture();
        const bool bWasPendingDef = LastTriggerPendingDef.FindRef(Key);
        LastTriggerPendingDef.Add(Key, bPendingDefNow);
        if (bWasPendingDef && !bPendingDefNow && U->GetAttackPosture() == ERiverfrontAttackPosture::Defensive)
        {
            EmitTrigger(U->GetCallsign(), TEXT("arrived_defensive"),
                FString::Printf(TEXT("Secured objective AB %s in defensive posture"), *RiverfrontGrid::WorldToGrid4(U->GetGroundPosition(), Bounds)));
            return;
        }
    }

    // Rising-edge heavy enemy contact trigger (DShK, Armor, SniperTeam, Technical) once spotted
    for (const ARiverfrontUnit* E : Units)
    {
        if (!E || !E->IsAlive() || E->IsEmbarked() || E->GetSide() != ERiverfrontSide::Opfor || !IsUnitSpottedForPlayer(*E))
        {
            continue;
        }
        const bool bHeavy = E->IsDShK() || E->IsSniperTeam() || E->IsTechnical() || (E->IsVehicle() && !E->IsAircraft());
        if (!bHeavy) continue;
        const TWeakObjectPtr<const ARiverfrontUnit> EKey(E);
        if (!LastTriggerHeavySpotted.Contains(EKey))
        {
            LastTriggerHeavySpotted.Add(EKey);
            // Pick nearest living allied squad to call out the contact
            const ARiverfrontUnit* Spotter = Selected && Selected->IsAlive() ? Selected.Get() : nullptr;
            double BestD = 1e18;
            for (const ARiverfrontUnit* A : Units)
            {
                if (!A || !A->IsAlive() || A->IsEmbarked() || A->IsAIControlledAsset() || A->GetSide() != ERiverfrontSide::Allied) continue;
                const double D = FVector2D::DistSquared(A->GetGroundPosition(), E->GetGroundPosition());
                if (D < BestD) { BestD = D; Spotter = A; }
            }
            if (Spotter)
            {
                EmitTrigger(Spotter->GetCallsign(), TEXT("contact_heavy"),
                    FString::Printf(TEXT("%s spotted at AB %s"), UnitTypeTag(E->GetUnitType()),
                        *RiverfrontGrid::WorldToGrid4(E->GetGroundPosition(), Bounds)));
                return;
            }
        }
    }
}

void ARiverfrontController::BeginVoicePTT()
{
    if (bBoardMenu || bOperational || bVoicePTTActive)
    {
        return;
    }
    bVoicePTTActive = true;
    const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
    bVoiceBannerError = false;
    VoiceBannerText = IsVoiceDaemonConnected(Now)
        ? TEXT("PTT [TRANSMITTING] — Speak callsign, order, or SitRep request...")
        : TEXT("PTT [LOCAL DAEMON OFFLINE] — Start Tools/start_voice_commander.bat");
    VoiceBannerUntil = Now + 15.0;
    if (Environment && IsVoiceDaemonConnected(Now))
    {
        SendVoiceDaemonJson(BuildBattlefieldStateJson(Now, TEXT("state_sync")));
    }
    SendVoiceDaemonPacket("{\"cmd\":\"ptt_start\"}");
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_VOICE_PTT state=start online=%d"), IsVoiceDaemonConnected(Now) ? 1 : 0);
}

void ARiverfrontController::EndVoicePTT()
{
    if (!bVoicePTTActive)
    {
        return;
    }
    bVoicePTTActive = false;
    const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
    SendVoiceDaemonPacket("{\"cmd\":\"ptt_stop\"}");
    if (IsVoiceDaemonConnected(Now))
    {
        bVoiceBannerError = false;
        VoiceBannerText = TEXT("VOICE NET // Transcribing on local GPU...");
        VoiceBannerUntil = Now + 4.0;
    }
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_VOICE_PTT state=stop"));
}

void ARiverfrontController::ToggleTacticalGridOverlay()
{
    switch (GridOverlayMode)
    {
    case ERiverfrontGridOverlayMode::MajorOnly:
        GridOverlayMode = ERiverfrontGridOverlayMode::MajorAndMinor;
        Notice = TEXT("Tactical Holo-Grid [F7]: MAJOR (50m) + MINOR (5m) ON — 6-digit pinpoint marks visible");
        break;
    case ERiverfrontGridOverlayMode::MajorAndMinor:
        GridOverlayMode = ERiverfrontGridOverlayMode::HoverOnly;
        Notice = TEXT("Tactical Holo-Grid [F7]: HOVER MODE — clean terrain, hover highlights Major+Minor & drag shows squared area");
        break;
    case ERiverfrontGridOverlayMode::HoverOnly:
        GridOverlayMode = ERiverfrontGridOverlayMode::Off;
        bHasPinnedHoverGridBox = false;
        Notice = TEXT("Tactical Holo-Grid [F7]: 3D Overlay OFF (minimap major grid stays active)");
        break;
    default:
        GridOverlayMode = ERiverfrontGridOverlayMode::MajorOnly;
        Notice = TEXT("Tactical Holo-Grid [F7]: MAJOR GRID (50m, 4-digit) ON");
        break;
    }
    if (Environment)
    {
        const bool bShowMaj = (GridOverlayMode == ERiverfrontGridOverlayMode::MajorOnly
            || GridOverlayMode == ERiverfrontGridOverlayMode::MajorAndMinor);
        const bool bShowMin = (GridOverlayMode == ERiverfrontGridOverlayMode::MajorAndMinor);
        Environment->SetHoloGridOverlayVisibility(bShowMaj, bShowMin);
        if (GridOverlayMode != ERiverfrontGridOverlayMode::HoverOnly)
        {
            Environment->UpdateHoloGridHover(false, FVector2D::ZeroVector);
        }
    }
}

bool ARiverfrontController::GetActiveHoverGridBox(FBox2D& OutBox, bool& OutIsDragging) const
{
    OutIsDragging = false;
    if (!Environment || GridOverlayMode != ERiverfrontGridOverlayMode::HoverOnly)
    {
        return false;
    }
    const FBox2D Bounds = Environment->GetPlayableBounds();
    if (bDraggingSelection && bHoverBoxDragArmed && FVector2D::Distance(GridDragStartGround, GridDragCurrentGround) >= 4.0)
    {
        OutBox = RiverfrontGrid::SnapBoxToMinorGrid(GridDragStartGround, GridDragCurrentGround, Bounds);
        OutIsDragging = true;
        return OutBox.bIsValid;
    }
    if (bHasPinnedHoverGridBox && PinnedHoverGridBox.bIsValid)
    {
        OutBox = PinnedHoverGridBox;
        OutIsDragging = false;
        return true;
    }
    return false;
}

void ARiverfrontController::ToggleVoiceCommanderMode()
{
    bVoiceMovementOnly = !bVoiceMovementOnly;
    Notice = bVoiceMovementOnly
        ? TEXT("COMMANDER MODE [F8]: Voice-Only Movement ON — hold [~ / Mouse4 / F6] to issue grid orders")
        : TEXT("HYBRID COMMAND MODE [F8]: Click movement + Voice grid orders both enabled");
}

void ARiverfrontController::ToggleMissionCommandAutonomy()
{
    bMissionCommandInitiative = !bMissionCommandInitiative;
    Notice = bMissionCommandInitiative
        ? TEXT("MISSION COMMAND [F9]: INITIATIVE ON — squads adapt (smoke/flank/cover) and call radio SitReps")
        : TEXT("MISSION COMMAND [F9]: STRICT ORDERS — squads hold exact orders and report without self-repositioning");
    if (GetWorld() && Environment && IsVoiceDaemonConnected(GetWorld()->GetTimeSeconds()))
    {
        SendVoiceDaemonJson(BuildBattlefieldStateJson(GetWorld()->GetTimeSeconds(), TEXT("state_sync")));
    }
}

void ARiverfrontController::TickVoiceCommands(double Now)
{
    VoiceMarkers.RemoveAll([Now](const FRiverfrontVoiceMarker& M) { return Now >= M.ExpiresAt; });
    if (!bVoicePTTActive && Now >= VoiceBannerUntil)
    {
        VoiceBannerText.Reset();
    }
    if (Now >= LiveRadioCaptionUntil)
    {
        LiveRadioCaption.Reset();
    }
    if (Now >= NextVoicePingAt)
    {
        NextVoicePingAt = Now + 3.0;
        SendVoiceDaemonPacket("{\"cmd\":\"ping\"}");
    }
    if (Environment && IsVoiceDaemonConnected(Now) && Now >= NextVoiceStateSyncAt)
    {
        NextVoiceStateSyncAt = Now + 2.0;
        SendVoiceDaemonJson(BuildBattlefieldStateJson(Now, TEXT("state_sync")));
        PollAndEmitTacticalTriggers(Now);
    }
    if (!VoiceRxSocket)
    {
        return;
    }
    uint32 PendingSize = 0;
    int32 PacketsProcessed = 0;
    while (VoiceRxSocket->HasPendingData(PendingSize) && PacketsProcessed < 8)
    {
        ++PacketsProcessed;
        TArray<uint8> Buffer;
        Buffer.SetNumUninitialized(FMath::Clamp<int32>(static_cast<int32>(PendingSize) + 1, 64, 16384));
        int32 BytesRead = 0;
        if (!VoiceRxSocket->Recv(Buffer.GetData(), Buffer.Num() - 1, BytesRead) || BytesRead <= 0)
        {
            break;
        }
        Buffer[BytesRead] = 0;
        const FString JsonText = FString(UTF8_TO_TCHAR(reinterpret_cast<const char*>(Buffer.GetData())));
        FRiverfrontVoiceOrder Order;
        if (!RiverfrontGrid::ParseVoiceCommandJson(JsonText, Order))
        {
            UE_LOG(LogTemp, Warning, TEXT("RIVERFRONT_VOICE_PARSE_FAIL raw=%s"), *JsonText);
            continue;
        }
        LastVoiceHeartbeatAt = Now;
        ExecuteVoiceOrder(Order, Now);
    }
}

void ARiverfrontController::ExecuteVoiceOrder(const FRiverfrontVoiceOrder& Order, double Now)
{
    if (Order.Action == ERiverfrontVoiceAction::RadioCaption)
    {
        if (!Order.RadioCaption.IsEmpty())
        {
            const FString Speaker = Order.Callsign.IsEmpty() ? TEXT("RADIO") : Order.Callsign.ToUpper();
            LiveRadioCaption = FString::Printf(TEXT("%s: \"%s\""), *Speaker, *Order.RadioCaption);
            LiveRadioCaptionUntil = Now + Order.RadioDuration;
            bLiveRadioUrgent = Order.bRadioUrgent;
        }
        return;
    }
    if (Order.Action == ERiverfrontVoiceAction::Status)
    {
        if (!Order.ErrorMessage.IsEmpty())
        {
            bVoiceBannerError = true;
            VoiceBannerText = FString::Printf(TEXT("VOICE NET // %s"), *Order.ErrorMessage);
            VoiceBannerUntil = Now + 6.0;
        }
        else if (!Order.Transcript.IsEmpty())
        {
            bVoiceBannerError = false;
            VoiceBannerText = FString::Printf(TEXT("VOICE NET // %s"), *Order.Transcript);
            VoiceBannerUntil = Now + 6.5;
        }
        return;
    }
    if (Order.Action == ERiverfrontVoiceAction::Batch)
    {
        for (const FRiverfrontVoiceOrder& Child : Order.BatchOrders)
        {
            ExecuteVoiceOrder(Child, Now);
        }
        return;
    }
    if (bBoardMenu || bOperational || bEncounterEnded || !Environment)
    {
        return;
    }
    if (!Order.ErrorMessage.IsEmpty() || Order.Action == ERiverfrontVoiceAction::Unknown)
    {
        bVoiceBannerError = true;
        VoiceBannerText = !Order.Transcript.IsEmpty()
            ? FString::Printf(TEXT("SAY AGAIN // \"%s\" — %s"), *Order.Transcript,
                Order.ErrorMessage.IsEmpty() ? TEXT("unrecognized command") : *Order.ErrorMessage)
            : FString::Printf(TEXT("SAY AGAIN // %s"), *Order.ErrorMessage);
        VoiceBannerUntil = Now + 6.5;
        Notice = VoiceBannerText;
        if (!Order.bFromAutonomy)
        {
            SendVoiceOrderResult(Now, Selected ? Selected->GetCallsign() : TEXT("ALPHA 1"), false,
                TEXT(""), TEXT(""), TEXT("UNKNOWN"), Order.ErrorMessage, Order.Transcript, Order.bSkipReadback);
        }
        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_VOICE_REJECT transcript=\"%s\" err=\"%s\""),
            *Order.Transcript, *Order.ErrorMessage);
        return;
    }

    // 1. Mortar-specific orders (Call for Fire / Deploy / Undeploy) resolve straight to the Mortar Section.
    if (Order.Action == ERiverfrontVoiceAction::MortarArea || Order.Action == ERiverfrontVoiceAction::MortarTargeted
        || Order.Action == ERiverfrontVoiceAction::MortarDeploy || Order.Action == ERiverfrontVoiceAction::MortarUndeploy)
    {
        ARiverfrontUnit* Mortar = ResolveActiveMortar();
        if (!Mortar)
        {
            bVoiceBannerError = true;
            VoiceBannerText = TEXT("SAY AGAIN // Mortar section unavailable");
            VoiceBannerUntil = Now + 5.0;
            return;
        }
        if (Order.Action == ERiverfrontVoiceAction::MortarDeploy || Order.Action == ERiverfrontVoiceAction::MortarUndeploy)
        {
            const bool bWantDeploy = (Order.Action == ERiverfrontVoiceAction::MortarDeploy);
            const bool bAlready = bWantDeploy
                ? (Mortar->IsMortarDeployed() || Mortar->GetMortarDeployState() == EMortarDeployState::Deploying)
                : (Mortar->IsMortarPacked() || Mortar->GetMortarDeployState() == EMortarDeployState::Undeploying);
            if (!bAlready)
            {
                CancelMortarMission();
                FString Msg;
                Mortar->ToggleMortarDeploy(Now, Msg);
                Notice = Msg;
            }
            bVoiceBannerError = false;
            VoiceBannerText = FString::Printf(TEXT("VOICE // %s: %s (\"%s\")"),
                *Mortar->GetCallsign(), bWantDeploy ? TEXT("DEPLOYING 20s") : TEXT("UNDEPLOYING 20s"), *Order.Transcript);
            VoiceBannerUntil = Now + 6.0;
            if (!Order.bFromAutonomy)
            {
                SendVoiceOrderResult(Now, TEXT("STEEL RAIN"), true, TEXT(""), TEXT(""),
                    bWantDeploy ? TEXT("MORTAR DEPLOYING") : TEXT("MORTAR UNDEPLOYING"), TEXT(""), Order.Transcript, Order.bSkipReadback);
            }
            return;
        }

        FBox2D TargetCellBounds;
        FVector2D TargetPos;
        int32 PrecisionM = 50;
        if (!Order.bHasGrid || !RiverfrontGrid::GridToBoundsAndCenter(
                Order.GridRaw, Environment->GetPlayableBounds(), TargetCellBounds, TargetPos, PrecisionM))
        {
            bVoiceBannerError = true;
            VoiceBannerText = FString::Printf(TEXT("SAY AGAIN // Invalid or out-of-bounds mortar grid \"%s\""), *Order.GridRaw);
            VoiceBannerUntil = Now + 6.0;
            if (!Order.bFromAutonomy)
            {
                SendVoiceOrderResult(Now, TEXT("STEEL RAIN"), false, Order.GridRaw, TEXT(""),
                    TEXT("MORTAR FIRE"), TEXT("Invalid or outside sector bounds"), Order.Transcript, Order.bSkipReadback);
            }
            return;
        }
        const ERiverfrontMortarFireKind Kind = (Order.Action == ERiverfrontVoiceAction::MortarTargeted)
            ? ERiverfrontMortarFireKind::TargetedArea : ERiverfrontMortarFireKind::AreaFire;
        const FString GridLabel = RiverfrontGrid::FormatGridDisplay(Order.GridRaw);
        if (RequestMortarFire(TargetPos, Kind, nullptr, Selected && Selected->IsInfantry() ? Selected.Get() : nullptr))
        {
            bVoiceBannerError = false;
            VoiceBannerText = FString::Printf(TEXT("VOICE // STEEL RAIN -> %s [%s]"),
                *GridLabel, Kind == ERiverfrontMortarFireKind::TargetedArea ? TEXT("TARGETED FIRE") : TEXT("AREA FIRE"));
            VoiceBannerUntil = Now + 7.0;
            VoiceMarkers.Add({TargetPos, TargetCellBounds, GridLabel, TEXT("STEEL RAIN"),
                Kind == ERiverfrontMortarFireKind::TargetedArea ? TEXT("MORTAR TARGETED") : TEXT("MORTAR AREA"),
                PrecisionM, Now, Now + 10.0});
            // Note: RequestMortarFire already launches the authentic 6-element Steel Rain CFF radio dialogue,
            // so we intentionally skip duplicating an AI TTS readback on accepted mortar fire!
        }
        else
        {
            bVoiceBannerError = true;
            VoiceBannerText = FString::Printf(TEXT("STEEL RAIN // %s"), *Notice);
            VoiceBannerUntil = Now + 6.0;
            if (!Order.bFromAutonomy)
            {
                SendVoiceOrderResult(Now, TEXT("STEEL RAIN"), false, GridLabel, TEXT(""),
                    TEXT("MORTAR FIRE"), Notice, Order.Transcript, Order.bSkipReadback);
            }
        }
        return;
    }

    // 2. Resolve target Allied unit(s) by spoken callsign or fall back to current selection.
    TArray<ARiverfrontUnit*> Targets;
    const FString QueryUpper = Order.Callsign.TrimStartAndEnd().ToUpper();
    if (QueryUpper == TEXT("ALL") || QueryUpper == TEXT("ALL SQUADS") || QueryUpper == TEXT("ALL UNITS"))
    {
        for (ARiverfrontUnit* Unit : Units)
        {
            if (Unit && Unit->IsAlive() && !Unit->IsEmbarked() && !Unit->IsAIControlledAsset()
                && Unit->GetSide() == ERiverfrontSide::Allied && !Unit->IsAircraft())
            {
                if (Unit->IsMortar() && !Unit->IsMortarPacked() && Order.bHasGrid)
                {
                    continue; // Don't fail all-squad move because deployed mortar pit can't walk
                }
                Targets.Add(Unit);
            }
        }
    }
    else if (!QueryUpper.IsEmpty())
    {
        for (ARiverfrontUnit* Unit : Units)
        {
            if (Unit && Unit->IsAlive() && !Unit->IsEmbarked() && !Unit->IsAIControlledAsset()
                && Unit->GetSide() == ERiverfrontSide::Allied && MatchUnitCallsign(*Unit, QueryUpper))
            {
                Targets.Add(Unit);
                break; // Single best-matched unit callsign
            }
        }
    }
    else
    {
        PruneInvalidSelections();
        for (ARiverfrontUnit* Unit : SelectedUnits)
        {
            if (Unit && Unit->IsAlive() && !Unit->IsEmbarked() && !Unit->IsAIControlledAsset())
            {
                Targets.Add(Unit);
            }
        }
    }

    if (Targets.IsEmpty())
    {
        bVoiceBannerError = true;
        VoiceBannerText = QueryUpper.IsEmpty()
            ? TEXT("SAY AGAIN // No unit selected and no callsign heard")
            : FString::Printf(TEXT("SAY AGAIN // Unknown allied callsign \"%s\""), *Order.Callsign);
        VoiceBannerUntil = Now + 5.5;
        Notice = VoiceBannerText;
        return;
    }

    const FString TargetLabel = Targets.Num() == 1
        ? Targets[0]->GetCallsign()
        : FString::Printf(TEXT("%d UNITS"), Targets.Num());

    // 3. Non-grid orders: Halt, Hold Position, Posture switch
    if (Order.Action == ERiverfrontVoiceAction::Halt || Order.Action == ERiverfrontVoiceAction::HoldPosition)
    {
        const bool bDefensiveHold = (Order.Action == ERiverfrontVoiceAction::HoldPosition);
        for (ARiverfrontUnit* Unit : Targets)
        {
            Unit->StopOrders();
            Unit->ClearPendingArrivalPosture();
            if (bDefensiveHold && Unit->IsInfantry())
            {
                Unit->SetAttackPosture(ERiverfrontAttackPosture::Defensive, Now);
            }
        }
        bVoiceBannerError = false;
        VoiceBannerText = FString::Printf(TEXT("VOICE // %s: %s"),
            *TargetLabel, bDefensiveHold ? TEXT("HOLDING POSITION [DEFENSIVE]") : TEXT("HALTED"));
        VoiceBannerUntil = Now + 5.5;
        Notice = VoiceBannerText;
        if (!Order.bFromAutonomy)
        {
            SendVoiceOrderResult(Now, Targets[0]->GetCallsign(), true, TEXT(""), TEXT(""),
                bDefensiveHold ? TEXT("HOLD POSITION") : TEXT("HALT"), TEXT(""), Order.Transcript, Order.bSkipReadback);
        }
        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_VOICE_ORDER unit=%s action=%s"), *TargetLabel,
            bDefensiveHold ? TEXT("hold_position") : TEXT("halt"));
        return;
    }

    if (Order.Action == ERiverfrontVoiceAction::Posture)
    {
        const TOptional<ERiverfrontAttackPosture> Parsed = ParsePostureToken(Order.PostureName);
        if (!Parsed.IsSet())
        {
            bVoiceBannerError = true;
            VoiceBannerText = FString::Printf(TEXT("SAY AGAIN // Unknown posture \"%s\""), *Order.PostureName);
            VoiceBannerUntil = Now + 5.0;
            return;
        }
        for (ARiverfrontUnit* Unit : Targets)
        {
            if (Unit->IsInfantry())
            {
                Unit->ClearPendingArrivalPosture();
                Unit->SetAttackPosture(*Parsed, Now);
            }
        }
        bVoiceBannerError = false;
        VoiceBannerText = FString::Printf(TEXT("VOICE // %s: POSTURE -> %s"),
            *TargetLabel, ARiverfrontUnit::AttackPostureLabel(*Parsed));
        VoiceBannerUntil = Now + 5.5;
        Notice = VoiceBannerText;
        if (!Order.bFromAutonomy)
        {
            SendVoiceOrderResult(Now, Targets[0]->GetCallsign(), true, TEXT(""), TEXT(""),
                FString::Printf(TEXT("POSTURE %s"), ARiverfrontUnit::AttackPostureLabel(*Parsed)),
                TEXT(""), Order.Transcript, Order.bSkipReadback);
        }
        return;
    }

    // 4. Grid-targeted orders: validate 4-digit (50m major square) or 6-digit (5m minor square) inside PlayableBounds!
    FBox2D CellBounds;
    FVector2D Dest;
    int32 PrecisionM = 50;
    if (!Order.bHasGrid || !RiverfrontGrid::GridToBoundsAndCenter(
            Order.GridRaw, Environment->GetPlayableBounds(), CellBounds, Dest, PrecisionM))
    {
        bVoiceBannerError = true;
        VoiceBannerText = FString::Printf(TEXT("SAY AGAIN // Grid \"%s\" invalid or outside valley bounds"), *Order.GridRaw);
        VoiceBannerUntil = Now + 6.0;
        Notice = VoiceBannerText;
        if (!Order.bFromAutonomy)
        {
            SendVoiceOrderResult(Now, Targets[0]->GetCallsign(), false, Order.GridRaw, TEXT(""),
                TEXT("MOVE"), TEXT("Grid invalid or outside sector bounds"), Order.Transcript, Order.bSkipReadback);
        }
        UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_VOICE_BAD_GRID unit=%s grid=\"%s\""), *TargetLabel, *Order.GridRaw);
        return;
    }
    const FString GridLabel = RiverfrontGrid::FormatGridDisplay(Order.GridRaw);

    if (Order.Action == ERiverfrontVoiceAction::Smoke)
    {
        int32 Smoked = 0;
        FString LastReason;
        for (ARiverfrontUnit* Unit : Targets)
        {
            if (Unit->IsInfantry() && Unit->OrderThrowSmokeGrenade(Dest, Now, LastReason, Order.bFromAutonomy))
            {
                ++Smoked;
            }
        }
        if (Smoked > 0)
        {
            bVoiceBannerError = false;
            VoiceBannerText = FString::Printf(TEXT("%s // %s SMOKE -> %s"),
                Order.bFromAutonomy ? TEXT("CORTEX") : TEXT("VOICE"), *TargetLabel, *GridLabel);
            VoiceBannerUntil = Now + 6.0;
            Notice = VoiceBannerText;
            VoiceMarkers.Add({Dest, CellBounds, GridLabel, TargetLabel, TEXT("SMOKE SCREEN"), PrecisionM, Now, Now + 8.0});
            if (!Order.bFromAutonomy)
            {
                SendVoiceOrderResult(Now, Targets[0]->GetCallsign(), true, GridLabel, TEXT(""),
                    TEXT("SMOKE"), TEXT(""), Order.Transcript, Order.bSkipReadback);
            }
        }
        else if (!Order.bFromAutonomy)
        {
            bVoiceBannerError = true;
            VoiceBannerText = FString::Printf(TEXT("%s // %s"), *TargetLabel,
                LastReason.IsEmpty() ? TEXT("Cannot throw smoke to that grid") : *LastReason);
            VoiceBannerUntil = Now + 5.5;
            SendVoiceOrderResult(Now, Targets[0]->GetCallsign(), false, GridLabel, TEXT(""),
                TEXT("SMOKE"), LastReason, Order.Transcript, Order.bSkipReadback);
        }
        return;
    }

    if (Order.Action == ERiverfrontVoiceAction::Suppress)
    {
        int32 Suppressing = 0;
        FString LastReason;
        for (ARiverfrontUnit* Unit : Targets)
        {
            if (Unit->IsInfantry() && Unit->OrderSuppressiveFire(Dest, nullptr, Now, LastReason, true))
            {
                ++Suppressing;
            }
        }
        if (Suppressing > 0)
        {
            bVoiceBannerError = false;
            VoiceBannerText = FString::Printf(TEXT("%s // %s SUPPRESSING %s"),
                Order.bFromAutonomy ? TEXT("CORTEX") : TEXT("VOICE"), *TargetLabel, *GridLabel);
            VoiceBannerUntil = Now + 6.5;
            Notice = VoiceBannerText;
            VoiceMarkers.Add({Dest, CellBounds, GridLabel, TargetLabel, TEXT("SUPPRESS"), PrecisionM, Now, Now + 9.0});
            if (!Order.bFromAutonomy)
            {
                SendVoiceOrderResult(Now, Targets[0]->GetCallsign(), true, GridLabel, TEXT(""),
                    TEXT("SUPPRESS"), TEXT(""), Order.Transcript, Order.bSkipReadback);
            }
        }
        else if (!Order.bFromAutonomy)
        {
            bVoiceBannerError = true;
            VoiceBannerText = FString::Printf(TEXT("%s // %s"), *TargetLabel,
                LastReason.IsEmpty() ? TEXT("Cannot suppress that grid") : *LastReason);
            VoiceBannerUntil = Now + 5.5;
            SendVoiceOrderResult(Now, Targets[0]->GetCallsign(), false, GridLabel, TEXT(""),
                TEXT("SUPPRESS"), LastReason, Order.Transcript, Order.bSkipReadback);
        }
        return;
    }

    // Estimate primary threat direction from this grid square toward nearest known OPFOR (defaults east/+X)
    FVector2D ThreatDir(1.0, 0.0);
    double NearestOpforDistSq = 1e18;
    for (const ARiverfrontUnit* Enemy : Units)
    {
        if (!Enemy || !Enemy->IsAlive() || Enemy->IsEmbarked() || Enemy->GetSide() != ERiverfrontSide::Opfor) continue;
        const double DSq = FVector2D::DistSquared(Dest, Enemy->GetGroundPosition());
        if (DSq < NearestOpforDistSq)
        {
            NearestOpforDistSq = DSq;
            ThreatDir = (Enemy->GetGroundPosition() - Dest).GetSafeNormal();
        }
    }
    if (ThreatDir.IsNearlyZero()) ThreatDir = FVector2D(1.0, 0.0);

    // 4-digit Major Grid: resolve spoken terrain feature ("treeline", "house", "wall", "high ground")
    // or pick the optimal cover/tactical position inside the 50m square!
    // 6-digit Minor Grid: move directly to that exact 5m minor grid mark!
    const bool bIsMajorSquare = (PrecisionM >= static_cast<int32>(RiverfrontGridMajorSizeM));
    FString TacticalSpotLabel = bIsMajorSquare ? TEXT("OPTIMAL") : TEXT("PINPOINT MINOR");
    FVector2D ResolvedGoal = Dest;
    FRiverfrontGridSpotResult SpotInfo;
    if (bIsMajorSquare)
    {
        const ARiverfrontUnit* Lead = Targets[0];
        const float LeadClearance = Lead->IsVehicle() ? 1.35f : 0.45f;
        const bool bPreferConc = Lead->IsSniperTeam() || Order.Action == ERiverfrontVoiceAction::StealthMove;
        SpotInfo = ResolveTacticalPointInGridSquare(
            *Environment, CellBounds, Order.Feature, Lead->GetGroundPosition(), ThreatDir,
            LeadClearance, bPreferConc, Lead->IsInfantry());
        ResolvedGoal = SpotInfo.Position;
        TacticalSpotLabel = SpotInfo.ReasonLabel;
    }

    // Movement & tactical intent orders: Move, TakeAndHold, Assault, Bound, StealthMove, Withdraw
    FVector2D AvgCenter = FVector2D::ZeroVector;
    for (const ARiverfrontUnit* U : Targets) AvgCenter += U->GetGroundPosition();
    AvgCenter /= static_cast<double>(Targets.Num());
    const FVector2D Fwd = (ResolvedGoal - AvgCenter).GetSafeNormal();
    const FVector2D Right = Fwd.IsNearlyZero() ? FVector2D(0.0, 1.0) : FVector2D(-Fwd.Y, Fwd.X);

    int32 Accepted = 0;
    FString Refusals;
    ARiverfrontUnit* BoundWait = nullptr;
    for (int32 i = 0; i < Targets.Num(); ++i)
    {
        ARiverfrontUnit* Unit = Targets[i];
        if (Unit->IsMortar() && !Unit->IsMortarPacked())
        {
            Refusals = FString::Printf(TEXT("%s is deployed — undeploy [U] or say \"%s undeploy\" before moving"),
                *Unit->GetCallsign(), *Unit->GetCallsign());
            continue;
        }
        const double Offset = (Targets.Num() > 1) ? (static_cast<double>(i) - 0.5 * (Targets.Num() - 1)) * 10.0 : 0.0;
        FVector2D Goal = ResolvedGoal + Right * Offset;
        if (!Environment->CanMoveTo(Goal, Unit->IsVehicle() ? 1.2f : 0.35f))
        {
            Goal = ResolvedGoal;
        }

        // Apply Phase 3 advance posture BEFORE dispatching movement
        if (Unit->IsInfantry())
        {
            if (Order.Action == ERiverfrontVoiceAction::TakeAndHold)
            {
                const TOptional<ERiverfrontAttackPosture> AdvPosture = ParsePostureToken(Order.PostureName);
                Unit->SetAttackPosture(AdvPosture.IsSet() ? *AdvPosture : ERiverfrontAttackPosture::Tactical, Now);
            }
            else if (Order.Action == ERiverfrontVoiceAction::Assault)
            {
                Unit->SetAttackPosture(ERiverfrontAttackPosture::Aggressive, Now);
            }
            else if (Order.Action == ERiverfrontVoiceAction::Bound)
            {
                Unit->SetAttackPosture(ERiverfrontAttackPosture::Tactical, Now);
            }
            else if (Order.Action == ERiverfrontVoiceAction::StealthMove)
            {
                Unit->SetAttackPosture(ERiverfrontAttackPosture::Stealth, Now);
            }
            else if (Order.Action == ERiverfrontVoiceAction::Withdraw)
            {
                Unit->SetAttackPosture(ERiverfrontAttackPosture::Defensive, Now);
            }
        }

        bool bMoved = false;
        if (Order.Action == ERiverfrontVoiceAction::TakeAndHold || Order.Action == ERiverfrontVoiceAction::Assault)
        {
            bMoved = Unit->IsInfantry() ? Unit->OrderAttackMove(Goal) : Unit->OrderPlayerMove(Goal);
        }
        else if (Order.Action == ERiverfrontVoiceAction::Bound && Unit->IsInfantry())
        {
            bMoved = Unit->OrderBoundMove(Goal);
            if (bMoved)
            {
                if (BoundWait) { BoundWait->PairBoundWith(*Unit); BoundWait = nullptr; }
                else BoundWait = Unit;
            }
        }
        else if (Order.Action == ERiverfrontVoiceAction::Withdraw)
        {
            bMoved = Unit->OrderMove(Goal);
        }
        else if (bIsMajorSquare && Targets.Num() == 1 && SpotInfo.bUseCoverMove && Unit->IsInfantry())
        {
            bMoved = Unit->OrderMoveToCover(Goal, SpotInfo.FacingDir, SpotInfo.bSoftCover);
            if (!bMoved) bMoved = Unit->OrderPlayerMove(Goal);
        }
        else
        {
            bMoved = Unit->OrderPlayerMove(Goal);
        }

        if (bMoved)
        {
            // Phase 3: "Take and hold" arms automatic transition to Defensive posture upon reaching the grid!
            if (Order.Action == ERiverfrontVoiceAction::TakeAndHold && Unit->IsInfantry())
            {
                Unit->SetPendingArrivalPosture(ERiverfrontAttackPosture::Defensive);
            }
            if (Unit->IsMortar())
            {
                CancelMortarMission();
            }
            ++Accepted;
        }
    }

    if (Accepted <= 0)
    {
        bVoiceBannerError = true;
        VoiceBannerText = !Refusals.IsEmpty()
            ? FString::Printf(TEXT("VOICE // %s"), *Refusals)
            : FString::Printf(TEXT("SAY AGAIN // %s cannot route to %s"), *TargetLabel, *GridLabel);
        VoiceBannerUntil = Now + 6.0;
        Notice = VoiceBannerText;
        if (!Order.bFromAutonomy)
        {
            SendVoiceOrderResult(Now, Targets[0]->GetCallsign(), false, GridLabel, TacticalSpotLabel,
                TEXT("MOVE"), Refusals.IsEmpty() ? TEXT("No route to grid") : Refusals, Order.Transcript, Order.bSkipReadback);
        }
        return;
    }

    if (Targets.Num() == 1 && !Order.bFromAutonomy)
    {
        SetSingleSelection(Targets[0]);
    }
    const TCHAR* IntentLabel = TEXT("MOVE");
    switch (Order.Action)
    {
    case ERiverfrontVoiceAction::TakeAndHold: IntentLabel = TEXT("TAKE & HOLD -> DEFENSIVE"); break;
    case ERiverfrontVoiceAction::Assault:     IntentLabel = TEXT("ASSAULT [AGGRESSIVE]"); break;
    case ERiverfrontVoiceAction::Bound:       IntentLabel = TEXT("BOUNDING OVERWATCH"); break;
    case ERiverfrontVoiceAction::StealthMove: IntentLabel = TEXT("STEALTH RECON"); break;
    case ERiverfrontVoiceAction::Withdraw:    IntentLabel = TEXT("FALL BACK"); break;
    default: break;
    }

    const FString FullIntent = FString::Printf(TEXT("%s · %s"), IntentLabel, *TacticalSpotLabel);
    bVoiceBannerError = false;
    VoiceBannerText = FString::Printf(TEXT("%s // %s -> %s [%s]"),
        Order.bFromAutonomy ? TEXT("CORTEX") : TEXT("VOICE"), *TargetLabel, *GridLabel, *FullIntent);
    VoiceBannerUntil = Now + 7.5;
    Notice = VoiceBannerText;
    VoiceMarkers.Add({ResolvedGoal, CellBounds, GridLabel, TargetLabel, FullIntent, PrecisionM, Now, Now + 9.0});
    if (!Order.bFromAutonomy)
    {
        SendVoiceOrderResult(Now, Targets[0]->GetCallsign(), true, GridLabel, TacticalSpotLabel,
            IntentLabel, TEXT(""), Order.Transcript, Order.bSkipReadback);
    }
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_VOICE_ORDER unit=%s grid=%s prec=%dm spot=%s intent=%s x=%.1f y=%.1f"),
        *TargetLabel, *GridLabel, PrecisionM, *TacticalSpotLabel, IntentLabel, ResolvedGoal.X, ResolvedGoal.Y);
}
