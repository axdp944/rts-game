#include "RiverfrontNavigation.h"

#include "Algo/Reverse.h"
#include "RiverfrontEnvironment.h"

namespace
{
constexpr double Cell = 3.0;
constexpr int32 Width = 83;
constexpr int32 Height = 56;
constexpr double MinX = -129;
constexpr double MinY = -100;

FVector2D ToWorld(int32 Index)
{
    return FVector2D(MinX + (Index % Width) * Cell, MinY + (Index / Width) * Cell);
}

int32 ClosestCell(const ARiverfrontEnvironment& Environment, FVector2D Position, float Clearance, int32 SearchRadius)
{
    const int32 X = FMath::Clamp(FMath::RoundToInt((Position.X - MinX) / Cell), 0, Width - 1);
    const int32 Y = FMath::Clamp(FMath::RoundToInt((Position.Y - MinY) / Cell), 0, Height - 1);
    int32 Result = INDEX_NONE;
    double Best = TNumericLimits<double>::Max();
    for (int32 Row = FMath::Max(0, Y - SearchRadius); Row <= FMath::Min(Height - 1, Y + SearchRadius); ++Row)
    {
        for (int32 Col = FMath::Max(0, X - SearchRadius); Col <= FMath::Min(Width - 1, X + SearchRadius); ++Col)
        {
            const int32 I = Col + Row * Width;
            const FVector2D Candidate = ToWorld(I);
            const double Distance = FVector2D::DistSquared(Candidate, Position);
            if (Distance < Best && Environment.CanMoveTo(Candidate, Clearance))
            {
                Result = I;
                Best = Distance;
            }
        }
    }
    return Result;
}
}

TArray<FVector2D> FindRiverfrontPath(const ARiverfrontEnvironment& Environment,
    FVector2D Start, FVector2D Destination, float Clearance)
{
    if (!Environment.CanMoveTo(Destination, Clearance))
    {
        return {};
    }
    const int32 First = ClosestCell(Environment, Start, Clearance, 2);
    const int32 Goal = ClosestCell(Environment, Destination, Clearance, 2);
    if (First == INDEX_NONE || Goal == INDEX_NONE)
    {
        return {};
    }

    TArray<double> Cost;
    TArray<int32> Parent;
    TArray<int32> Open = {First};
    TBitArray<> Closed(false, Width * Height);
    Cost.Init(TNumericLimits<double>::Max(), Width * Height);
    Parent.Init(INDEX_NONE, Width * Height);
    Cost[First] = 0.0;

    const FVector2D GoalPosition = ToWorld(Goal);
    while (!Open.IsEmpty())
    {
        int32 BestIndex = 0;
        double BestScore = TNumericLimits<double>::Max();
        for (int32 I = 0; I < Open.Num(); ++I)
        {
            const int32 Candidate = Open[I];
            const double Score = Cost[Candidate] + FVector2D::Distance(ToWorld(Candidate), GoalPosition);
            if (Score < BestScore)
            {
                BestScore = Score;
                BestIndex = I;
            }
        }
        const int32 Current = Open[BestIndex];
        Open.RemoveAtSwap(BestIndex);
        if (Current == Goal)
        {
            TArray<FVector2D> Result;
            Result.Add(Destination);
            for (int32 Node = Goal; Node != First; Node = Parent[Node])
            {
                Result.Add(ToWorld(Node));
            }
            Algo::Reverse(Result);
            return Result;
        }
        Closed[Current] = true;
        const int32 X = Current % Width;
        const int32 Y = Current / Width;
        for (int32 DY = -1; DY <= 1; ++DY)
        {
            for (int32 DX = -1; DX <= 1; ++DX)
            {
                const int32 NX = X + DX;
                const int32 NY = Y + DY;
                if ((DX == 0 && DY == 0) || NX < 0 || NX >= Width || NY < 0 || NY >= Height)
                {
                    continue;
                }
                const int32 Next = NX + NY * Width;
                if (Closed[Next] || !Environment.CanMoveTo(ToWorld(Next), Clearance))
                {
                    continue;
                }
                if (DX != 0 && DY != 0 &&
                    (!Environment.CanMoveTo(ToWorld(NX + Y * Width), Clearance) ||
                     !Environment.CanMoveTo(ToWorld(X + NY * Width), Clearance)))
                {
                    continue;
                }
                const double NewCost = Cost[Current] + ((DX != 0 && DY != 0) ? Cell * UE_SQRT_2 : Cell);
                if (NewCost < Cost[Next])
                {
                    Parent[Next] = Current;
                    Cost[Next] = NewCost;
                    Open.AddUnique(Next);
                }
            }
        }
    }
    return {};
}
