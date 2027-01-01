#pragma once
#include "CoreMinimal.h"
// Candidate points in metres relative to a local origin. Input XYZW: four edge heights;
// metadata XYZW: reference height, spacing, kind (0 invalid, 1 hole, 2 rise), center height.
// Result X: 1 hole, 2 diagnostic rise, 0 rejected; Y: proposed ground height.
// Triangles: four sets of A,B,C,query per candidate, metres in candidate-local coordinates.
// CPU must revalidate; a rise is NEVER automatically removed.
NRREPAIRCOMPUTE_API void NRDispatchRoadHoles(TArray<FVector4f> Edges,TArray<FVector4f> Meta,TArray<FVector4f> Triangles,TFunction<void(TArray<FVector2f>)> Complete);
