#include "RiverfrontGame.h"
#include "RiverfrontGameInternal.h"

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
    case ERiverfrontUnitType::Technical:          return TEXT("technical");
    case ERiverfrontUnitType::TaskForceCommander: return TEXT("tf_commander");
    default:                                      return TEXT("unit");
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

const TCHAR* TacticalRoleTag(const ARiverfrontUnit& Unit)
{
    if (Unit.IsTaskForceCommander()) return TEXT("command_hq");
    if (Unit.IsMortar()) return TEXT("fire_support");
    if (Unit.IsSniperTeam()) return TEXT("recon_overwatch");
    if (Unit.IsVehicle() && !Unit.IsAircraft()) return TEXT("mobile_escort");
    return TEXT("frontline");
}

const TCHAR* CompassAxisLabel(FVector2D Dir)
{
    if (Dir.IsNearlyZero()) return TEXT("east");
    const double Deg = FMath::RadiansToDegrees(FMath::Atan2(Dir.Y, Dir.X)); // +X=East, +Y=North
    const int32 Sector = (FMath::RoundToInt(Deg / 45.0) + 8) % 8;
    static const TCHAR* Labels[8] = {
        TEXT("east"), TEXT("northeast"), TEXT("north"), TEXT("northwest"),
        TEXT("west"), TEXT("southwest"), TEXT("south"), TEXT("southeast")
    };
    return Labels[Sector];
}

int32 TaskForceLeadPriority(const ARiverfrontUnit& Unit)
{
    if (Unit.IsTaskForceCommander()) return 100;
    if (Unit.IsInfantry() && !Unit.IsSniperTeam()) return 40;
    if (Unit.IsVehicle() && !Unit.IsAircraft()) return 30;
    if (Unit.IsSniperTeam()) return 20;
    if (Unit.IsMortar()) return 10;
    return 5;
}

