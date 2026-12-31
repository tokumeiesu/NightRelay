#include "NRRoadEarthwork.inl"
namespace NRFormation {
inline FPage ReadPage(const TArray<TSharedPtr<FJsonValue>>& Roads,
                      const TArray<TSharedPtr<FJsonValue>>& Buildings,double Extent){
    auto Sheet=MakeShared<FSheet,ESPMode::ThreadSafe>();
    Sheet->Roads.Reserve(FMath::Min(32000,Roads.Num()));
    for(const auto& Value:Roads){
        NRRoadRuntime::FSpan R;
        if(!R.Read(Value)||R.Steps||R.NonMotor||R.Foot||R.Length<45.)continue;
        if(FMath::Max(FMath::Abs(R.A.X),FMath::Abs(R.A.Y))>Extent+510000.||
           FMath::Max(FMath::Abs(R.B.X),FMath::Abs(R.B.Y))>Extent+510000.)continue;
        const double Half=R.Width*50.;
        if(R.Tube){
            // The trench and portal cutter retain the source elevations.
            Sheet->Structures.Add({R.A,R.B,Half+190.,1250.});
            continue;
        }
        if(R.Deck){
            // Low/medium river & road bridges (<=6.5m) connect bank-to-bank flat.
            // Do NOT guard them against earthwork mounds; instead record a downward
            // deck ceiling so DEM humps poking through approaches or twin medians are shaved.
            const bool bLowBridge=!R.Foot&&!R.Steps&&R.Grade<=1&&FMath::Max(R.Rise0,R.Rise1)>20.&&FMath::Max(R.Rise0,R.Rise1)<=650.;
            if(bLowBridge){
                Sheet->Bridges.Add({R.A,R.B,Half+180.,R.Rise0,R.Rise1,0.,0.});
                if(R.Rise0<=35.)Sheet->Landings.Add({R.A,R.B,Half});
                if(R.Rise1<=35.)Sheet->Landings.Add({R.B,R.A,Half});
            }else if(!R.InferredDeckHeight){
                Sheet->Structures.Add({R.A,R.B,Half+100.,940.});
            }else{
                auto Seat=[&](FVector2D Joint,FVector2D Deck,double Rise,bool Portal){
                    if(Portal&&Rise<=35.){
                        Sheet->Landings.Add({Joint,Deck,Half});return;
                    }
                    if(Rise<135.)Sheet->Structures.Add({Joint,FMath::Lerp(Joint,Deck,FMath::Min(1.,460./R.Length)),Half+135.,1150.});
                };
                Seat(R.A,R.B,R.Rise0,R.PortalA);
                Seat(R.B,R.A,R.Rise1,R.PortalB);
            }
            continue;
        }
        if(R.Grade!=0||R.Width<2.15)continue;
        const auto& Row=Value->AsObject();
        FString Category;Row->TryGetStringField(TEXT("class"),Category);
        if(Category==TEXT("construction")||Category==TEXT("proposed")||Category==TEXT("platform")||
           Category==TEXT("rail")||Category==TEXT("tram")||Category==TEXT("raceway"))continue;
        const double MaxGrade=R.Fast?.068:R.Avenue?.088:R.Urban?.108:.125;
        auto Hub=[&](bool Fork,double Radius){
            return Fork?FMath::Max(Half+65.,FMath::Clamp(Radius,0.,19.)*100.):0.;
        };
        Sheet->Roads.Add({R.A,R.B,Half,MaxGrade,Hub(R.Branch0,R.ApronA),Hub(R.Branch1,R.ApronB)});
    }
    for(const auto& Item:Buildings){
        const TSharedPtr<FJsonObject>* Obj=nullptr;const TArray<TSharedPtr<FJsonValue>>* Ring=nullptr;
        if(!Item.IsValid()||!Item->TryGetObject(Obj)||!Obj||!Obj->IsValid()||
           !(*Obj)->TryGetArrayField(TEXT("ring"),Ring)||!Ring||Ring->Num()<3||Ring->Num()>256)continue;
        FVector2D Lo(1.e12,1.e12),Hi(-1.e12,-1.e12),P;bool Valid=true;
        FParcel Parcel;Parcel.Ring.Reserve(Ring->Num());
        for(const auto& V:*Ring){
            if(!Point(V,P)){Valid=false;break;}
            if(Parcel.Ring.IsEmpty()||(Parcel.Ring.Last()-P).SizeSquared()>1.)Parcel.Ring.Add(P);
            Lo.X=FMath::Min(Lo.X,P.X);Lo.Y=FMath::Min(Lo.Y,P.Y);
            Hi.X=FMath::Max(Hi.X,P.X);Hi.Y=FMath::Max(Hi.Y,P.Y);
        }
        if(Valid&&Parcel.Ring.Num()>=3&&(Hi-Lo).Size()<24000.){
            Parcel.Min=Lo;Parcel.Max=Hi;
            Sheet->Lots.Add(MoveTemp(Parcel));
        }
    }
    return Sheet;
}
}
void ANRGameMode::BuildLocalRoadGrade(const TSharedPtr<FJsonObject>& Root){
    LocalRoadGrade.Reset();FlatBridgeDatums.Reset();GradedSections.Reset();RoadFormation.Reset();
    if(GridN<9||TileGrid<2||TileWidth<1||!Root.IsValid()||Root->HasField(TEXT("measuredLocalGeo")))return;
    auto Survey=MakeShared<NRFormation::FSurvey,ESPMode::ThreadSafe>();
    const double Step=RegionSize*100./(GridN-1),Half=RegionSize*50.;
    if(!FMath::IsFinite(Step)||Step<25.||Step>8500.)return;
    Survey->Grid=GridN;Survey->Step=Step;Survey->Extent=Half;
    Survey->Sections=TileWidth;Survey->Side=TileGrid-1;
    const auto& Datum=CollisionHeights.Num()==Heights.Num()?CollisionHeights:Heights;
    Survey->Raw.Reserve(Datum.Num());
    for(double H:Datum)Survey->Raw.Add((H-ReferenceHeight)*100.);
    for(const auto& G:RiverRoadSupports){
        Survey->Supports.Add({G.Joint,G.End,G.HalfWidth+NRBridgeGrade::VehicleMarginCm,NRBridgeGrade::BlendWidthCm});
    }
    auto& Protected=Survey->Locked;
#include "NRLocalRoadGrade.inl"
    Survey->BuildGuide();
    RoadFormation=MakeShared<NRFormation::FState>();
    auto& State=*RoadFormation;
    State.Source=Survey;State.Sheets.SetNum(TileWidth*TileWidth);
    int32 Count=0;
    for(int32 Section=0;Section<State.Sheets.Num();++Section)if(const auto* T=ObjectTiles.Find(Section)){
        State.Sheets[Section]=NRFormation::ReadPage(T->Roads,T->Buildings,Half);
        Count+=State.Sheets[Section]->Roads.Num()+State.Sheets[Section]->Landings.Num();
    }
    if(!Count)return;
    NRFormation::FRequest Input;Input.Source=State.Source;Input.Sheets=State.Sheets;
    auto Result=NRFormation::FGrader(Input).Solve();
    GradedSections=MoveTemp(Result.Owners);
    LocalRoadGrade=MoveTemp(Result.Cells);
    FlatBridgeDatums=MoveTemp(Result.Bridges);
    UE_LOG(LogTemp,Display,TEXT("NightRelay road earthwork | %d ground spans | %d adapted cells | peak cut/fill %.1f cm | source DEM unchanged"),
        Count,LocalRoadGrade.Num(),Result.Peak);
}
bool ANRGameMode::WaitingForFormation(int32 Section)const{
    return RoadFormation&&Section!=INDEX_NONE&&
        (RoadFormation->Processing==Section||RoadFormation->Pending.Contains(Section)||
         (RoadFormation->Next&&RoadFormation->Next->Delivery==Section));
}
void ANRGameMode::QueueRoadFormation(int32 Section,const TArray<TSharedPtr<FJsonValue>>& IncomingLots){
    if(!RoadFormation||!RoadFormation->Sheets.IsValidIndex(Section))return;
    const auto* Tile=ObjectTiles.Find(Section);if(!Tile)return;
    auto& State=*RoadFormation;
    auto Page=NRFormation::ReadPage(Tile->Roads,
        IncomingLots.Num()>Tile->Buildings.Num()?IncomingLots:Tile->Buildings,State.Source->Extent);
    const bool Existing=State.Sheets[Section]&&(!State.Sheets[Section]->Roads.IsEmpty()||!State.Sheets[Section]->Landings.IsEmpty());
    State.Sheets[Section]=Page;
    if(!Existing&&Page->Roads.IsEmpty()&&Page->Landings.IsEmpty()&&!GradedSections.Contains(Section))return;
    State.Pending.AddUnique(Section);
}
void ANRGameMode::UpdateRoadFormation(){
    if(!RoadFormation||!RoadFormation->Source||!GetWorld())return;
    auto& State=*RoadFormation;
    if(State.Next){
        if(State.Pending.Contains(State.Next->Delivery))CancelRoadPublication();
        else{PrepareRoadPublication();return;}
    }
    if(State.Job.IsValid()){
        if(!State.Job.IsReady())return;
        const int32 Finished=State.Processing;
        auto Result=State.Job.Get();State.Job=TFuture<NRFormation::FResult>();State.Processing=INDEX_NONE;
        Viaducts.Dirty=true;
        if(!State.Pending.Contains(Finished)&&!Result.Changed.IsEmpty()){
            BeginRoadPublication(Finished,MoveTemp(Result));return;
        }
    }
    if(State.Pending.IsEmpty())return;
    const auto* PC=GetWorld()->GetFirstPlayerController();
    const APawn* Player=PC?static_cast<APawn*>(PC->GetPawn()):nullptr;
    const FVector2D Origin=Player?FVector2D(Player->GetActorLocation()):FVector2D::ZeroVector;
    int32 Pick=0;
    for(int32 I=1;I<State.Pending.Num();++I)
        if((TileCenter(State.Pending[I])-Origin).SizeSquared()<(TileCenter(State.Pending[Pick])-Origin).SizeSquared())Pick=I;
    State.Processing=State.Pending[Pick];State.Pending.RemoveAtSwap(Pick,1,EAllowShrinking::No);
    NRFormation::FRequest Input;Input.Source=State.Source;Input.Sheets=State.Sheets;Input.Update=State.Processing;
    const auto Bounds=State.Source->Bounds(Input.Update);
    // Protect contact at live bridge ends. These pads retain the previous
    // engineered height, which can differ substantially from the raw DEM.
    for(const auto& Entry:Viaducts.Profiles){
        const auto Row=Entry.Value.Source.Pin();NRRoadRuntime::FSpan R;
        if(!Row||!R.Read(Row)||(!R.PortalA&&!R.PortalB))continue;
        auto Pin=[&](FVector2D Joint,FVector2D Other){
            const auto B=Joint+(Other-Joint).GetSafeNormal()*FMath::Min(525.,R.Length);
            Input.CommittedSeats.Add({Joint,B,R.Width*55.+100.,1390.});
        };
        if(R.PortalA)Pin(R.A,R.B);
        if(R.PortalB)Pin(R.B,R.A);
    }
    for(int32 Y=Bounds.Min.Y;Y<Bounds.Max.Y;++Y)for(int32 X=Bounds.Min.X;X<Bounds.Max.X;++X){
        const FIntPoint Key(X,Y);
        if(const auto* Old=LocalRoadGrade.Find(Key))Input.Previous.Add(Key,*Old);
    }
    // This job captures only immutable, owned numeric data. A warp drops
    // the future with the old window; a superseded page is never installed.
    State.Job=Async(EAsyncExecution::ThreadPool,[Input=MoveTemp(Input)](){
        return NRFormation::FGrader(Input).Solve();
    });
}
#include "NRRoadPublication.inl"
