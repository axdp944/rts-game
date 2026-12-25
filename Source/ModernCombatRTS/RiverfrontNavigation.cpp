#include "RiverfrontNavigation.h"

#include "Algo/Reverse.h"
#include "RiverfrontEnvironment.h"

namespace
{
struct FRouteNode
{
    double Cost = TNumericLimits<double>::Max();
    FIntPoint Parent = FIntPoint::ZeroValue;
    bool bClosed = false;
};

struct FFrontierEntry
{
    FIntPoint Cell;
    double Score;
    bool operator<(const FFrontierEntry& Other) const { return Score < Other.Score; }
};
}

TArray<FVector2D> FindRiverfrontPath(const ARiverfrontEnvironment& Environment,
    FVector2D Start, FVector2D Destination, float Clearance, int32 MaxExpanded)
{
    if (!Environment.CanMoveTo(Destination, Clearance)) return {};
    if (Environment.CanTraverse(Start, Destination, Clearance)) return {Destination};

    // Center the lattice on the actual starting point, including for short moves
    // between adjacent walls. Only allocate cells reached by this search.
    const double Step = Clearance < 0.5f ? 0.75 : 1.5;
    auto World = [&](FIntPoint P) { return Start + FVector2D(P.X * Step, P.Y * Step); };
    TMap<FIntPoint, FRouteNode> Nodes;
    TArray<FFrontierEntry> Open;
    Nodes.Add(FIntPoint::ZeroValue).Cost = 0;
    Open.Add({FIntPoint::ZeroValue, 0.0});
    while (!Open.IsEmpty() && MaxExpanded > 0)
    {
        FFrontierEntry Entry;
        Open.HeapPop(Entry, EAllowShrinking::No);
        const FIntPoint Cell = Entry.Cell;
        FRouteNode& Node = Nodes.FindChecked(Cell);
        if (Node.bClosed) continue;
        Node.bClosed = true;
        --MaxExpanded;
        const double Cost = Node.Cost;
        const FVector2D Here = World(Cell);
        if (FVector2D::DistSquared(Here, Destination) <= FMath::Square(2.0 * Step)
            && Environment.CanTraverse(Here, Destination, Clearance))
        {
            TArray<FVector2D> Route;
            Route.Add(Destination);
            // Pull the route taut without ever replacing a corner with a blocked chord.
            FVector2D Previous = Here;
            for (FIntPoint P = Cell; P != FIntPoint::ZeroValue; )
            {
                P = Nodes.FindChecked(P).Parent;
                if (!Environment.CanTraverse(World(P), Route.Last(), Clearance))
                {
                    Route.Add(Previous);
                }
                Previous = World(P);
            }
            Algo::Reverse(Route);
            return Route;
        }
        for (int32 Y = -1; Y <= 1; ++Y)
        {
            for (int32 X = -1; X <= 1; ++X)
            {
                if (!X && !Y) continue;
                const FIntPoint Next = Cell + FIntPoint(X, Y);
                const FVector2D Point = World(Next);
                if (!Environment.CanTraverse(Here, Point, Clearance)) continue;
                const double StepDist = Step * (X && Y ? UE_SQRT_2 : 1.0);
                double SlopePenalty = 1.0;
                if (!Environment.IsSandbox())
                {
                    const double DeltaZ = FMath::Abs(static_cast<double>(Environment.SurfaceZ(Point)) - static_cast<double>(Environment.SurfaceZ(Here)));
                    const double Slope = DeltaZ / FMath::Max(StepDist, 0.01);
                    const double MaxSlope = Clearance >= 1.0f ? 0.65 : 1.05;
                    if (Slope > MaxSlope) continue;
                    SlopePenalty = 1.0 + Slope * 2.5;
                }
                const double Candidate = Cost + StepDist * SlopePenalty;
                const FRouteNode* Known = Nodes.Find(Next);
                if (Known && (Known->bClosed || Known->Cost <= Candidate)) continue;
                FRouteNode& Neighbor = Nodes.FindOrAdd(Next);
                Neighbor.Cost = Candidate;
                Neighbor.Parent = Cell;
                Open.HeapPush(FFrontierEntry{Next, Candidate + FVector2D::Distance(Point, Destination)});
            }
        }
    }
    return {};
}