FString NormalizeTaskForceQuery(const FString& Raw)
{
    FString Q = Raw.TrimStartAndEnd().ToUpper();
    Q.ReplaceInline(TEXT("-"), TEXT(" "));
    if (Q.StartsWith(TEXT("TASK FORCE "))) Q.RightChopInline(11);
    else if (Q.StartsWith(TEXT("TF "))) Q.RightChopInline(3);
    while (Q.Contains(TEXT("  "))) Q.ReplaceInline(TEXT("  "), TEXT(" "));
    return Q.TrimStartAndEnd();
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
    if ((QueryUpper.Contains(TEXT("MORTAR")) || QueryUpper.Contains(TEXT("REDLEG")) || QueryUpper.Contains(TEXT("RED LEG"))) && Unit.IsMortar())
    {
        return true;
    }
    if ((QueryUpper.Contains(TEXT("HQ")) || QueryUpper.Contains(TEXT("COMMAND")) || QueryUpper.Contains(TEXT("JTAC"))) && Unit.IsTaskForceCommander())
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
    FVector2D ThreatDir, float Clearance, bool bPreferConcealment, bool bIsInfantry,
    TConstArrayView<FVector2D> AvoidPositions = {}, bool bIsSniper = false,
    TConstArrayView<FVector2D> KnownThreatPts = {})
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

    const FVector2D AimCheckDir = ThreatDir.IsNearlyZero() ? FVector2D(1.0, 0.0) : ThreatDir.GetSafeNormal();
    double BestScore = -1e9;
    auto Consider = [&](FVector2D Pos, double Score, const FString& Label, bool bCoverMove, bool bSoft, bool bMatched)
    {
        // Spread friendly squads cleanly inside the same 50m grid square so sibling infantry never stack on one tree!
        double CrowdPenalty = 0.0;
        for (const FVector2D& OtherPt : AvoidPositions)
        {
            const double D = FVector2D::Distance(Pos, OtherPt);
            if (D < 24.0)
            {
                CrowdPenalty += (24.0 - D) * 9.0;
            }
        }
        // Snipers strongly favor elevated clear prone long-range sightlines directly onto actual known hostiles (or enemy axis)!
        double SniperBonus = 0.0;
        if (bIsSniper)
        {
            if (!KnownThreatPts.IsEmpty())
            {
                int32 VisibleThreats = 0;
                for (const FVector2D& TPt : KnownThreatPts)
                {
                    const double TD = FVector2D::Distance(Pos, TPt);
                    if (TD >= 90.0 && TD <= 435.0 && Env.HasClearShot(Pos, TPt, 0.65, 1.50))
                    {
                        ++VisibleThreats;
                    }
                }
                SniperBonus = (VisibleThreats > 0 ? (115.0 + FMath::Min(VisibleThreats - 1, 3) * 28.0) : -75.0)
                    + (Env.SurfaceZ(Pos) - MeanZ) * 20.0;
            }
            else
            {
                const bool bProneLos = Env.HasClearShot(Pos, Pos + AimCheckDir * 140.0, 0.65, 1.55);
                const bool bLongLos = Env.HasClearShot(Pos, Pos + AimCheckDir * 140.0, 1.35, 1.65);
                SniperBonus = (bProneLos ? 85.0 : (bLongLos ? 35.0 : -55.0)) + (Env.SurfaceZ(Pos) - MeanZ) * 20.0;
            }
        }
        const double FinalScore = Score - CrowdPenalty + SniperBonus;
        if (FinalScore > BestScore)
        {
            BestScore = FinalScore;
            Best.Position = Pos;
            Best.FacingDir = AimCheckDir;
            Best.ReasonLabel = Label;
            Best.bUseCoverMove = bCoverMove && bIsInfantry;
            Best.bSoftCover = bSoft;
            Best.bMatchedFeature = bMatched;
        }
    };

    auto VehicleHasFireLane = [&](FVector2D Spot) -> bool
    {
        if (bIsInfantry) return true;
        return Env.HasClearShot(Spot, Spot + AimCheckDir * 55.0, 2.2, 1.65);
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
                if (!VehicleHasFireLane(Spot)) continue; // Never park a Humvee/Armor turret blinded behind a wall/house/tree!
                const double ElevBonus = (Env.SurfaceZ(Spot) - MeanZ) * 8.0;
                const double CoverVal = (1.0 - Entry.SmallArmsMult) * (bIsInfantry ? 78.0 : 28.0);
                const double DistPenalty = FVector2D::Distance(Spot, Center) * 0.25 + FVector2D::Distance(Spot, UnitPos) * 0.04;
                const bool bSoft = (Entry.Type == ERiverfrontCoverType::TreeTrunk || Entry.Type == ERiverfrontCoverType::FallenTrunk
                    || Entry.Type == ERiverfrontCoverType::NaturalBoulder);
                const FString Tag = bExplicit ? FString(RiverfrontGrid::FeatureLabel(Filter))
                    : FString::Printf(TEXT("OPT: %s"), ARiverfrontEnvironment::CoverTypeLabel(Entry.Type));
                Consider(Spot, 35.0 + CoverVal + ElevBonus - DistPenalty, Tag, true, bSoft, bExplicit);
            }
        }

        // 2. Multi-storey Houses (infantry cover only; never trap vehicles nose-first behind a building wall)
        if (bIsInfantry && (!bExplicit || Filter == ERiverfrontGridFeature::House || Filter == ERiverfrontGridFeature::Cover))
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
                if (!VehicleHasFireLane(Spot)) continue;
                const double ElevBonus = (Env.SurfaceZ(Spot) - MeanZ) * 8.0;
                const double ConcWeight = (bPreferConcealment || bExplicit) ? 98.0 : (bIsInfantry ? 56.0 : 20.0);
                const double ConcVal = (1.0 - Conc.DetectionMult) * ConcWeight;
                const double DistPenalty = FVector2D::Distance(Spot, Center) * 0.22;
                const FString Tag = bExplicit ? FString(RiverfrontGrid::FeatureLabel(Filter))
                    : FString::Printf(TEXT("OPT: %s"), ARiverfrontEnvironment::ConcealmentTypeLabel(Conc.Type));
                Consider(Spot, 26.0 + ConcVal + ElevBonus - DistPenalty, Tag, bIsInfantry, true, bExplicit);
            }
        }

        // 4. Paved Roads (explicitly requested OR natural firing/maneuver lane for vehicles)
        if (Filter == ERiverfrontGridFeature::Road || (!bExplicit && !bIsInfantry))
        {
            for (const FBox2D& Paved : Env.GetPavedAreas())
            {
                if (!SearchBox.Intersect(Paved)) continue;
                const FVector2D Spot(
                    FMath::Clamp(Center.X, Paved.Min.X, Paved.Max.X),
                    FMath::Clamp(Center.Y, Paved.Min.Y, Paved.Max.Y));
                if (!Env.CanMoveTo(Spot, Clearance) || !VehicleHasFireLane(Spot)) continue;
                Consider(Spot, 78.0 - FVector2D::Distance(Spot, Center) * 0.3,
                    Filter == ERiverfrontGridFeature::Road ? TEXT("ROAD") : TEXT("OPT: ROAD OVERWATCH"), false, false, bExplicit);
            }
        }

        // 5. High ground / elevation samples (for HighGround feature, vehicle firing positions, or open-square fallback)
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
                    const bool bClearLane = VehicleHasFireLane(Spot);
                    const double DeltaZ = Env.SurfaceZ(Spot) - MeanZ;
                    const double BaseOpen = (!bIsInfantry && bClearLane) ? 72.0 : 22.0;
                    const double Score = (Filter == ERiverfrontGridFeature::HighGround)
                        ? ((bClearLane ? 70.0 : 35.0) + DeltaZ * 26.0 - FVector2D::Distance(Spot, Center) * 0.12)
                        : (BaseOpen + DeltaZ * 16.0 - FVector2D::Distance(Spot, Center) * 0.18);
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

    const TCHAR* ArtyPhaseStr = TEXT("idle");
    switch (OffMapArtyMission.Phase)
    {
    case EOffMapArtyPhase::CallForFire:        ArtyPhaseStr = TEXT("call_for_fire"); break;
    case EOffMapArtyPhase::Spotting:           ArtyPhaseStr = TEXT("spotting"); break;
    case EOffMapArtyPhase::AwaitingAdjustment: ArtyPhaseStr = TEXT("awaiting_adjustment"); break;
    case EOffMapArtyPhase::AdjustingBarrage1:  ArtyPhaseStr = TEXT("adjusting_barrage_1"); break;
    case EOffMapArtyPhase::Barrage1:           ArtyPhaseStr = TEXT("barrage_1"); break;
    case EOffMapArtyPhase::InterBarragePause:  ArtyPhaseStr = TEXT("inter_barrage_pause"); break;
    case EOffMapArtyPhase::Barrage2:           ArtyPhaseStr = TEXT("barrage_2"); break;
    case EOffMapArtyPhase::AwaitingImpact:     ArtyPhaseStr = TEXT("awaiting_impact"); break;
    default:                                   ArtyPhaseStr = TEXT("idle"); break;
    }
    const FString ArtyTargetGrid = OffMapArtyMission.bIsActive()
        ? RiverfrontGrid::WorldToGrid4(OffMapArtyMission.ActivePoint, Bounds) : FString();
    const FString ArtyTargetGrid6 = OffMapArtyMission.bIsActive()
        ? RiverfrontGrid::WorldToGrid6(OffMapArtyMission.ReferencePoint, Bounds) : FString();
    const FString ArtyPendingGrid = (OffMapArtyMission.bIsActive() && OffMapArtyMission.bHasPendingCorrection)
        ? RiverfrontGrid::WorldToGrid4(OffMapArtyMission.PendingCorrectionPoint, Bounds) : FString();
    const int32 ArtyCdSec = (!OffMapArtyMission.bIsActive() && Now < OffMapArtyMission.CooldownUntil)
        ? FMath::CeilToInt(OffMapArtyMission.CooldownUntil - Now) : 0;
    const FString ArtyObsName = OffMapArtyMission.ObserverUnit.IsValid() ? OffMapArtyMission.ObserverUnit->GetCallsign() : FString();

    const bool bRedlegActive = (MortarMission.Phase != EMortarMissionPhase::Idle);
    const FString RedlegTargetGrid6 = bRedlegActive
        ? RiverfrontGrid::WorldToGrid6(MortarMission.ReferencePoint, Bounds) : FString();
    const FString RedlegObsName = MortarMission.ObserverUnit.IsValid() ? MortarMission.ObserverUnit->GetCallsign() : FString();

    const FRiverfrontTaskForce* TunedTF = GetTunedRadioTaskForce();
    const FString TunedTFName = TunedTF ? TunedTF->Callsign : FString();
    const int32 TunedSlot = TunedTF ? TunedTF->Slot : 0;

    FString Out;
    Out.Reserve(2800);
    Out += FString::Printf(
        TEXT("{\"cmd\":\"%s\",\"map\":\"%s\",\"time\":%.1f,\"paused\":%s,\"autonomy_mode\":\"%s\",\"radio_busy\":%s,\"selected\":\"%s\",\"tuned_tf\":\"%s\",\"tuned_slot\":%d,\"grid_min\":[%d,%d],\"grid_max\":[%d,%d],\"mortar_ammo\":%d,\"redleg_arty\":{\"active\":%s,\"awaiting_adjustment\":%s,\"target_grid6\":\"%s\",\"observer\":\"%s\"},\"offmap_arty\":{\"ready\":%s,\"active\":%s,\"awaiting_adjustment\":%s,\"can_correct\":%s,\"phase\":\"%s\",\"barrage_num\":%d,\"target_grid\":\"%s\",\"target_grid6\":\"%s\",\"pending_grid\":\"%s\",\"observer\":\"%s\",\"cooldown_s\":%d}"),
        CmdName, MapTag, Now,
        bTacticalPaused ? TEXT("true") : TEXT("false"),
        bMissionCommandInitiative ? TEXT("initiative") : TEXT("strict"),
        bRadioBusy ? TEXT("true") : TEXT("false"),
        Selected ? *EscapeJson(Selected->GetCallsign()) : TEXT(""),
        *EscapeJson(TunedTFName), TunedSlot,
        RiverfrontGridOriginMajorEasting, RiverfrontGridOriginMajorNorthing,
        MaxMajE, MaxMajN, MortarAmmo,
        bRedlegActive ? TEXT("true") : TEXT("false"),
        MortarMission.IsAwaitingAdjustment() ? TEXT("true") : TEXT("false"),
        *EscapeJson(RedlegTargetGrid6), *EscapeJson(RedlegObsName),
        HasAvailableOffMapArty() ? TEXT("true") : TEXT("false"),
        OffMapArtyMission.bIsActive() ? TEXT("true") : TEXT("false"),
        OffMapArtyMission.IsAwaitingAdjustment() ? TEXT("true") : TEXT("false"),
        OffMapArtyMission.CanAcceptCorrection() ? TEXT("true") : TEXT("false"),
        ArtyPhaseStr, OffMapArtyMission.BarrageIndex,
        *EscapeJson(ArtyTargetGrid), *EscapeJson(ArtyTargetGrid6),
        *EscapeJson(ArtyPendingGrid), *EscapeJson(ArtyObsName), ArtyCdSec);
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

    // Strictly respect Fog of War: include currently spotted OPFOR + fresh (<=18s) living EnemyIntel contacts
    // so brief 1-second prone/brush LOS blinks never look like "all enemies died"!
    auto ResolveKnownEnemyPos = [&](const ARiverfrontUnit* E, FVector2D& OutPos, bool& bOutSpotted, int32& OutAgeSec) -> bool
    {
        if (!E || !E->IsAlive() || E->IsEmbarked() || E->GetSide() != ERiverfrontSide::Opfor) return false;
        if (IsUnitSpottedForPlayer(*E))
        {
            OutPos = E->GetGroundPosition();
            bOutSpotted = true;
            OutAgeSec = 0;
            return true;
        }
        if (const FRiverfrontIntelContact* Intel = EnemyIntel.Find(E))
        {
            const double Age = Now - Intel->LastSeenAt;
            if (Intel->IsFresh(Now) && Age >= 0.0 && Age <= 18.0)
            {
                OutPos = Intel->LastKnownPos;
                bOutSpotted = false;
                OutAgeSec = FMath::Max(1, FMath::RoundToInt(Age));
                return true;
            }
        }
        return false;
    };

    Out += TEXT("],\"enemies\":[");
    bool bFirstEnemy = true;
    for (const ARiverfrontUnit* E : Units)
    {
        FVector2D Pos = FVector2D::ZeroVector;
        bool bSpottedNow = false;
        int32 AgeSec = 0;
        if (!ResolveKnownEnemyPos(E, Pos, bSpottedNow, AgeSec))
        {
            continue;
        }
        if (!bFirstEnemy) Out += TEXT(",");
        bFirstEnemy = false;
        const int32 HpPct = FMath::Clamp(FMath::RoundToInt(100.0 * E->GetCombat().Health / FMath::Max(1, E->GetCombat().MaxHealth)), 0, 100);
        Out += FString::Printf(
            TEXT("{\"callsign\":\"%s\",\"type\":\"%s\",\"grid4\":\"%s\",\"grid6\":\"%s\",\"hp_pct\":%d,\"in_cover\":%s,\"spotted\":%s,\"age_s\":%d}"),
            *EscapeJson(E->GetCallsign()), UnitTypeTag(E->GetUnitType()),
            *RiverfrontGrid::WorldToGrid4(Pos, Bounds), *RiverfrontGrid::WorldToGrid6(Pos, Bounds),
            HpPct, E->IsInCoverCue(Now) ? TEXT("true") : TEXT("false"),
            bSpottedNow ? TEXT("true") : TEXT("false"), AgeSec);
    }
    Out += TEXT("]");

    // Suspected Enemy Front Axis (strictly Fog of War: spotted -> fresh EnemyIntel -> default East OPFOR sector)
    FVector2D AlliedCentroid = FVector2D::ZeroVector;
    int32 AlliedN = 0;
    for (const ARiverfrontUnit* U : Units)
    {
        if (U && U->IsAlive() && !U->IsEmbarked() && !U->IsAIControlledAsset() && U->GetSide() == ERiverfrontSide::Allied && !U->IsAircraft())
        {
            AlliedCentroid += U->GetGroundPosition();
            ++AlliedN;
        }
    }
    if (AlliedN > 0) AlliedCentroid /= static_cast<double>(AlliedN);
    else AlliedCentroid = Bounds.GetCenter();

    FVector2D EnemyFrontPos = FVector2D::ZeroVector;
    int32 SpottedN = 0;
    for (const ARiverfrontUnit* E : Units)
    {
        if (E && E->IsAlive() && !E->IsEmbarked() && E->GetSide() == ERiverfrontSide::Opfor && IsUnitSpottedForPlayer(*E))
        {
            EnemyFrontPos += E->GetGroundPosition();
            ++SpottedN;
        }
    }
    const TCHAR* IntelBasis = TEXT("expected_sector");
    if (SpottedN > 0)
    {
        EnemyFrontPos /= static_cast<double>(SpottedN);
        IntelBasis = TEXT("spotted");
    }
    else
    {
        int32 LastKnownN = 0;
        for (const auto& Pair : EnemyIntel)
        {
            if (Pair.Value.IsFresh(Now))
            {
                EnemyFrontPos += Pair.Value.LastKnownPos;
                ++LastKnownN;
            }
        }
        if (LastKnownN > 0)
        {
            EnemyFrontPos /= static_cast<double>(LastKnownN);
            IntelBasis = TEXT("last_known");
        }
        else
        {
            EnemyFrontPos = FVector2D(FMath::Lerp(Bounds.Min.X, Bounds.Max.X, 0.80), Bounds.GetCenter().Y);
        }
    }
    const FVector2D FrontDir = (EnemyFrontPos - AlliedCentroid).GetSafeNormal();
    const FVector2D EffectiveFrontDir = FrontDir.IsNearlyZero() ? FVector2D(1.0, 0.0) : FrontDir;
    Out += FString::Printf(
        TEXT(",\"suspected_enemy_front\":{\"axis_dir\":\"%s\",\"rear_dir\":\"%s\",\"front_grid\":\"%s\",\"intel_basis\":\"%s\"}"),
        CompassAxisLabel(EffectiveFrontDir),
        CompassAxisLabel(-EffectiveFrontDir),
        *RiverfrontGrid::WorldToGrid4(EnemyFrontPos, Bounds),
        IntelBasis);

    // Combined-Arms Task Forces (unified with Ctrl+1..9 Control Groups)
    Out += TEXT(",\"task_forces\":[");
    bool bFirstTF = true;
    for (int32 SlotIdx = 0; SlotIdx < 9; ++SlotIdx)
    {
        const FRiverfrontTaskForce& TF = TaskForces[SlotIdx];
        const TArray<ARiverfrontUnit*> Alive = GetTaskForceAliveMembers(TF);
        if (Alive.Num() < 2 && !(TF.bCustomNamed && Alive.Num() >= 1))
        {
            continue;
        }
        if (!bFirstTF) Out += TEXT(",");
        bFirstTF = false;
        const ARiverfrontUnit* Lead = GetTaskForceLeadUnit(TF);
        const FString TFName = TF.Callsign.IsEmpty() ? RiverfrontGrid::DefaultTaskForceCallsign(SlotIdx + 1) : TF.Callsign;
        const FString LeadName = Lead ? Lead->GetCallsign() : Alive[0]->GetCallsign();

        // Gather combined union of living member capabilities
        TArray<FString> Caps;
        for (const ARiverfrontUnit* M : Alive)
        {
            if (M->IsInfantry() && !M->IsSniperTeam())
            {
                Caps.AddUnique(TEXT("assault"));
                Caps.AddUnique(TEXT("suppress"));
                if (M->GetSmokeGrenadeCount() > 0) Caps.AddUnique(TEXT("smoke"));
                if (M->GetAT4Count() > 0) Caps.AddUnique(TEXT("at4"));
            }
            if (M->IsSniperTeam())
            {
                Caps.AddUnique(TEXT("recon_overwatch"));
                Caps.AddUnique(TEXT("precision_fire"));
            }
            if (M->IsMortar())
            {
                if (M->IsMortarDeployed() && MortarAmmo > 0) Caps.AddUnique(TEXT("mortar_fire"));
                Caps.AddUnique(TEXT("mortar_reposition"));
            }
            if (M->IsVehicle() && !M->IsAircraft())
            {
                Caps.AddUnique(TEXT("mobile_firepower"));
            }
        }
        FString CapsJson;
        for (int32 c = 0; c < Caps.Num(); ++c)
        {
            if (c > 0) CapsJson += TEXT(",");
            CapsJson += FString::Printf(TEXT("\"%s\""), *Caps[c]);
        }

        // Compute frontline centroid, force strength, and nearby spotted hostiles for Task Force Commander awareness
        FVector2D FrontCentroid = FVector2D::ZeroVector;
        int32 FrontN = 0;
        FVector2D AllCentroid = FVector2D::ZeroVector;
        int32 TotalHpPct = 0;
        for (const ARiverfrontUnit* M : Alive)
        {
            AllCentroid += M->GetGroundPosition();
            TotalHpPct += FMath::Clamp(FMath::RoundToInt(100.0 * M->GetCombat().Health / FMath::Max(1, M->GetCombat().MaxHealth)), 0, 100);
            if (M->IsInfantry() && !M->IsSniperTeam())
            {
                FrontCentroid += M->GetGroundPosition();
                ++FrontN;
            }
        }
        AllCentroid /= static_cast<double>(Alive.Num());
        if (FrontN > 0) FrontCentroid /= static_cast<double>(FrontN);
        else FrontCentroid = AllCentroid;
        const int32 StrengthPct = TotalHpPct / FMath::Max(1, Alive.Num());
        int32 HostilesNearby = 0;
        for (const ARiverfrontUnit* E : Units)
        {
            FVector2D EPos;
            bool bSpottedNow = false;
            int32 AgeSec = 0;
            if (ResolveKnownEnemyPos(E, EPos, bSpottedNow, AgeSec) && FVector2D::Distance(AllCentroid, EPos) <= 380.0)
            {
                ++HostilesNearby;
            }
        }
        const FString MissionGrid = TF.bHasMission ? RiverfrontGrid::WorldToGrid4(TF.MissionAnchor, Bounds) : FString();

        Out += FString::Printf(
            TEXT("{\"slot\":%d,\"callsign\":\"%s\",\"lead_unit\":\"%s\",\"mission\":\"%s\",\"mission_grid\":\"%s\",\"strength_pct\":%d,\"hostiles_nearby\":%d,\"mortar_firing\":%s,\"capabilities\":[%s],\"members\":["),
            SlotIdx + 1, *EscapeJson(TFName),
            *EscapeJson(LeadName), *EscapeJson(TF.MissionSummary), *EscapeJson(MissionGrid),
            StrengthPct, HostilesNearby, (MortarMission.Phase != EMortarMissionPhase::Idle) ? TEXT("true") : TEXT("false"), *CapsJson);
        for (int32 m = 0; m < Alive.Num(); ++m)
        {
            const ARiverfrontUnit* M = Alive[m];
            if (m > 0) Out += TEXT(",");
            const FVector2D MPos = M->GetGroundPosition();
            const int32 HpPct = FMath::Clamp(FMath::RoundToInt(100.0 * M->GetCombat().Health / FMath::Max(1, M->GetCombat().MaxHealth)), 0, 100);
            double NearestThreatM = 9999.0;
            FString NearestThreatGrid;
            FString NearestThreatCall;
            bool bHasDirectLos = false;
            for (const ARiverfrontUnit* E : Units)
            {
                FVector2D EPos;
                bool bSpottedNow = false;
                int32 AgeSec = 0;
                if (!ResolveKnownEnemyPos(E, EPos, bSpottedNow, AgeSec)) continue;
                const double D = FVector2D::Distance(MPos, EPos);
                if (D < NearestThreatM)
                {
                    NearestThreatM = D;
                    NearestThreatGrid = RiverfrontGrid::WorldToGrid4(EPos, Bounds);
                    NearestThreatCall = E->GetCallsign();
                }
                if (!bHasDirectLos && bSpottedNow && PersonallySpots(*M, *E) && M->CanDirectFire(*E))
                {
                    bHasDirectLos = true;
                }
            }
            const bool bSupport = M->IsMortar() || M->IsSniperTeam() || M->IsTaskForceCommander();
            const double ThreatDistM = M->IsSniperTeam() ? 125.0 : 130.0;
            const bool bThreatened = (bSupport && (NearestThreatM <= ThreatDistM || M->IsSuppressed(Now) || M->IsPinned(Now)))
                || (!bSupport && (M->IsPinned(Now) || NearestThreatM <= 65.0));
            const bool bMemberCombat = (M->GetEffectiveEngagementTarget() != nullptr) || M->IsRecentlyFiring(Now);
            const int32 DistFrontM = FMath::RoundToInt(FVector2D::Distance(MPos, FrontCentroid));
            const int32 DistObjM = TF.bHasMission ? FMath::RoundToInt(FVector2D::Distance(MPos, TF.MissionAnchor)) : -1;
            Out += FString::Printf(
                TEXT("{\"callsign\":\"%s\",\"role\":\"%s\",\"type\":\"%s\",\"grid4\":\"%s\",\"hp_pct\":%d,\"wia\":%d,\"suppressed\":%s,\"pinned\":%s,\"moving\":%s,\"in_combat\":%s,\"firing\":%s,\"has_los\":%s,\"mortar_state\":\"%s\",\"threatened\":%s,\"nearest_threat\":\"%s\",\"nearest_threat_grid\":\"%s\",\"nearest_threat_m\":%d,\"dist_to_front_m\":%d,\"dist_to_obj_m\":%d,\"doctrine\":\"%s\",\"leash_m\":%d}"),
                *EscapeJson(M->GetCallsign()), TacticalRoleTag(*M), UnitTypeTag(M->GetUnitType()),
                *RiverfrontGrid::WorldToGrid4(MPos, Bounds), HpPct,
                M->IsInfantry() ? (M->GetIncapacitatedSoldierCount() + M->GetWoundedSoldierCount()) : 0,
                M->IsSuppressed(Now) ? TEXT("true") : TEXT("false"),
                M->IsPinned(Now) ? TEXT("true") : TEXT("false"),
                M->IsMoving() ? TEXT("true") : TEXT("false"),
                bMemberCombat ? TEXT("true") : TEXT("false"),
                M->IsRecentlyFiring(Now) ? TEXT("true") : TEXT("false"),
                bHasDirectLos ? TEXT("true") : TEXT("false"),
                M->IsMortar() ? MortarStateTag(M->GetMortarDeployState()) : TEXT(""),
                bThreatened ? TEXT("true") : TEXT("false"),
                *EscapeJson(NearestThreatCall), *EscapeJson(NearestThreatGrid),
                NearestThreatM < 9000.0 ? FMath::RoundToInt(NearestThreatM) : -1,
                DistFrontM, DistObjM,
                *EscapeJson(M->GetTacticalConstraints().DoctrineName),
                FMath::RoundToInt(M->GetTacticalConstraints().LeashRadiusM));
        }
        Out += TEXT("]}");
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

void ARiverfrontController::SendUnitFieldReport(double Now, const ARiverfrontUnit& Unit, const TCHAR* Kind,
    const FString& Detail, const FString& TargetGrid, int32 DistM)
{
    if (!Environment || !IsVoiceDaemonConnected(Now))
    {
        return;
    }
    const FRiverfrontTaskForce* TF = FindTaskForceForUnit(Unit);
    if (!TF)
    {
        return; // Internal field reports belong to a Task Force tactical net
    }
    const FString UnitGrid = RiverfrontGrid::WorldToGrid4(Unit.GetGroundPosition(), Environment->GetPlayableBounds());
    const FString Extra = FString::Printf(
        TEXT("\"task_force\":\"%s\",\"slot\":%d,\"unit\":\"%s\",\"unit_grid\":\"%s\",\"kind\":\"%s\",\"detail\":\"%s\",\"target_grid\":\"%s\",\"dist_m\":%d"),
        *EscapeJson(TF->Callsign), TF->Slot, *EscapeJson(Unit.GetCallsign()), *EscapeJson(UnitGrid),
        Kind, *EscapeJson(Detail), *EscapeJson(TargetGrid), DistM);
    SendVoiceDaemonJson(BuildBattlefieldStateJson(Now, TEXT("unit_field_report"), Extra));
}

const FRiverfrontTaskForce* ARiverfrontController::GetTunedRadioTaskForce() const
{
    if (TunedRadioChannelSlot < 1 || TunedRadioChannelSlot > 9)
    {
        return nullptr;
    }
    return GetTaskForceBySlot(TunedRadioChannelSlot);
}

FString ARiverfrontController::GetTunedRadioChannelLabel() const
{
    if (const FRiverfrontTaskForce* TF = GetTunedRadioTaskForce())
    {
        return FString::Printf(TEXT("CH %d: %s NET"), TF->Slot, *TF->Callsign);
    }
    return TEXT("CH 0: CMD NET");
}

void ARiverfrontController::SetTunedRadioChannelSlot(int32 NewSlot)
{
    const int32 Clamped = (NewSlot >= 1 && NewSlot <= 9 && GetTaskForceBySlot(NewSlot) != nullptr) ? NewSlot : 0;
    if (Clamped == TunedRadioChannelSlot)
    {
        return;
    }
    TunedRadioChannelSlot = Clamped;
    const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
    if (Environment && IsVoiceDaemonConnected(Now))
    {
        const FRiverfrontTaskForce* TF = GetTunedRadioTaskForce();
        const FString Extra = FString::Printf(
            TEXT("\"tuned_tf\":\"%s\",\"tuned_slot\":%d"),
            TF ? *EscapeJson(TF->Callsign) : TEXT(""), TF ? TF->Slot : 0);
        SendVoiceDaemonJson(FString::Printf(TEXT("{\"cmd\":\"channel_sync\",%s}"), *Extra));
    }
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_RADIO_CHANNEL slot=%d label=%s"),
        TunedRadioChannelSlot, *GetTunedRadioChannelLabel());
}

