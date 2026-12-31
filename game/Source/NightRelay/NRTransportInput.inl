// Strip identity is geometric. Road names, paint, source ids, lane counts and
// the direction in which a provider digitised a way are NOT physical layers.
// Do this before indexing traffic, supports or mesh batches, including snapshots.
namespace NRTransportInput {
using FRow = TSharedPtr<FJsonValue>;
using FSpan = NRRoadRuntime::FSpan;

struct FPhysicalWay {
    FVector2D A, B;
    double RiseA, RiseB;
    int32 Layer, RowIndex, Rank;
    FPhysicalWay(const FSpan& S, int32 Id, int32 Quality)
        : A(S.A), B(S.B), RiseA(S.Rise0), RiseB(S.Rise1),
          Layer(S.Grade * 32 + (S.Deck ? 1 : 0) + (S.NonMotor ? 2 : 0) +
                (S.Steps ? 4 : 0) + (S.Foot ? 8 : 0)), RowIndex(Id), Rank(Quality) {}

    bool Coincides(const FPhysicalWay& Other) const {
        if (Layer != Other.Layer) return false;
        // Match the two ends independently (including sub-metre pieces).
        const double Tolerance = FMath::Min(28., .12 * (A-B).Size());
        const double R2 = Tolerance * Tolerance;
        auto Same = [&](FVector2D P, FVector2D Q, double H, double K) {
            return (A-P).SizeSquared() <= R2 && (B-Q).SizeSquared() <= R2 &&
                FMath::Abs(RiseA-H) < 24. && FMath::Abs(RiseB-K) < 24.;
        };
        return Same(Other.A, Other.B, Other.RiseA, Other.RiseB) ||
               Same(Other.B, Other.A, Other.RiseB, Other.RiseA);
    }
};

static int32 Ranking(const FSpan& S, const FJsonObject& J) {
    FString Width;
    J.TryGetStringField(TEXT("widthEvidence"), Width);
    const int32 Proof = Width==TEXT("survey") ? 3 : Width==TEXT("mapped") ? 2 : 1;
    return (S.Deck && !S.InferredDeckHeight ? 10000000 : 0) + Proof*1000000 +
        (S.HasChain ? 100000 : 0) + (S.DeckLanes>0 ? 10000 : 0) +
        (S.OneWay ? 5000 : 0) + FMath::RoundToInt32(S.Width*100.);
}

static void MergeMetadata(FJsonObject& Into, const FJsonObject& From) {
    // Keep orientation-dependent joins, portals, grades and shoulders together.
    // Cosmetic metadata can decorate a surviving way, never extrude a second one.
    for (const TCHAR* Key : { TEXT("roadName"), TEXT("ref"), TEXT("segId"), TEXT("surface"),
            TEXT("speedLimit"), TEXT("mappedLanes"), TEXT("deckLanes"), TEXT("lanes") }) {
        if (Into.HasField(Key)) continue;
        if (const auto* Value = From.Values.Find(Key)) Into.SetField(Key, *Value);
    }
}

static void Canonicalize(FJsonObject& Root, const TArray<FRow>& Rows) {
    TArray<FRow> Unique;
    TArray<FPhysicalWay> Ways;
    TMap<FIntPoint, TArray<int32,TInlineAllocator<2>>> Midpoints;
    Unique.Reserve(Rows.Num());
    Ways.Reserve(Rows.Num());
    for (const FRow& Row : Rows) {
        FSpan S;
        // Tunnel rows have separately connected mouths and excavation profiles.
        if (!S.Read(Row) || S.Tube) { Unique.Add(Row); continue; }
        const auto& J = Row->AsObject();
        FPhysicalWay Way(S, Unique.Num(), Ranking(S,*J));
        const FIntPoint Cell(FMath::FloorToInt32((S.A.X+S.B.X)/200.),
                             FMath::FloorToInt32((S.A.Y+S.B.Y)/200.));
        int32 Match = INDEX_NONE;
        for (int32 X=-1; X<=1 && Match==INDEX_NONE; ++X)
            for (int32 Y=-1; Y<=1 && Match==INDEX_NONE; ++Y)
                if (const auto* Nearby = Midpoints.Find(Cell+FIntPoint(X,Y)))
                    for (int32 K : *Nearby)
                        if (Ways[K].Coincides(Way)) { Match=K; break; }
        if (Match == INDEX_NONE) {
            Midpoints.FindOrAdd(Cell).Add(Ways.Add(Way));
            Unique.Add(Row);
            continue;
        }
        auto& Kept = Ways[Match];
        FRow& Owner = Unique[Kept.RowIndex];
        if (Way.Rank > Kept.Rank) {
            MergeMetadata(*J, *Owner->AsObject());
            Way.RowIndex = Kept.RowIndex;
            Kept = Way;
            Owner = Row;
        } else MergeMetadata(*Owner->AsObject(), *J);
    }
    if (Unique.Num() == Rows.Num()) return;
    UE_LOG(LogTemp,Display,TEXT("NightRelay physical transport | %d source rows, %d unique, %d merged"),
           Rows.Num(), Unique.Num(), Rows.Num()-Unique.Num());
    Root.SetArrayField(TEXT("roads"), MoveTemp(Unique));
}
} // namespace NRTransportInput
