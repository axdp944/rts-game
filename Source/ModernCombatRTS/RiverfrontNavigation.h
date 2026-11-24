#pragma once

#include "CoreMinimal.h"

class ARiverfrontEnvironment;

TArray<FVector2D> FindRiverfrontPath(const ARiverfrontEnvironment& Environment,
    FVector2D Start, FVector2D Destination, float Clearance);