void ARiverfrontController::SyncTunedRadioChannelFromSelection()
{
    if (const FRiverfrontTaskForce* ExactTF = FindActiveTaskForceForSelection())
    {
        SetTunedRadioChannelSlot(ExactTF->Slot);
        return;
    }
    if (Selected && Selected->IsAlive() && Selected->GetSide() == ERiverfrontSide::Allied)
    {
        if (const FRiverfrontTaskForce* MemberTF = FindTaskForceForUnit(*Selected))
        {
            SetTunedRadioChannelSlot(MemberTF->Slot);
        }
        else
        {
            // Selecting an independent non-TF unit tunes back to Command Net (mutes unrelated TF internal nets)
            SetTunedRadioChannelSlot(0);
        }
        return;
    }
    // Clicking empty terrain preserves current tuned TF channel if that TF is still alive
    if (TunedRadioChannelSlot > 0 && GetTaskForceBySlot(TunedRadioChannelSlot) == nullptr)
    {
        SetTunedRadioChannelSlot(0);
    }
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

    // 1. Task Force Combined-Arms Triggers (ALWAYS full initiative inside Task Forces regardless of [F9]!)
    auto EmitTaskForceTrigger = [&](const FRiverfrontTaskForce& TF, const FString& LeadUnit,
        const TCHAR* TriggerKind, const FString& Detail, const FString& ExtraBody = FString())
    {
        FString Extra = FString::Printf(
            TEXT("\"unit\":\"%s\",\"task_force\":\"%s\",\"force_initiative\":true,\"trigger\":\"%s\",\"detail\":\"%s\""),
            *EscapeJson(LeadUnit), *EscapeJson(TF.Callsign), TriggerKind, *EscapeJson(Detail));
        if (!ExtraBody.IsEmpty())
        {
            Extra += TEXT(",");
            Extra += ExtraBody;
        }
        SendVoiceDaemonJson(BuildBattlefieldStateJson(Now, TEXT("tactical_trigger"), Extra));
    };

    for (int32 SlotIdx = 0; SlotIdx < 9; ++SlotIdx)
    {
        FRiverfrontTaskForce& TF = TaskForces[SlotIdx];
        const TArray<ARiverfrontUnit*> Alive = GetTaskForceAliveMembers(TF);
        if (Alive.Num() < 2) continue;
        const ARiverfrontUnit* CmdHQ = GetTaskForceCommanderUnit(TF);
        if (!CmdHQ) continue; // Autonomous Task Force command requires a living Task Force Commander (HQ) unit!
        const ARiverfrontUnit* Lead = GetTaskForceLeadUnit(TF);
        const FString LeadName = Lead ? Lead->GetCallsign() : Alive[0]->GetCallsign();

        bool bHasSupport = false;
        bool bInContact = false;
        bool bMortarNeedsAction = false;
        bool bAnyFrontMoving = false;
        FVector2D FrontCentroid = FVector2D::ZeroVector;
        int32 FrontCount = 0;
        FVector2D AllCentroid = FVector2D::ZeroVector;
        for (const ARiverfrontUnit* M : Alive)
        {
            AllCentroid += M->GetGroundPosition();
            if (M->IsMortar() || M->IsSniperTeam() || M->IsTaskForceCommander()) bHasSupport = true;
            if (M->IsInfantry() && !M->IsSniperTeam() && !M->IsTaskForceCommander())
            {
                FrontCentroid += M->GetGroundPosition();
                ++FrontCount;
                if (M->IsMoving()) bAnyFrontMoving = true;
            }
            if (M->GetEffectiveEngagementTarget() != nullptr || M->IsRecentlyFiring(Now) || M->IsSuppressed(Now) || M->IsPinned(Now))
            {
                bInContact = true;
            }
        }
        AllCentroid /= static_cast<double>(Alive.Num());
        if (FrontCount > 0) FrontCentroid /= static_cast<double>(FrontCount);
        else FrontCentroid = AllCentroid;

        auto ResolveRecentHostilePos = [&](const ARiverfrontUnit* E, FVector2D& OutPos) -> bool
        {
            if (!E || !E->IsAlive() || E->IsEmbarked() || E->GetSide() != ERiverfrontSide::Opfor) return false;
            if (IsUnitSpottedForPlayer(*E))
            {
                OutPos = E->GetGroundPosition();
                return true;
            }
            if (const FRiverfrontIntelContact* Intel = EnemyIntel.Find(E))
            {
                const double Age = Now - Intel->LastSeenAt;
                if (Intel->IsFresh(Now) && Age >= 0.0 && Age <= 15.0)
                {
                    OutPos = Intel->LastKnownPos;
                    return true;
                }
            }
            return false;
        };

        int32 NearbySpottedHostiles = 0;
        for (const ARiverfrontUnit* E : Units)
        {
            FVector2D EPos;
            if (ResolveRecentHostilePos(E, EPos) && FVector2D::Distance(AllCentroid, EPos) <= 380.0)
            {
                ++NearbySpottedHostiles;
            }
        }
        if (NearbySpottedHostiles > 0) bInContact = true;

        // 1-pre. Initial Contact Radio Reports (rising-edge per hostile per Task Force -> zero LLM cost, truthful unit->commander report!)
        if ((Now - TF.LastContactReportAt) >= 10.0)
        {
            TArray<const ARiverfrontUnit*, TInlineAllocator<6>> NewContacts;
            const ARiverfrontUnit* PrimarySpotter = nullptr;
            const ARiverfrontUnit* PrimaryEnemy = nullptr;
            double BestSpotterScore = -1e9;
            for (const ARiverfrontUnit* E : Units)
            {
                if (!E || !E->IsAlive() || E->IsEmbarked() || E->GetSide() != ERiverfrontSide::Opfor
                    || !IsUnitSpottedForPlayer(*E) || TF.ReportedContacts.Contains(E))
                {
                    continue;
                }
                const ARiverfrontUnit* SpotterForE = nullptr;
                double BestMScore = -1e9;
                for (const ARiverfrontUnit* M : Alive)
                {
                    if (!PersonallySpots(*M, *E)) continue;
                    const double D = FVector2D::Distance(M->GetGroundPosition(), E->GetGroundPosition());
                    double Sc = -D;
                    if (M->IsSniperTeam()) Sc += 120.0; // Recon/sniper spotters take priority calling distant initial contacts
                    else if (!M->IsTaskForceCommander()) Sc += 35.0; // Forward squads report contact to HQ
                    if (Sc > BestMScore) { BestMScore = Sc; SpotterForE = M; }
                }
                if (SpotterForE)
                {
                    NewContacts.Add(E);
                    if (BestMScore > BestSpotterScore)
                    {
                        BestSpotterScore = BestMScore;
                        PrimarySpotter = SpotterForE;
                        PrimaryEnemy = E;
                    }
                }
            }
            if (PrimarySpotter && PrimaryEnemy)
            {
                for (const ARiverfrontUnit* NewE : NewContacts)
                {
                    TF.ReportedContacts.Add(NewE);
                }
                TF.LastContactReportAt = Now;
                const FVector2D EPos = PrimaryEnemy->GetGroundPosition();
                const FVector2D SPos = PrimarySpotter->GetGroundPosition();
                const int32 DistM = FMath::RoundToInt(FVector2D::Distance(SPos, EPos));
                const FVector2D Dir = (EPos - SPos).GetSafeNormal();
                const TCHAR* Bearing = CompassAxisLabel(Dir.IsNearlyZero() ? FVector2D(1.0, 0.0) : Dir);
                const FString EGrid = RiverfrontGrid::WorldToGrid4(EPos, Bounds);
                const FString Extra = FString::Printf(
                    TEXT("\"task_force\":\"%s\",\"slot\":%d,\"spotter\":\"%s\",\"enemy_callsign\":\"%s\",\"enemy_type\":\"%s\",\"enemy_grid\":\"%s\",\"dist_m\":%d,\"bearing\":\"%s\",\"count\":%d,\"in_cover\":%s"),
                    *EscapeJson(TF.Callsign), TF.Slot, *EscapeJson(PrimarySpotter->GetCallsign()),
                    *EscapeJson(PrimaryEnemy->GetCallsign()), UnitTypeTag(PrimaryEnemy->GetUnitType()),
                    *EscapeJson(EGrid), DistM, Bearing, NewContacts.Num(),
                    PrimaryEnemy->IsInCoverCue(Now) ? TEXT("true") : TEXT("false"));
                SendVoiceDaemonJson(BuildBattlefieldStateJson(Now, TEXT("unit_contact_report"), Extra));
                UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_TF_INITIAL_CONTACT tf=%s spotter=%s enemy=%s(%s) grid=%s dist=%dm count=%d"),
                    *TF.Callsign, *PrimarySpotter->GetCallsign(), *PrimaryEnemy->GetCallsign(),
                    UnitTypeTag(PrimaryEnemy->GetUnitType()), *EGrid, DistM, NewContacts.Num());
            }
        }

        for (const ARiverfrontUnit* M : Alive)
        {
            const TWeakObjectPtr<const ARiverfrontUnit> MKey(M);
            // 1a. Threatened support or HQ command asset (Mortar, SniperTeam, or Task Force Commander under fire or enemy within 125-130m)
            if (M->IsMortar() || M->IsSniperTeam() || M->IsTaskForceCommander())
            {
                double BestD = 9999.0;
                FVector2D ClosestPos = FVector2D::ZeroVector;
                const ARiverfrontUnit* ClosestEnemy = nullptr;
                for (const ARiverfrontUnit* E : Units)
                {
                    FVector2D EPos;
                    if (!ResolveRecentHostilePos(E, EPos)) continue;
                    const double D = FVector2D::Distance(M->GetGroundPosition(), EPos);
                    if (D < BestD) { BestD = D; ClosestEnemy = E; ClosestPos = EPos; }
                }
                const double ThreatLim = M->IsSniperTeam() ? 125.0 : 130.0;
                const bool bThreatNow = (ClosestEnemy && BestD <= ThreatLim) || M->IsSuppressed(Now) || M->IsPinned(Now);
                const bool bWasThreat = LastTriggerSupportThreat.FindRef(MKey);
                if (!bThreatNow)
                {
                    LastTriggerSupportThreat.Add(MKey, false);
                }
                else if (!bWasThreat && (Now - TF.LastSupportThreatAt) >= 20.0)
                {
                    // Only latch rising edge once cooldown permits emission so threatened snipers during HQ's cooldown are NEVER swallowed!
                    LastTriggerSupportThreat.Add(MKey, true);
                    TF.LastSupportThreatAt = Now;
                    const FString ThreatGrid = ClosestEnemy
                        ? RiverfrontGrid::WorldToGrid4(ClosestPos, Bounds)
                        : RiverfrontGrid::WorldToGrid4(M->GetGroundPosition(), Bounds);
                    const FString ThreatName = ClosestEnemy ? ClosestEnemy->GetCallsign() : TEXT("hostiles");
                    EmitTaskForceTrigger(TF, LeadName, TEXT("tf_support_threatened"),
                        FString::Printf(TEXT("Support asset %s at AB %s threatened by %s at AB %s (%.0fm) — escort must screen/intercept!"),
                            *M->GetCallsign(), *RiverfrontGrid::WorldToGrid4(M->GetGroundPosition(), Bounds),
                            *ThreatName, *ThreatGrid, BestD < 9000.0 ? BestD : 120.0),
                        FString::Printf(TEXT("\"threatened_support\":\"%s\",\"threat_grid\":\"%s\",\"threat_dist_m\":%d"),
                            *EscapeJson(M->GetCallsign()), *EscapeJson(ThreatGrid), BestD < 9000.0 ? FMath::RoundToInt(BestD) : 120));
                    return;
                }
            }

            // 1b. Attached Mortar lifecycle transitions (Packed after undeploy -> move rear; Arrived rear -> deploy!)
            if (M->IsMortar())
            {
                const EMortarDeployState CurDep = M->GetMortarDeployState();
                const bool bHadPrevDep = LastTriggerMortarDeploy.Contains(MKey);
                const EMortarDeployState PrevDep = bHadPrevDep ? LastTriggerMortarDeploy[MKey] : CurDep;
                LastTriggerMortarDeploy.Add(MKey, CurDep);
                if (bHadPrevDep && PrevDep == EMortarDeployState::Undeploying && CurDep == EMortarDeployState::Packed)
                {
                    EmitTaskForceTrigger(TF, LeadName, TEXT("tf_mortar_packed"),
                        FString::Printf(TEXT("%s finished packing at AB %s during mission '%s' — move mortar behind frontline infantry"),
                            *M->GetCallsign(), *RiverfrontGrid::WorldToGrid4(M->GetGroundPosition(), Bounds), *TF.MissionSummary));
                    return;
                }

                const bool bMovingNow = M->IsMoving();
                const bool bWasMoving = LastTriggerMortarMoving.FindRef(MKey);
                LastTriggerMortarMoving.Add(MKey, bMovingNow);
                if (bWasMoving && !bMovingNow && CurDep == EMortarDeployState::Packed)
                {
                    EmitTaskForceTrigger(TF, LeadName, TEXT("tf_mortar_arrived_rear"),
                        FString::Printf(TEXT("%s reached rear support grid AB %s during mission '%s' — deploy tubes to support frontline"),
                            *M->GetCallsign(), *RiverfrontGrid::WorldToGrid4(M->GetGroundPosition(), Bounds), *TF.MissionSummary));
                    return;
                }

                const double MortarDistFront = FVector2D::Distance(M->GetGroundPosition(), FrontCentroid);
                const bool bMortarBusy = (MortarMission.Phase != EMortarMissionPhase::Idle);
                if ((CurDep == EMortarDeployState::Deployed && !bMortarBusy && MortarDistFront > 220.0)
                    || (CurDep == EMortarDeployState::Packed && !bMovingNow))
                {
                    bMortarNeedsAction = true;
                }
            }

            // 1c. Frontline infantry pinned or taking WIA while Task Force has organic mortar/sniper support!
            if (bHasSupport && M->IsInfantry() && !M->IsSniperTeam())
            {
                const bool bPinnedNow = M->IsPinned(Now);
                const bool bWasPinned = LastTriggerPinned.FindRef(MKey);
                const int32 WiaNow = M->GetIncapacitatedSoldierCount() + M->GetWoundedSoldierCount();
                const int32 WiaPrev = LastTriggerWia.FindRef(MKey);
                if ((bPinnedNow && !bWasPinned) || (WiaNow > WiaPrev))
                {
                    LastTriggerPinned.Add(MKey, bPinnedNow);
                    LastTriggerWia.Add(MKey, WiaNow);
                    const ARiverfrontUnit* Engaged = M->GetEffectiveEngagementTarget();
                    const FString ThreatGrid = (Engaged && Engaged->IsAlive() && IsUnitSpottedForPlayer(*Engaged))
                        ? RiverfrontGrid::WorldToGrid4(Engaged->GetGroundPosition(), Bounds) : FString();
                    EmitTaskForceTrigger(TF, LeadName, TEXT("tf_frontline_needs_support"),
                        FString::Printf(TEXT("%s %s at AB %s — utilize attached Task Force fire support%s"),
                            *M->GetCallsign(), bPinnedNow ? TEXT("pinned under heavy fire") : TEXT("taking casualties"),
                            *RiverfrontGrid::WorldToGrid4(M->GetGroundPosition(), Bounds),
                            ThreatGrid.IsEmpty() ? TEXT("") : *FString::Printf(TEXT(" on AB %s"), *ThreatGrid)));
                    return;
                }
            }
        }

        // 1c-bis. Spotting complete (2 rounds splashed) -> Task Force Commander immediately evaluates FFE vs OT adjustment!
        if (OffMapArtyMission.IsAwaitingAdjustment() && OffMapArtyMission.bFromAutonomy
            && OffMapArtyMission.Id != LastTriggerArtySpotMissionId)
        {
            LastTriggerArtySpotMissionId = OffMapArtyMission.Id;
            const FString ArtyGrid6 = RiverfrontGrid::WorldToGrid6(OffMapArtyMission.ReferencePoint, Bounds);
            EmitTaskForceTrigger(TF, LeadName, TEXT("tf_arty_spotting_complete"),
                FString::Printf(TEXT("Steel Rain 2 spotting rounds splashed on AB %s — call artillery_ffe (no adjust) or artillery_adjust onto surviving hostiles!"),
                    *ArtyGrid6));
            return;
        }
        if (MortarMission.IsAwaitingAdjustment() && MortarMission.bFromAutonomy
            && MortarMission.Id != LastTriggerMortarSpotMissionId)
        {
            LastTriggerMortarSpotMissionId = MortarMission.Id;
            const FString MortarGrid6 = RiverfrontGrid::WorldToGrid6(MortarMission.ReferencePoint, Bounds);
            EmitTaskForceTrigger(TF, LeadName, TEXT("tf_mortar_spotting_complete"),
                FString::Printf(TEXT("Redleg 2 spotting rounds splashed on AB %s — call mortar_ffe (no adjust) or mortar_adjust onto surviving hostiles!"),
                    *MortarGrid6));
            return;
        }

        // 1c-ter. Off-map Heavy Artillery ("Steel Rain") inter-barrage correction window:
        // Notify active Task Force Commander once Barrage 1 finishes splashing so it can shift Barrage 2 onto surviving/moved hostiles!
        if (OffMapArtyMission.Phase == EOffMapArtyPhase::InterBarragePause
            && OffMapArtyMission.PhaseResumeAt > 0.0
            && !OffMapArtyMission.bHasPendingCorrection
            && OffMapArtyMission.Id != LastTriggerArtyAdjustMissionId
            && NearbySpottedHostiles > 0)
        {
            LastTriggerArtyAdjustMissionId = OffMapArtyMission.Id;
            const FString ArtyGrid = RiverfrontGrid::WorldToGrid4(OffMapArtyMission.ActivePoint, Bounds);
            EmitTaskForceTrigger(TF, LeadName, TEXT("tf_arty_adjust_window"),
                FString::Printf(TEXT("Steel Rain Barrage 1 splashed on AB %s — Barrage 2 (6x 155mm) ready in %.0fs; shift fire onto surviving/repositioned hostiles if needed!"),
                    *ArtyGrid, FMath::Max(1.0, OffMapArtyMission.PhaseResumeAt - Now)));
            return;
        }

        // Complete mission cleanly once frontline reaches the objective square (~68m tolerance) and area is clear!
        if (TF.bHasMission && !bInContact && NearbySpottedHostiles == 0 && !bMortarNeedsAction
            && FVector2D::Distance(FrontCentroid, TF.MissionAnchor) <= 68.0)
        {
            TF.bHasMission = false;
            TF.MissionSummary.Reset();
            TF.NextCommanderEvalAt = 0.0;
        }

        // 1d. Ongoing Task Force Commander Tactical OODA Loop (flank, reposition Humvee/Sniper/Mortar/HQ, press attack, or withdraw!)
        // Skip uncontested battle evals while frontline squads are cleanly marching to the General's objective!
        const bool bUncontestedMarch = !bInContact && NearbySpottedHostiles == 0 && !bMortarNeedsAction && bAnyFrontMoving;
        const bool bMissionUnfinished = TF.bHasMission && !bUncontestedMarch && FVector2D::Distance(FrontCentroid, TF.MissionAnchor) > 68.0;
        if (bInContact || bMortarNeedsAction || bMissionUnfinished)
        {
            if (TF.NextCommanderEvalAt <= 0.0)
            {
                TF.NextCommanderEvalAt = Now + 8.0;
            }
            else if (Now >= TF.NextCommanderEvalAt)
            {
                TF.NextCommanderEvalAt = Now + 16.0;
                ++TF.CommanderEvalCount;
                EmitTaskForceTrigger(TF, LeadName, TEXT("tf_battle_eval"),
                    FString::Printf(TEXT("Commander tactical reassessment #%d: hostiles_nearby=%d, mission='%s', mortar_action=%s"),
                        TF.CommanderEvalCount, NearbySpottedHostiles, *TF.MissionSummary,
                        bMortarNeedsAction ? TEXT("needed") : TEXT("ok")));
                return;
            }
        }
        else
        {
            TF.NextCommanderEvalAt = 0.0;
        }
    }

    // 2. Standard individual-squad triggers (governed by [F9] Initiative vs Strict)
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

void ARiverfrontController::ToggleDynamicVocalDialogue()
{
    bDynamicVocalDialogue = !bDynamicVocalDialogue;
    bDynamicDialogueSyncedToDaemon = true;
    Notice = bDynamicVocalDialogue
        ? TEXT("DYNAMIC DIALOGUE [F10]: ON — live Qwen3-4B situational scripts + live Qwen3-TTS voices")
        : TEXT("DYNAMIC DIALOGUE [F10]: FAST MODE — instant pre-baked unit acks + low-GPU radio");
    const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
    if (IsVoiceDaemonConnected(Now))
    {
        SendVoiceDaemonJson(FString::Printf(
            TEXT("{\"cmd\":\"dialogue_mode\",\"dynamic\":%s}"),
            bDynamicVocalDialogue ? TEXT("true") : TEXT("false")));
    }
    UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_DYNAMIC_DIALOGUE enabled=%d"), bDynamicVocalDialogue ? 1 : 0);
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
    RadioLog.RemoveAll([Now](const FRiverfrontRadioLogEntry& E) { return Now >= E.ExpiresAt; });
    if (Now >= NextVoicePingAt)
    {
        NextVoicePingAt = Now + 3.0;
        SendVoiceDaemonPacket("{\"cmd\":\"ping\"}");
    }
    if (Environment && IsVoiceDaemonConnected(Now) && Now >= NextVoiceStateSyncAt)
    {
        NextVoiceStateSyncAt = Now + 1.0;
        if (!bDynamicDialogueSyncedToDaemon && FParse::Param(FCommandLine::Get(), TEXT("RiverfrontDynamicDialogue")))
        {
            bDynamicVocalDialogue = true;
            bDynamicDialogueSyncedToDaemon = true;
            SendVoiceDaemonPacket("{\"cmd\":\"dialogue_mode\",\"dynamic\":true}");
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_DYNAMIC_DIALOGUE enabled=1 source=cli"));
        }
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

            FRiverfrontRadioLogEntry Entry;
            Entry.Channel = Order.RadioChannel.ToUpper();
            Entry.Speaker = Speaker;
            Entry.Caption = Order.RadioCaption;
            Entry.NetTag = Order.RadioNetTag.IsEmpty()
                ? (Entry.Channel.IsEmpty() ? TEXT("CMD") : TEXT("TF"))
                : Order.RadioNetTag.ToUpper();
            Entry.ExpiresAt = Now + FMath::Max(Order.RadioDuration + 5.0, 12.0);
            Entry.bUrgent = Order.bRadioUrgent;
            RadioLog.Add(MoveTemp(Entry));
            while (RadioLog.Num() > 4)
            {
                RadioLog.RemoveAt(0);
            }
        }
        return;
    }
    if (Order.Action == ERiverfrontVoiceAction::Status)
    {
        if (Order.bHasDynamicDialogue)
        {
            bDynamicVocalDialogue = Order.bDynamicDialogue;
            bDynamicDialogueSyncedToDaemon = true;
        }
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
        // Only update Task Force mission summary & anchor on commander-issued orders (never let Cortex maneuvers overwrite the General's objective!)
        if (!Order.bFromAutonomy && !Order.TaskForceCallsign.IsEmpty())
        {
            if (FRiverfrontTaskForce* TF = FindTaskForceByCallsign(Order.TaskForceCallsign))
            {
                if (!Order.MissionSummary.IsEmpty())
                {
                    TF->MissionSummary = Order.MissionSummary;
                    TF->bHasMission = true;
                }
                else if (!Order.Transcript.IsEmpty())
                {
                    TF->MissionSummary = Order.Transcript.Left(42);
                    TF->bHasMission = true;
                }
                if (!TF->bHasMission)
                {
                    for (const FRiverfrontVoiceOrder& Child : Order.BatchOrders)
                    {
                        FVector2D AnchorPt;
                        int32 AnchorPrec = 50;
                        if (Child.bHasGrid && Environment && RiverfrontGrid::GridToWorld(Child.GridRaw, Environment->GetPlayableBounds(), AnchorPt, AnchorPrec))
                        {
                            TF->MissionAnchor = AnchorPt;
                            TF->bHasMission = true;
                            break;
                        }
                    }
                }
            }
        }
        for (const FRiverfrontVoiceOrder& Child : Order.BatchOrders)
        {
            ExecuteVoiceOrder(Child, Now);
        }
        return;
    }
    if (Order.Action == ERiverfrontVoiceAction::FormTaskForce)
    {
        TArray<ARiverfrontUnit*> Members;
        for (const FString& MQuery : Order.MemberCallsigns)
        {
            const FString MUpper = MQuery.TrimStartAndEnd().ToUpper();
            for (ARiverfrontUnit* Unit : Units)
            {
                if (Unit && Unit->IsAlive() && !Unit->IsEmbarked() && !Unit->IsAIControlledAsset()
                    && Unit->GetSide() == ERiverfrontSide::Allied && MatchUnitCallsign(*Unit, MUpper))
                {
                    Members.AddUnique(Unit);
                    break;
                }
            }
        }
        if (Members.IsEmpty())
        {
            PruneInvalidSelections();
            for (ARiverfrontUnit* Unit : SelectedUnits)
            {
                if (Unit && Unit->IsAlive() && !Unit->IsEmbarked() && !Unit->IsAIControlledAsset()
                    && Unit->GetSide() == ERiverfrontSide::Allied)
                {
                    Members.AddUnique(Unit);
                }
            }
        }
        int32 TargetSlot = Order.TaskForceSlot;
        if (TargetSlot <= 0 && !Order.Callsign.IsEmpty())
        {
            if (FRiverfrontTaskForce* Existing = FindTaskForceByCallsign(Order.Callsign))
            {
                TargetSlot = Existing->Slot;
            }
        }
        if (TargetSlot <= 0)
        {
            // Check if current selection already matches a slot (e.g. "rename group to Delta 4")
            if (const FRiverfrontTaskForce* ActiveSel = FindActiveTaskForceForSelection())
            {
                TargetSlot = ActiveSel->Slot;
            }
        }
        if (TargetSlot <= 0)
        {
            for (int32 i = 0; i < 9; ++i)
            {
                if (GetTaskForceAliveMembers(TaskForces[i]).IsEmpty())
                {
                    TargetSlot = i + 1;
                    break;
                }
            }
            if (TargetSlot <= 0) TargetSlot = 1;
        }
        if (Members.IsEmpty())
        {
            // Renaming an already-populated slot without repeating member names ("Rename group 1 to Delta 4")
            Members = GetTaskForceAliveMembers(TaskForces[FMath::Clamp(TargetSlot - 1, 0, 8)]);
        }
        if (Members.IsEmpty())
        {
            bVoiceBannerError = true;
            VoiceBannerText = TEXT("SAY AGAIN // Select units or name members to form a Task Force");
            VoiceBannerUntil = Now + 5.5;
            Notice = VoiceBannerText;
            return;
        }
        FRiverfrontTaskForce* TF = AssignTaskForceSlot(TargetSlot, Members, Order.Callsign);
        if (!TF)
        {
            bVoiceBannerError = true;
            VoiceBannerText = Notice.IsEmpty()
                ? TEXT("Task Force requires a Task Force Commander (HQ) unit in the group!") : Notice;
            VoiceBannerUntil = Now + 6.5;
            Notice = VoiceBannerText;
            if (!Order.bFromAutonomy)
            {
                SendVoiceOrderResult(Now, Members[0]->GetCallsign(), false, TEXT(""), TEXT(""),
                    TEXT("FORM TASK FORCE"), Notice, Order.Transcript, Order.bSkipReadback);
            }
            return;
        }
        {
            SetMultiSelection(Members);
            bVoiceBannerError = false;
            VoiceBannerText = FString::Printf(TEXT("TASK FORCE // %s [%d] FORMED (%d units)"),
                *TF->Callsign, TF->Slot, Members.Num());
            VoiceBannerUntil = Now + 6.5;
            Notice = VoiceBannerText;
            const ARiverfrontUnit* Lead = GetTaskForceLeadUnit(*TF);
            if (!Order.bFromAutonomy)
            {
                SendVoiceOrderResult(Now, Lead ? Lead->GetCallsign() : Members[0]->GetCallsign(), true,
                    TF->Callsign, TEXT(""),
                    TEXT("TASK FORCE FORMED"), TEXT(""), Order.Transcript, Order.bSkipReadback);
            }
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_TASK_FORCE_FORMED slot=%d callsign=%s count=%d"),
                TF->Slot, *TF->Callsign, Members.Num());
        }
        return;
    }
    if (Order.Action == ERiverfrontVoiceAction::DisbandTaskForce)
    {
        int32 TargetSlot = Order.TaskForceSlot;
        if (TargetSlot <= 0 && !Order.Callsign.IsEmpty())
        {
            if (FRiverfrontTaskForce* TF = FindTaskForceByCallsign(Order.Callsign))
            {
                TargetSlot = TF->Slot;
            }
        }
        if (TargetSlot <= 0)
        {
            if (const FRiverfrontTaskForce* ActiveSel = FindActiveTaskForceForSelection())
            {
                TargetSlot = ActiveSel->Slot;
            }
        }
        const FString OldName = (TargetSlot >= 1 && TargetSlot <= 9) ? TaskForces[TargetSlot - 1].Callsign : Order.Callsign;
        if (TargetSlot >= 1 && DisbandTaskForceSlot(TargetSlot))
        {
            bVoiceBannerError = false;
            VoiceBannerText = FString::Printf(TEXT("TASK FORCE // %s [%d] DISBANDED"),
                OldName.IsEmpty() ? TEXT("GROUP") : *OldName, TargetSlot);
            VoiceBannerUntil = Now + 5.5;
            Notice = VoiceBannerText;
        }
        else
        {
            bVoiceBannerError = true;
            VoiceBannerText = FString::Printf(TEXT("SAY AGAIN // Unknown Task Force \"%s\""), *Order.Callsign);
            VoiceBannerUntil = Now + 5.0;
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

    // Helper: resolve the Artillery Observer Unit (General must select a unit; Task Force AI uses its Task Force Commander HQ!)
    auto ResolveObserverForOrder = [this, &Order]() -> const ARiverfrontUnit*
    {
        if (Order.bFromAutonomy || !Order.TaskForceCallsign.IsEmpty())
        {
            if (!Order.TaskForceCallsign.IsEmpty())
            {
                if (const FRiverfrontTaskForce* TF = FindTaskForceByCallsign(Order.TaskForceCallsign))
                {
                    if (const ARiverfrontUnit* Cmd = GetTaskForceCommanderUnit(*TF))
                    {
                        return Cmd;
                    }
                }
            }
            for (int32 i = 0; i < 9; ++i)
            {
                if (const ARiverfrontUnit* Cmd = GetTaskForceCommanderUnit(TaskForces[i]))
                {
                    return Cmd;
                }
            }
            return nullptr;
        }
        return ResolveSelectedArtilleryObserver();
    };

    // 0b. Off-Map Heavy Artillery ("Steel Rain" 155mm — voice & Task Force Commander AI activated, no HUD button)
    if (Order.Action == ERiverfrontVoiceAction::ArtilleryFire
        || Order.Action == ERiverfrontVoiceAction::ArtilleryFireForEffect
        || Order.Action == ERiverfrontVoiceAction::ArtilleryAdjust
        || Order.Action == ERiverfrontVoiceAction::ArtilleryCancel)
    {
        if (Order.Action == ERiverfrontVoiceAction::ArtilleryCancel)
        {
            if (OffMapArtyMission.bIsActive())
            {
                CancelOffMapArtillery(true);
                bVoiceBannerError = false;
                VoiceBannerText = TEXT("VOICE // STEEL RAIN: CHECK FIRE — BARRAGE CANCELLED");
                VoiceBannerUntil = Now + 6.0;
            }
            else
            {
                bVoiceBannerError = true;
                VoiceBannerText = TEXT("STEEL RAIN // No active off-map artillery mission to cancel");
                VoiceBannerUntil = Now + 5.0;
            }
            return;
        }

        if (Order.Action == ERiverfrontVoiceAction::ArtilleryFireForEffect)
        {
            if (ConfirmOffMapArtilleryFireForEffect())
            {
                bVoiceBannerError = false;
                VoiceBannerText = TEXT("VOICE // STEEL RAIN: FIRE FOR EFFECT (6 + 6 HEAVY 155MM)");
                VoiceBannerUntil = Now + 7.0;
            }
            else
            {
                bVoiceBannerError = true;
                VoiceBannerText = FString::Printf(TEXT("STEEL RAIN // %s"), *Notice);
                VoiceBannerUntil = Now + 5.5;
            }
            return;
        }

        const FString Requester = !Order.TaskForceCallsign.IsEmpty()
            ? Order.TaskForceCallsign
            : (Order.bFromAutonomy ? TEXT("TASK FORCE") : TEXT("ACTUAL"));

        if (Order.Action == ERiverfrontVoiceAction::ArtilleryAdjust && Order.bHasOTShift)
        {
            if (AdjustOffMapArtilleryOT(Order.ShiftRight100, Order.ShiftAdd100, Requester))
            {
                const FString NewG6 = RiverfrontGrid::WorldToGrid6(OffMapArtyMission.ReferencePoint, Environment->GetPlayableBounds());
                bVoiceBannerError = false;
                VoiceBannerText = FString::Printf(TEXT("VOICE // STEEL RAIN OT ADJUST (R%+d, A%+d) -> AB %s"),
                    Order.ShiftRight100, Order.ShiftAdd100, *NewG6);
                VoiceBannerUntil = Now + 7.5;
                VoiceMarkers.Add({OffMapArtyMission.ReferencePoint,
                    FBox2D(OffMapArtyMission.ReferencePoint - FVector2D(2.5, 2.5), OffMapArtyMission.ReferencePoint + FVector2D(2.5, 2.5)),
                    FString::Printf(TEXT("AB %s"), *NewG6), TEXT("STEEL RAIN"),
                    TEXT("OT CORRECTION"), 5, Now, Now + 12.0});
            }
            else
            {
                bVoiceBannerError = true;
                VoiceBannerText = FString::Printf(TEXT("STEEL RAIN // %s"), *Notice);
                VoiceBannerUntil = Now + 6.0;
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
            VoiceBannerText = FString::Printf(TEXT("SAY AGAIN // Invalid or out-of-bounds Steel Rain grid \"%s\""), *Order.GridRaw);
            VoiceBannerUntil = Now + 6.0;
            if (!Order.bFromAutonomy)
            {
                SendVoiceOrderResult(Now, TEXT("STEEL RAIN"), false, Order.GridRaw, TEXT(""),
                    TEXT("ARTILLERY FIRE"), TEXT("Invalid or outside sector bounds"), Order.Transcript, Order.bSkipReadback);
            }
            return;
        }

        const FString GridLabel = RiverfrontGrid::FormatGridDisplay(Order.GridRaw);
        if (Order.Action == ERiverfrontVoiceAction::ArtilleryAdjust && OffMapArtyMission.bIsActive())
        {
            if (AdjustOffMapArtillery(TargetPos, Requester))
            {
                bVoiceBannerError = false;
                VoiceBannerText = FString::Printf(TEXT("VOICE // STEEL RAIN SHIFT -> %s"), *GridLabel);
                VoiceBannerUntil = Now + 7.0;
                VoiceMarkers.Add({TargetPos, TargetCellBounds, GridLabel, TEXT("STEEL RAIN"),
                    TEXT("SHIFT BARRAGE"), PrecisionM, Now, Now + 12.0});
            }
            else
            {
                bVoiceBannerError = true;
                VoiceBannerText = FString::Printf(TEXT("STEEL RAIN // %s"), *Notice);
                VoiceBannerUntil = Now + 6.0;
            }
            return;
        }

        const ARiverfrontUnit* Observer = ResolveObserverForOrder();
        if (!Observer)
        {
            ClearQueuedMortarRadio(Now, false);
            QueueMortarRadioEvent(EMortarRadioEvent::CannotComply, 0, Now, false);
            bVoiceBannerError = true;
            VoiceBannerText = TEXT("General, select a observer unit before calling for artillery support");
            Notice = VoiceBannerText;
            VoiceBannerUntil = Now + 8.0;
            return;
        }

        const bool bTaskForceArty = Order.bFromAutonomy || !Order.TaskForceCallsign.IsEmpty();
        if (RequestOffMapArtillery(TargetPos, Observer, Requester, PrecisionM, Order.AmmoType, bTaskForceArty))
        {
            bVoiceBannerError = false;
            VoiceBannerText = FString::Printf(TEXT("VOICE // STEEL RAIN %s -> %s (OBS: %s — 2 SPOTTING ROUNDS)"),
                *Order.AmmoType, *GridLabel, *Observer->GetCallsign());
            VoiceBannerUntil = Now + 7.5;
            VoiceMarkers.Add({TargetPos, TargetCellBounds, GridLabel, TEXT("STEEL RAIN"),
                TEXT("155MM SPOTTING"), PrecisionM, Now, Now + 14.0});
        }
        else
        {
            bVoiceBannerError = true;
            VoiceBannerText = FString::Printf(TEXT("STEEL RAIN // %s"), *Notice);
            VoiceBannerUntil = Now + 6.0;
            if (!Order.bFromAutonomy)
            {
                SendVoiceOrderResult(Now, TEXT("STEEL RAIN"), false, GridLabel, TEXT(""),
                    TEXT("ARTILLERY FIRE"), Notice, Order.Transcript, Order.bSkipReadback);
            }
        }
        return;
    }

    // 1. Organic Light Mortar ("Redleg") orders (Fire Mission / FFE / OT Adjust / Deploy / Undeploy)
    if (Order.Action == ERiverfrontVoiceAction::MortarArea || Order.Action == ERiverfrontVoiceAction::MortarTargeted
        || Order.Action == ERiverfrontVoiceAction::MortarFireForEffect || Order.Action == ERiverfrontVoiceAction::MortarAdjust
        || Order.Action == ERiverfrontVoiceAction::MortarDeploy || Order.Action == ERiverfrontVoiceAction::MortarUndeploy)
    {
        ARiverfrontUnit* Mortar = ResolveActiveMortar();
        if (!Mortar)
        {
            bVoiceBannerError = true;
            VoiceBannerText = TEXT("SAY AGAIN // Redleg light mortar section unavailable");
            VoiceBannerUntil = Now + 5.0;
            return;
        }
        const FString RedlegName = Mortar->GetCallsign();
        if (Order.Action == ERiverfrontVoiceAction::MortarFireForEffect)
        {
            if (ConfirmMortarFireForEffect())
            {
                bVoiceBannerError = false;
                VoiceBannerText = FString::Printf(TEXT("VOICE // %s: FIRE FOR EFFECT"), *RedlegName);
                VoiceBannerUntil = Now + 6.5;
            }
            else
            {
                bVoiceBannerError = true;
                VoiceBannerText = FString::Printf(TEXT("%s // %s"), *RedlegName, *Notice);
                VoiceBannerUntil = Now + 5.5;
            }
            return;
        }
        if (Order.Action == ERiverfrontVoiceAction::MortarAdjust)
        {
            const FString Requester = !Order.TaskForceCallsign.IsEmpty()
                ? Order.TaskForceCallsign : (Order.bFromAutonomy ? TEXT("TASK FORCE") : TEXT("ACTUAL"));
            bool bAdjusted = false;
            if (Order.bHasOTShift)
            {
                bAdjusted = AdjustMortarMissionOT(Order.ShiftRight100, Order.ShiftAdd100, Requester);
            }
            else if (Order.bHasGrid)
            {
                FBox2D AdjBounds;
                FVector2D AdjPos;
                int32 AdjPrec = 50;
                if (RiverfrontGrid::GridToBoundsAndCenter(Order.GridRaw, Environment->GetPlayableBounds(), AdjBounds, AdjPos, AdjPrec))
                {
                    bAdjusted = AdjustMortarMissionPoint(AdjPos, Requester);
                }
            }
            if (bAdjusted)
            {
                const FString NewG6 = RiverfrontGrid::WorldToGrid6(MortarMission.ReferencePoint, Environment->GetPlayableBounds());
                bVoiceBannerError = false;
                VoiceBannerText = FString::Printf(TEXT("VOICE // %s OT ADJUST (R%+d, A%+d) -> AB %s"),
                    *RedlegName, Order.ShiftRight100, Order.ShiftAdd100, *NewG6);
                VoiceBannerUntil = Now + 7.0;
                VoiceMarkers.Add({MortarMission.ReferencePoint,
                    FBox2D(MortarMission.ReferencePoint - FVector2D(2.5, 2.5), MortarMission.ReferencePoint + FVector2D(2.5, 2.5)),
                    FString::Printf(TEXT("AB %s"), *NewG6), RedlegName,
                    TEXT("OT CORRECTION"), 5, Now, Now + 10.0});
            }
            else
            {
                bVoiceBannerError = true;
                VoiceBannerText = FString::Printf(TEXT("%s // %s"), *RedlegName, *Notice);
                VoiceBannerUntil = Now + 6.0;
            }
            return;
        }
        if (Order.Action == ERiverfrontVoiceAction::MortarDeploy || Order.Action == ERiverfrontVoiceAction::MortarUndeploy)
        {
            const bool bWantDeploy = (Order.Action == ERiverfrontVoiceAction::MortarDeploy);
            const EMortarDeployState CurState = Mortar->GetMortarDeployState();
            const bool bTransitioning = (CurState == EMortarDeployState::Deploying || CurState == EMortarDeployState::Undeploying);
            const bool bAlready = bWantDeploy
                ? (CurState == EMortarDeployState::Deployed || CurState == EMortarDeployState::Deploying)
                : (CurState == EMortarDeployState::Packed || CurState == EMortarDeployState::Undeploying);
            // Hard safety lock for autonomous AI orders: never flip mid-transition, never stop a walking mortar mid-march,
            // and never cancel an active mortar barrage unless the mortar itself is under direct fire/suppression!
            if (Order.bFromAutonomy)
            {
                if (bAlready || bTransitioning) return;
                if (bWantDeploy && Mortar->IsMoving()) return;
                if (!bWantDeploy && MortarMission.Phase != EMortarMissionPhase::Idle && !Mortar->IsSuppressed(Now) && !Mortar->IsPinned(Now)) return;
            }
            if (!bAlready)
            {
                CancelMortarMission();
                FString Msg;
                Mortar->ToggleMortarDeploy(Now, Msg);
                Notice = Msg;
            }
            bVoiceBannerError = false;
            VoiceBannerText = FString::Printf(TEXT("VOICE // %s: %s (\"%s\")"),
                *RedlegName, bWantDeploy ? TEXT("DEPLOYING 20s") : TEXT("UNDEPLOYING 20s"), *Order.Transcript);
            VoiceBannerUntil = Now + 6.0;
            if (!Order.bFromAutonomy)
            {
                SendVoiceOrderResult(Now, RedlegName, true, TEXT(""), TEXT(""),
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
            VoiceBannerText = FString::Printf(TEXT("SAY AGAIN // Invalid or out-of-bounds Redleg grid \"%s\""), *Order.GridRaw);
            VoiceBannerUntil = Now + 6.0;
            if (!Order.bFromAutonomy)
            {
                SendVoiceOrderResult(Now, RedlegName, false, Order.GridRaw, TEXT(""),
                    TEXT("MORTAR FIRE"), TEXT("Invalid or outside sector bounds"), Order.Transcript, Order.bSkipReadback);
            }
            return;
        }

        const ARiverfrontUnit* Observer = ResolveObserverForOrder();
        if (!Observer)
        {
            ClearQueuedMortarRadio(Now, true);
            QueueMortarRadioEvent(EMortarRadioEvent::CannotComply, 0, Now, true);
            bVoiceBannerError = true;
            VoiceBannerText = TEXT("General, select a observer unit before calling for artillery support");
            Notice = VoiceBannerText;
            VoiceBannerUntil = Now + 8.0;
            return;
        }

        const ERiverfrontMortarFireKind Kind = (Order.Action == ERiverfrontVoiceAction::MortarTargeted)
            ? ERiverfrontMortarFireKind::TargetedArea : ERiverfrontMortarFireKind::AreaFire;
        const FString GridLabel = RiverfrontGrid::FormatGridDisplay(Order.GridRaw);
        const bool bTaskForceMortar = Order.bFromAutonomy || !Order.TaskForceCallsign.IsEmpty();
        if (RequestMortarFire(TargetPos, Kind, nullptr, Observer, PrecisionM, Order.AmmoType, bTaskForceMortar))
        {
            bVoiceBannerError = false;
            VoiceBannerText = FString::Printf(TEXT("VOICE // %s %s -> %s (OBS: %s — 2 SPOTTING ROUNDS)"),
                *RedlegName, *Order.AmmoType, *GridLabel, *Observer->GetCallsign());
            VoiceBannerUntil = Now + 7.0;
            VoiceMarkers.Add({TargetPos, TargetCellBounds, GridLabel, RedlegName,
                TEXT("MORTAR SPOTTING"), PrecisionM, Now, Now + 10.0});
        }
        else
        {
            bVoiceBannerError = true;
            VoiceBannerText = FString::Printf(TEXT("%s // %s"), *RedlegName, *Notice);
            VoiceBannerUntil = Now + 6.0;
            if (!Order.bFromAutonomy)
            {
                SendVoiceOrderResult(Now, RedlegName, false, GridLabel, TEXT(""),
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
        if (FRiverfrontTaskForce* TF = FindTaskForceByCallsign(QueryUpper))
        {
            for (ARiverfrontUnit* Member : GetTaskForceAliveMembers(*TF))
            {
                if (Member->IsMortar() && !Member->IsMortarPacked() && Order.bHasGrid)
                {
                    continue;
                }
                Targets.Add(Member);
            }
        }
        if (Targets.IsEmpty())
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
            if (Order.bHasConstraints)
            {
                Unit->SetTacticalConstraints(Order.Constraints);
            }
            if (bDefensiveHold && Unit->IsInfantry())
            {
                // Snipers holding an overwatch position stay Tactical (Free fire) instead of Defensive (Return-fire-only)!
                Unit->SetAttackPosture(Unit->IsSniperTeam() ? ERiverfrontAttackPosture::Tactical : ERiverfrontAttackPosture::Defensive, Now);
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
            if (Order.bHasConstraints)
            {
                Unit->SetTacticalConstraints(Order.Constraints);
            }
            if (Unit->IsInfantry() && Unit->OrderSuppressiveFire(Dest, nullptr, Now, LastReason, true))
            {
                ++Suppressing;
            }
            else if (Unit->IsVehicle() && !Unit->IsAircraft())
            {
                // Ground fire-support vehicles (Mk 19 Humvee / Armor): engage spotted hostile near grid or displace into standoff firing lane!
                ARiverfrontUnit* BestEnemy = nullptr;
                double BestDist = 65.0;
                for (ARiverfrontUnit* Cand : Units)
                {
                    if (!Cand || !Cand->IsAlive() || Cand->IsEmbarked() || !Unit->IsOpponent(*Cand) || Cand->IsAircraft()) continue;
                    if (!IsUnitSpottedForPlayer(*Cand)) continue;
                    const double D = FVector2D::Distance(Dest, Cand->GetGroundPosition());
                    if (D < BestDist)
                    {
                        BestDist = D;
                        BestEnemy = Cand;
                    }
                }
                if (BestEnemy && Unit->OrderAttack(*BestEnemy))
                {
                    ++Suppressing;
                }
                else
                {
                    const FVector2D Away = (Unit->GetGroundPosition() - Dest).GetSafeNormal();
                    const FVector2D StandoffPos = Dest + (Away.IsNearlyZero() ? FVector2D(-1.0, 0.0) : Away) * 75.0;
                    if (Unit->OrderAttackMove(StandoffPos))
                    {
                        ++Suppressing;
                    }
                }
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
            UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_VOICE_ORDER unit=%s grid=%s prec=%dm intent=SUPPRESS"),
                *TargetLabel, *GridLabel, PrecisionM);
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

    // Estimate primary threat direction & collect Fog-of-War known hostile positions for sniper sightline scoring
    FVector2D ThreatDir(1.0, 0.0);
    double NearestOpforDistSq = 1e18;
    TArray<FVector2D, TInlineAllocator<8>> KnownThreatPts;
    for (const ARiverfrontUnit* Enemy : Units)
    {
        if (!Enemy || !Enemy->IsAlive() || Enemy->IsEmbarked() || Enemy->GetSide() != ERiverfrontSide::Opfor) continue;
        FVector2D EPos = Enemy->GetGroundPosition();
        bool bKnown = IsUnitSpottedForPlayer(*Enemy);
        if (!bKnown)
        {
            if (const FRiverfrontIntelContact* Intel = EnemyIntel.Find(Enemy))
            {
                if (Intel->IsFresh(Now) && (Now - Intel->LastSeenAt) <= 18.0)
                {
                    bKnown = true;
                    EPos = Intel->LastKnownPos;
                }
            }
        }
        if (bKnown)
        {
            KnownThreatPts.Add(EPos);
            const double DSq = FVector2D::DistSquared(Dest, EPos);
            if (DSq < NearestOpforDistSq)
            {
                NearestOpforDistSq = DSq;
                ThreatDir = (EPos - Dest).GetSafeNormal();
            }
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
        // Collect sibling friendly destinations/positions so squads sharing a 50m square spread cleanly across cover!
        TArray<FVector2D, TInlineAllocator<12>> AvoidPositions;
        for (const ARiverfrontUnit* Other : Units)
        {
            if (!Other || Other == Lead || !Other->IsAlive() || Other->IsEmbarked() || Other->IsAircraft()
                || Other->GetSide() != Lead->GetSide() || Targets.Contains(Other))
            {
                continue;
            }
            AvoidPositions.Add(Other->IsMoving() ? Other->GetDestination() : Other->GetGroundPosition());
        }
        SpotInfo = ResolveTacticalPointInGridSquare(
            *Environment, CellBounds, Order.Feature, Lead->GetGroundPosition(), ThreatDir,
            LeadClearance, bPreferConc, Lead->IsInfantry(), AvoidPositions, Lead->IsSniperTeam(), KnownThreatPts);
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

        // Apply Phase 3 advance posture & Phase 4 doctrine constraints BEFORE dispatching movement
        if (Order.bHasConstraints)
        {
            Unit->SetTacticalConstraints(Order.Constraints);
        }
        if (Unit->IsInfantry())
        {
            if (Order.Action == ERiverfrontVoiceAction::Move)
            {
                if (!Order.PostureName.IsEmpty())
                {
                    if (const TOptional<ERiverfrontAttackPosture> MovePosture = ParsePostureToken(Order.PostureName))
                    {
                        Unit->SetAttackPosture(*MovePosture, Now);
                    }
                }
            }
            else if (Order.Action == ERiverfrontVoiceAction::TakeAndHold)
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
        const bool bTaskForceVehicle = Unit->IsVehicle() && !Unit->IsAircraft() && (FindTaskForceForUnit(*Unit) != nullptr);
        if (Order.Action == ERiverfrontVoiceAction::TakeAndHold || Order.Action == ERiverfrontVoiceAction::Assault)
        {
            bMoved = (Unit->IsInfantry() || (Unit->IsVehicle() && !Unit->IsAircraft()))
                ? Unit->OrderAttackMove(Goal) : Unit->OrderPlayerMove(Goal);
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
        else if (bTaskForceVehicle)
        {
            // Task Force Humvee / Armor advances in attack-move so it engages spotted hostiles at standoff instead of driving silently past them
            bMoved = Unit->OrderAttackMove(Goal);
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
            else if (Order.Action == ERiverfrontVoiceAction::StealthMove && Unit->IsSniperTeam())
            {
                // Snipers sneaking into overwatch automatically switch to Tactical (Free fire) on arrival instead of staying mute on Hold Fire
                Unit->SetPendingArrivalPosture(ERiverfrontAttackPosture::Tactical);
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

ARiverfrontUnit* ARiverfrontController::FindSelectedInfantry() const
{
    if (Selected && Selected->IsAlive() && !Selected->IsEmbarked() && Selected->IsInfantry())
    {
        return Selected.Get();
    }
    for (ARiverfrontUnit* Unit : SelectedUnits)
    {
        if (Unit && Unit->IsAlive() && !Unit->IsEmbarked() && Unit->IsInfantry())
        {
            return Unit;
        }
    }
    return nullptr;
}

ARiverfrontUnit* ARiverfrontController::FindSelectedMortar() const
{
    if (Selected && Selected->IsAlive() && !Selected->IsEmbarked() && Selected->IsMortar())
    {
        return Selected.Get();
    }
    for (ARiverfrontUnit* Unit : SelectedUnits)
    {
        if (Unit && Unit->IsAlive() && !Unit->IsEmbarked() && Unit->IsMortar())
        {
            return Unit;
        }
    }
    return nullptr;
}

TArray<ARiverfrontUnit*> ARiverfrontController::GetTaskForceAliveMembers(const FRiverfrontTaskForce& TaskForce) const
{
    TArray<ARiverfrontUnit*> Out;
    for (const TWeakObjectPtr<ARiverfrontUnit>& Weak : TaskForce.Members)
    {
        if (ARiverfrontUnit* U = Weak.Get(); U && U->IsAlive() && !U->IsEmbarked() && !U->IsAIControlledAsset())
        {
            Out.AddUnique(U);
        }
    }
    return Out;
}

ARiverfrontUnit* ARiverfrontController::GetTaskForceCommanderUnit(const FRiverfrontTaskForce& TaskForce) const
{
    for (ARiverfrontUnit* M : GetTaskForceAliveMembers(TaskForce))
    {
        if (M && M->IsTaskForceCommander())
        {
            return M;
        }
    }
    return nullptr;
}

ARiverfrontUnit* ARiverfrontController::GetTaskForceLeadUnit(const FRiverfrontTaskForce& TaskForce) const
{
    ARiverfrontUnit* Best = nullptr;
    int32 BestPrio = -1;
    for (ARiverfrontUnit* M : GetTaskForceAliveMembers(TaskForce))
    {
        const int32 Prio = TaskForceLeadPriority(*M);
        if (Prio > BestPrio)
        {
            BestPrio = Prio;
            Best = M;
        }
    }
    return Best;
}

const FRiverfrontTaskForce* ARiverfrontController::GetTaskForceBySlot(int32 Slot) const
{
    if (Slot < 1 || Slot > 9) return nullptr;
    const FRiverfrontTaskForce& TF = TaskForces[Slot - 1];
    return GetTaskForceAliveMembers(TF).IsEmpty() ? nullptr : &TF;
}

TArray<const FRiverfrontTaskForce*> ARiverfrontController::GetActiveTaskForces() const
{
    TArray<const FRiverfrontTaskForce*> Out;
    for (int32 i = 0; i < 9; ++i)
    {
        if (!GetTaskForceAliveMembers(TaskForces[i]).IsEmpty())
        {
            Out.Add(&TaskForces[i]);
        }
    }
    return Out;
}

const FRiverfrontTaskForce* ARiverfrontController::FindTaskForceForUnit(const ARiverfrontUnit& Unit) const
{
    for (int32 i = 0; i < 9; ++i)
    {
        const TArray<ARiverfrontUnit*> Alive = GetTaskForceAliveMembers(TaskForces[i]);
        if (Alive.Num() < 2 && !TaskForces[i].bCustomNamed) continue;
        for (const ARiverfrontUnit* M : Alive)
        {
            if (M == &Unit) return &TaskForces[i];
        }
    }
    return nullptr;
}

const FRiverfrontTaskForce* ARiverfrontController::FindActiveTaskForceForSelection() const
{
    TArray<const ARiverfrontUnit*> SelAlive;
    for (const ARiverfrontUnit* U : SelectedUnits)
    {
        if (U && U->IsAlive() && !U->IsEmbarked() && U->GetSide() == ERiverfrontSide::Allied && !U->IsAIControlledAsset())
        {
            SelAlive.AddUnique(U);
        }
    }
    if (SelAlive.IsEmpty()) return nullptr;
    for (int32 i = 0; i < 9; ++i)
    {
        const TArray<ARiverfrontUnit*> Alive = GetTaskForceAliveMembers(TaskForces[i]);
        if (Alive.Num() != SelAlive.Num()) continue;
        if (Alive.Num() < 2 && !TaskForces[i].bCustomNamed) continue;
        bool bExact = true;
        for (const ARiverfrontUnit* M : Alive)
        {
            if (!SelAlive.Contains(M)) { bExact = false; break; }
        }
        if (bExact) return &TaskForces[i];
    }
    return nullptr;
}

FRiverfrontTaskForce* ARiverfrontController::FindTaskForceByCallsign(const FString& Query)
{
    return const_cast<FRiverfrontTaskForce*>(static_cast<const ARiverfrontController*>(this)->FindTaskForceByCallsign(Query));
}

const FRiverfrontTaskForce* ARiverfrontController::FindTaskForceByCallsign(const FString& Query) const
{
    const FString Norm = NormalizeTaskForceQuery(Query);
    if (Norm.IsEmpty()) return nullptr;
    // Match explicit "GROUP 1" .. "GROUP 9"
    if (Norm.StartsWith(TEXT("GROUP ")) && Norm.Len() == 7 && FChar::IsDigit(Norm[6]))
    {
        const int32 Slot = Norm[6] - TEXT('0');
        return GetTaskForceBySlot(Slot);
    }
    for (int32 i = 0; i < 9; ++i)
    {
        if (GetTaskForceAliveMembers(TaskForces[i]).IsEmpty()) continue;
        const FString TFNorm = NormalizeTaskForceQuery(TaskForces[i].Callsign);
        if (!TFNorm.IsEmpty() && (TFNorm == Norm || TFNorm.StartsWith(Norm + TEXT(" "))))
        {
            return &TaskForces[i];
        }
    }
    return nullptr;
}

FRiverfrontTaskForce* ARiverfrontController::AssignTaskForceSlot(int32 Slot, const TArray<ARiverfrontUnit*>& Members,
    const FString& OptionalCallsign)
{
    if (Slot < 1 || Slot > 9) return nullptr;
    TArray<ARiverfrontUnit*> ValidMembers;
    bool bHasTaskForceCommander = false;
    for (ARiverfrontUnit* U : Members)
    {
        if (U && U->IsAlive() && !U->IsEmbarked() && U->GetSide() == ERiverfrontSide::Allied && !U->IsAIControlledAsset())
        {
            ValidMembers.AddUnique(U);
            if (U->IsTaskForceCommander())
            {
                bHasTaskForceCommander = true;
            }
        }
    }
    if (ValidMembers.IsEmpty())
    {
        return nullptr;
    }
    // Forming a Task Force strictly requires a living Task Force Commander (HQ + Officer + JTAC) unit!
    if (!bHasTaskForceCommander)
    {
        Notice = TEXT("Task Force requires a Task Force Commander (HQ) unit in the selection!");
        return nullptr;
    }
    const int32 Idx = Slot - 1;
    FRiverfrontTaskForce& TF = TaskForces[Idx];
    TF.Slot = Slot;
    TF.Members.Reset();
    for (ARiverfrontUnit* U : ValidMembers)
    {
        TF.Members.AddUnique(U);
    }
    const FString CleanCustom = NormalizeTaskForceQuery(OptionalCallsign);
    if (!CleanCustom.IsEmpty())
    {
        // Clear duplicate callsign from any other slot so voice callsign mapping stays unambiguous
        for (int32 j = 0; j < 9; ++j)
        {
            if (j != Idx && NormalizeTaskForceQuery(TaskForces[j].Callsign) == CleanCustom)
            {
                TaskForces[j].Callsign = RiverfrontGrid::DefaultTaskForceCallsign(j + 1);
                TaskForces[j].bCustomNamed = false;
            }
        }
        TF.Callsign = CleanCustom;
        TF.bCustomNamed = true;
    }
    else if (TF.Callsign.IsEmpty() || !TF.bCustomNamed)
    {
        TF.Callsign = RiverfrontGrid::DefaultTaskForceCallsign(Slot);
    }
    if (GetWorld() && Environment && IsVoiceDaemonConnected(GetWorld()->GetTimeSeconds()))
    {
        SendVoiceDaemonJson(BuildBattlefieldStateJson(GetWorld()->GetTimeSeconds(), TEXT("state_sync")));
    }
    return &TF;
}

bool ARiverfrontController::DisbandTaskForceSlot(int32 Slot)
{
    if (Slot < 1 || Slot > 9) return false;
    FRiverfrontTaskForce& TF = TaskForces[Slot - 1];
    const bool bHad = !TF.Members.IsEmpty() || !TF.Callsign.IsEmpty();
    TF = {};
    if (TunedRadioChannelSlot == Slot)
    {
        SetTunedRadioChannelSlot(0);
    }
    if (bHad && GetWorld() && Environment && IsVoiceDaemonConnected(GetWorld()->GetTimeSeconds()))
    {
        SendVoiceDaemonJson(BuildBattlefieldStateJson(GetWorld()->GetTimeSeconds(), TEXT("state_sync")));
    }
    return bHad;
}

void ARiverfrontController::UpdateTaskForceCohesionSpeeds(double Now)
{
    // Stateless per-tick convoy & echelon pacing: clear all caps first so standalone/disbanded units run at full speed
    for (ARiverfrontUnit* U : Units)
    {
        if (U && !U->IsAircraft())
        {
            U->SetTaskForceEscortSpeedCap(-1.0);
        }
    }

    for (int32 SlotIdx = 0; SlotIdx < 9; ++SlotIdx)
    {
        const FRiverfrontTaskForce& TF = TaskForces[SlotIdx];
        const TArray<ARiverfrontUnit*> Alive = GetTaskForceAliveMembers(TF);
        if (Alive.Num() < 2) continue;

        FVector2D FootCentroid = FVector2D::ZeroVector;
        int32 FootCount = 0;
        bool bAnyFootMoving = false;
        FVector2D FrontCentroid = FVector2D::ZeroVector;
        int32 FrontCount = 0;
        bool bAnyFrontMoving = false;
        TArray<ARiverfrontUnit*, TInlineAllocator<4>> Vehicles;
        TArray<ARiverfrontUnit*, TInlineAllocator<4>> RearElements;
        for (ARiverfrontUnit* M : Alive)
        {
            if (M->IsVehicle() && !M->IsAircraft())
            {
                Vehicles.Add(M);
            }
            else if (M->IsTaskForceCommander() || M->IsSniperTeam())
            {
                RearElements.Add(M);
                FootCentroid += M->GetGroundPosition();
                ++FootCount;
                if (M->IsMoving()) bAnyFootMoving = true;
            }
            else if (M->IsInfantry())
            {
                FrontCentroid += M->GetGroundPosition();
                ++FrontCount;
                if (M->IsMoving()) bAnyFrontMoving = true;
                FootCentroid += M->GetGroundPosition();
                ++FootCount;
                if (M->IsMoving()) bAnyFootMoving = true;
            }
            else if (M->IsMortar() && M->IsMortarPacked())
            {
                FootCentroid += M->GetGroundPosition();
                ++FootCount;
                if (M->IsMoving()) bAnyFootMoving = true;
            }
        }
        if (FootCount > 0) FootCentroid /= static_cast<double>(FootCount);
        if (FrontCount > 0) FrontCentroid /= static_cast<double>(FrontCount);

        // 1. Pace HQ and Sniper Teams behind frontline rifle squads during advances so fragile support/command never leads into ambush!
        if (!RearElements.IsEmpty() && FrontCount > 0 && bAnyFrontMoving)
        {
            for (ARiverfrontUnit* R : RearElements)
            {
                if (!R->IsMoving()) continue;
                const FVector2D RPos = R->GetGroundPosition();
                const FVector2D MoveDir = (R->GetDestination() - RPos).GetSafeNormal();
                if (MoveDir.IsNearlyZero()) continue;
                // Never throttle an HQ or Sniper backing away from danger-close hostiles!
                bool bBackingFromDanger = false;
                for (const ARiverfrontUnit* E : Units)
                {
                    if (!E || !E->IsAlive() || E->IsEmbarked() || !R->IsOpponent(*E) || E->IsAircraft()) continue;
                    if (FVector2D::Distance(RPos, E->GetGroundPosition()) <= 135.0
                        && FVector2D::DotProduct(MoveDir, (RPos - E->GetGroundPosition()).GetSafeNormal()) > 0.2)
                    {
                        bBackingFromDanger = true;
                        break;
                    }
                }
                if (bBackingFromDanger) continue;
                const FVector2D Anchor = TF.bHasMission ? TF.MissionAnchor : R->GetDestination();
                const FVector2D AdvDir = (Anchor - FrontCentroid).GetSafeNormal();
                if (AdvDir.IsNearlyZero() || FVector2D::DotProduct(MoveDir, AdvDir) < 0.25) continue;
                const double AheadM = FVector2D::DotProduct(RPos - FrontCentroid, AdvDir);
                if (AheadM > -6.0)
                {
                    R->SetTaskForceEscortSpeedCap(0.0); // Wait for frontline rifle squads to take point!
                }
                else if (AheadM > -20.0)
                {
                    R->SetTaskForceEscortSpeedCap(1.8); // Smoothly trail 10-20m behind the advancing infantry line
                }
            }
        }

        if (Vehicles.IsEmpty() || FootCount == 0 || !bAnyFootMoving)
        {
            continue;
        }

        for (ARiverfrontUnit* V : Vehicles)
        {
            if (!V->IsMoving()) continue;
            const FVector2D VPos = V->GetGroundPosition();
            const FVector2D MoveDir = (V->GetDestination() - VPos).GetSafeNormal();
            if (MoveDir.IsNearlyZero()) continue;

            // Never throttle a Humvee/Armor backing away from <55m danger-close hostiles into standoff firing range!
            bool bBackingFromDanger = false;
            for (const ARiverfrontUnit* E : Units)
            {
                if (!E || !E->IsAlive() || E->IsEmbarked() || !V->IsOpponent(*E) || E->IsAircraft()) continue;
                if (FVector2D::Distance(VPos, E->GetGroundPosition()) <= 55.0
                    && FVector2D::DotProduct(MoveDir, (VPos - E->GetGroundPosition()).GetSafeNormal()) > 0.2)
                {
                    bBackingFromDanger = true;
                    break;
                }
            }
            if (bBackingFromDanger) continue;

            const FVector2D Anchor = TF.bHasMission ? TF.MissionAnchor : V->GetDestination();
            const FVector2D AdvDir = (Anchor - FootCentroid).GetSafeNormal();
            if (AdvDir.IsNearlyZero() || FVector2D::DotProduct(MoveDir, AdvDir) < 0.25)
            {
                continue; // Vehicle is moving laterally/rearward — don't stall flanking or withdrawal
            }

            const double AheadM = FVector2D::DotProduct(VPos - FootCentroid, AdvDir);
            if (AheadM > 26.0)
            {
                V->SetTaskForceEscortSpeedCap(0.0); // Wait for advancing foot squads instead of racing solo ahead
            }
            else if (AheadM > 14.0)
            {
                V->SetTaskForceEscortSpeedCap(1.8);
            }
            else if (AheadM > 2.0)
            {
                V->SetTaskForceEscortSpeedCap(4.6); // Match infantry marching speed smoothly
            }
            else
            {
                V->SetTaskForceEscortSpeedCap(7.8); // Brisk catch-up from rear to rejoin Task Force convoy
            }
        }
    }
}

void ARiverfrontController::SendTaskForceCommandEvent(double Now, const FRiverfrontTaskForce& TaskForce,
    const FString& IntentCmd, const FString& GridLabel, const FString& TargetCallsign)
{
    if (!Environment) return;
    // Immediately record General's mission objective & anchor on the Task Force so follow-up Commander ticks know the goal
    if (TaskForce.Slot >= 1 && TaskForce.Slot <= 9)
    {
        FRiverfrontTaskForce& MutableTF = TaskForces[TaskForce.Slot - 1];
        MutableTF.MissionSummary = TargetCallsign.IsEmpty()
            ? FString::Printf(TEXT("%s %s"), *IntentCmd.ToUpper(), *GridLabel)
            : FString::Printf(TEXT("ATTACK %s (%s)"), *TargetCallsign, *GridLabel);
        FVector2D AnchorPt;
        int32 Prec = 50;
        if (RiverfrontGrid::GridToWorld(GridLabel, Environment->GetPlayableBounds(), AnchorPt, Prec))
        {
            MutableTF.MissionAnchor = AnchorPt;
            MutableTF.bHasMission = true;
        }
        MutableTF.NextCommanderEvalAt = Now + 10.0;
    }
    if (!IsVoiceDaemonConnected(Now)) return;
    const FString Extra = FString::Printf(
        TEXT("\"task_force\":\"%s\",\"intent\":\"%s\",\"grid\":\"%s\",\"target_callsign\":\"%s\""),
        *EscapeJson(TaskForce.Callsign), *EscapeJson(IntentCmd), *EscapeJson(GridLabel),
        *EscapeJson(TargetCallsign));
    SendVoiceDaemonJson(BuildBattlefieldStateJson(Now, TEXT("task_force_order"), Extra));
}

bool ARiverfrontController::HandleTaskForceHudClick(FVector2D Mouse, int32 ViewWidth, int32 ViewHeight)
{
    using namespace RiverfrontUI;
    // 1. Clickable Task Force roster pills at bottom-center
    const TArray<const FRiverfrontTaskForce*> ActiveTFs = GetActiveTaskForces();
    for (int32 i = 0; i < ActiveTFs.Num(); ++i)
    {
        if (TaskForceRosterPillBounds(ViewWidth, ViewHeight, i, ActiveTFs.Num()).IsInsideOrOn(Mouse))
        {
            HandleNumberKey(ActiveTFs[i]->Slot);
            return true;
        }
    }

    // 2. Combined Task Force command bar clicks (only shown when MultiCount > 1)
    if (SelectedUnits.Num() <= 1)
    {
        return false;
    }
    if (FindSelectedInfantry() != nullptr)
    {
        for (int32 idx = 0; idx < 6; ++idx)
        {
            if (TaskForceInfantryActionBounds(ViewWidth, ViewHeight, idx).IsInsideOrOn(Mouse))
            {
                if (idx == 0) ToggleBoundOrderMode();
                else if (idx == 1) ToggleFragOrderMode();
                else if (idx == 2) ToggleSmokeOrderMode();
                else if (idx == 3) ToggleSuppressOrderMode();
                else if (idx == 4) ToggleAT4OrderMode();
                else CycleSelectedAttackPosture();
                return true;
            }
        }
    }
    if (FindSelectedMortar() != nullptr)
    {
        if (TaskForceMortarActionBounds(ViewWidth, ViewHeight, 0).IsInsideOrOn(Mouse)) { ToggleMortarAreaOrderMode(); return true; }
        if (TaskForceMortarActionBounds(ViewWidth, ViewHeight, 1).IsInsideOrOn(Mouse)) { ToggleMortarTargetedOrderMode(); return true; }
        if (TaskForceMortarActionBounds(ViewWidth, ViewHeight, 2).IsInsideOrOn(Mouse)) { ToggleSelectedMortarDeploy(); return true; }
    }
    return false;
}
