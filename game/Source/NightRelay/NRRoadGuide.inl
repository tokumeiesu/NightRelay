if(CorridorGraph.Railway.Managed.Contains(Row.Id)){
    if(const auto* Exit=CorridorGraph.Railway.Access.Find(Row.Id)){
        G=Exit->Entrance;F=Exit->Front;S=FVector::CrossProduct(Up,F);
        const FLinearColor Aqua(.025f,.265f,.306f);
        for(double Side:{-1.,1.}){
            const auto A=G+S*(Side*119.);
            for(double L:{-357.,-32.})Pipe(A+F*L,A+F*L+Up*292.,6.,Anodized);
            Pipe(A-F*20.+Up*101.,A-F*352.+Up*101.,4.,Steel);
            NRRoadRuntime::Panel(TransitGlass,A-F*20.+Up*104.,A-F*358.+Up*104.,
                A-F*358.+Up*291.,A-F*20.+Up*291.,FLinearColor::White,Side<0.);
        }
        Piece(G-F*182.+Up*291.,F,S,411.,261.,10.,Graphite);
        Piece(G-F*182.+Up*301.,F,S,415.,262.,10.,Aqua);
        BoardFace(G+Up*260.,F,242.,56.,Porcelain);
        Letter(G+F*3.+S*17.+Up*268.,F,Row.Label,175.,19.,FColor(19,34,38));
        Letter(G+F*3.+S*17.+Up*247.,F,Row.Secondary,176.,11.,FColor(26,48,62));
        BoardFace(G+F*4.-S*95.+Up*260.,F,40.,40.,Aqua);
        Letter(G+F*6.-S*95.+Up*260.,F,Row.Route.IsEmpty()?FString(TEXT("M")):Row.Route,34.,18.);
        for(int K=-2;K<=2;++K)Tactile(G+F*23.+S*(K*30.-15.),G+F*23.+S*(K*30.+15.),S,F,1);
    }
    for(const auto& H:CorridorGraph.Railway.Platforms)if(H.Name==Row.Label&&FVector::Dist2D(H.Track,XY)<15200.){
        const auto Face=-H.Side;
        for(double X:{-.53,.53}){
            const auto Board=H.Center+H.Facing*(X*H.Half)+Up*310.;
            BoardFace(Board,Face,318.,73.,Enamel);
            Letter(Board+Face*3.,Face,Row.Label,295.,25.);
            for(double Side:{-1.,1.})Pipe(Board+H.Facing*(Side*116.)+Up*36.,Board+H.Facing*(Side*116.)+Up*75.,4.,Anodized);
        }
        break;
    }
    if(Data.I.Num()>Old)++RoadFixtureDrawn;
    continue;
}
if(!Bearing||Row.Label.IsEmpty())continue;
const bool Transit=Row.Use.StartsWith(TEXT("transit:"));
const bool Entrance=Row.Use==TEXT("transit:entrance")||Row.Use==TEXT("transit:metro");
const bool Motor=Row.bHighway||Row.Use==TEXT("parking")||Row.Grade>0;
bool Portal=Motor;
const bool Bus=Row.Use==TEXT("transit:bus");

auto StationRow=Row;
// Older cached pages did not carry a separate physical station attachment.
// Join a named station to the nearest non-tram running track only.
if(Row.Use==TEXT("transit:rail")&&!Row.bStationGeometry&&(!Row.StopLink.Linked||Row.StopLink.Mode!=TEXT("rail"))){
    double BestRail=FMath::Square(8350.);
    for(const auto& TrackRow:RoadFixtureRows){
        if(TrackRow.Kind!=Fixture::Railway||TrackRow.bStreetRail||TrackRow.Grade<0)continue;
        for(int32 I=1;I<TrackRow.Shape.Num();++I){
            FVector A,B;
            if(!LocalPosition(TrackRow.Shape[I-1],A)||!LocalPosition(TrackRow.Shape[I],B))continue;
            const FVector2D D(B-A),At=FVector2D(XY-A);
            if(D.SizeSquared()<FMath::Square(250.))continue;
            const double T=FMath::Clamp(FVector2D::DotProduct(At,D)/D.SizeSquared(),0.,1.);
            const FVector2D Residual=At-D*T;
            if(Residual.SizeSquared()>=BestRail)continue;
            BestRail=Residual.SizeSquared();
            StationRow.bStationGeometry=true;
            StationRow.StationGeo=FMath::Lerp(TrackRow.Shape[I-1],TrackRow.Shape[I],T);
            StationRow.StationGrade=TrackRow.Grade;
            StationRow.StationRise=TrackRow.Grade>0?100.*(TrackRow.MappedHeight>0.?TrackRow.MappedHeight:3.8+1.75*TrackRow.Grade):0.;
            StationRow.StationAxis=FMath::Fmod(FMath::RadiansToDegrees(FMath::Atan2(D.Y,D.X))+360.,360.);
            StationRow.StationHand=FVector2D::CrossProduct(D,Residual)>0.?1.:-1.;
        }
    }
}
const bool Platform=StationRow.bStationGeometry||(Row.StopLink.Linked&&(Row.StopLink.Mode==TEXT("rail")||Row.StopLink.Mode==TEXT("tram")));
bool Compact=false;
if(Platform&&StationRow.StationGrade>=0){
    #include "NRStationPlatform.inl"
    if(Data.I.Num()>Old)++RoadFixtureDrawn;
    continue;
}
if(Row.Grade>0){
    if(Transit)continue;
    FFixtureSurface SurfaceRow;
    if(!ReadMatchedRoad(XY,F,Row.Grade,false,SurfaceRow))continue;
    FVector Deck;
    if(!DeckGround(FVector(SurfaceRow.Mid,SurfaceRow.Z),Row.Grade,Row.Bearing,Deck))continue;
    const double W=SurfaceRow.Width*50.;
    if(W<165.||!UpperDeckClear(Deck,825.))continue;
    // Bolt feet onto the outside parapets. No posts descending to ground.
    G=Deck+S*(PostHand*(W+5.));Mate=Deck-S*(PostHand*(W+5.));
    if(!UpperDeckClear(G,825.)||!UpperDeckClear(Mate,825.))continue;
}else{
    if(!FindStreetSite(Row,XY,F,G,Transit,Entrance,Portal,false,PostHand,Mate)){
        Compact=Bus&&Row.Shelter>1;
        if((!Portal&&!Compact)||!FindStreetSite(Row,XY,F,G,Transit,Entrance,false,false,PostHand,Mate,Compact))continue;
        Portal=false;
    }
    S=FVector::CrossProduct(Up,F);
}
if(Entrance){
    #include "NRMetroEntrance.inl"
}else if(Bus){
    #include "NRBusStop.inl"
}else if(Transit){
    // One slim, double-sided stop flag on the pavement.
    Pipe(G,G+Up*295.,5.8,Steel);
    Piece(G,F,S,23.,23.,26.,Anodized);
    for(double Hand:{-1.,1.}){
        const auto Normal=F*Hand;
        const auto Center=G+Normal*16.+Up*251.;
        BoardFace(Center,Normal,143.,65.,Row.Use==TEXT("transit:bus")?MotorGreen:Enamel);
        Letter(Center+Normal*2.,Normal,Row.Label,129.,21.);
    }
}else{
    const double Width=Portal?FVector::Dist2D(G,Mate):0.;
    const FString MainName=Row.Primary.IsEmpty()?Row.Label:Row.Primary;
    const FString Translation=Row.Secondary==MainName?FString():Row.Secondary;
    const double DeckZ=Portal?FMath::Max(G.Z,Mate.Z):G.Z;
    const auto White=Porcelain;
    const FLinearColor Paint=Row.Detail==1?MotorGreen:Row.Detail==2?FLinearColor(.80f,.55f,.049f):Enamel;
    const FColor Type=Row.Detail==2?FColor::Black:FColor::White;
    auto Mast=[&](FVector Foot){
        const auto Top=FVector(Foot.X,Foot.Y,DeckZ+781.);
        Piece(Foot,F,S,45.,45.,8.,Steel);
        Pipe(Foot,Top,13.,Steel);
        for(double H:{34.,592.,719.,774.}){
            auto Start=Top-Up*(781.-H);
            Pipe(Start,Start+Up*7.,15.5,Anodized);
        }
    };
    Mast(G);if(Portal)Mast(Mate);
    const double Offset=Portal?Width*.5:290.;
    const auto Center=FVector(G.X,G.Y,DeckZ+660.)-S*(PostHand*Offset)+F*26.;
    for(double H:{595.,722.}){
        const auto A=FVector(G.X,G.Y,DeckZ+H);
        Pipe(A,A-S*PostHand*(Portal?Width:506.),10.,Steel);
        if(Portal)Pipe(A+Up*21.,A+Up*21.-S*(PostHand*Width),5.,Anodized);
    }
    if(Motor){
        const bool Paired=!Row.Extra.IsEmpty();
        const double Span=Portal?FMath::Clamp(Width-62.,435.,1230.):518.;
        const double W=Paired?Span*.48:FMath::Min(526.,Span);
        auto Panel=[&](FVector C,int Arrow,FString Title,FString En,FString Route,FString Number,FString Exit){
            BoardFace(C,F,W,214.,Paint);
            const double Side=Arrow>0?-1.:1.;
            const FVector Axis=Arrow==0?Up:(Up-S*double(Arrow)*.68).GetSafeNormal();
            const auto A=C+F*2.+S*(Side*W*.303)-Up*35.;
            BoardArrow(A,F,Axis,101.,10.,White);
            const auto Words=C+F*3.-S*(Side*W*.103);
            const double Line=W*.69;
            if(!Exit.IsEmpty()&&Exit!=Title){
                Letter(Words+Up*68.,F,Exit,Line,31.,Type);
                Letter(Words+Up*19.,F,Title,Line,28.,Type);
            }else Letter(Words+Up*42.,F,Title,Line,43.,Type);
            Letter(Words-Up*21.,F,En,Line,21.,Type);
            const auto Badge=C+F*14.-S*(Side*W*.28)-Up*67.;
            if(!Number.IsEmpty()){ 
                BoardFace(Badge,F,W*.27,43.,Porcelain);
                Letter(Badge+F*2.,F,Number,W*.23,24.,FColor(4,76,42));
            }
            if(!Route.IsEmpty()&&Route!=Title)Letter(C+F*3.-Up*67.,F,Route,W*.25,22.,Type);
            if(Row.DistanceM>0)Letter(C+F*3.+S*(Side*W*.30)-Up*67.,F,FString::Printf(TEXT("%d m"),int32(Row.DistanceM)),W*.26,19.,Type);
        };
        const auto D=S*((Row.Arrow>0?-1.:1.)*(Paired?Span*.253:0.));
        Panel(Center+D,Row.Arrow,MainName,Translation,Row.Route,Row.ExitNumber,Row.ExitName);
        if(Paired)Panel(Center-D,Row.ExtraArrow,Row.Extra,Row.ExtraSecondary,Row.ExtraRoute,Row.ExtraNumber,FString());
        for(double K:{-.35,.35}){
            const auto P=Center+S*(K*Span)+Up*120.;
            Pipe(P-F*42.,P+F*50.,3.,Anodized);
            Piece(P+F*42.,F,S,21.,72.,8.,Graphite);
            Piece(P+F*42.-Up*2.,F,S,16.,62.,2.,White);
        }
    }else{
        BoardFace(Center,F,418.,292.,Paint);
        const auto Junction=Center+F*2.-Up*90.;
        const FLinearColor Ink=Row.Detail==2?Graphite:White;
        const bool Ahead=Row.Arrow==0||(!Row.Extra.IsEmpty()&&Row.ExtraArrow==0)||!Row.Straight.IsEmpty();
        if(Ahead)BoardArrow(Junction-Up*39.,F,Up,199.,11.,Ink);
        else Piece(Junction-Up*39.,F,S,2.,11.,45.,Ink);
        auto Direction=[&](int Turn,const FString& Title,const FString& En,const FString& Route){
            if(Title.IsEmpty())return;
            if(Turn)BoardArrow(Junction,F,-S*double(Turn),173.,10.,Ink);
            const auto P=Center+F*3.+(Turn?-S*double(Turn)*113.-Up*9.:Up*109.);
            Letter(P,F,Title,Turn?164.:355.,Turn?28.:32.,Type);
            Letter(P-Up*(Turn?36.:37.),F,En,Turn?166.:335.,17.,Type);
            if(!Route.IsEmpty()&&Route!=Title){
                const auto B=Turn?P+Up*64.:P-Up*109.-S*58.;
                BoardFace(B+F*12.,F,86.,43.,Route.StartsWith(TEXT("E"))?MotorGreen:Enamel);
                Letter(B+F*14.,F,Route,79.,23.);
            }
        };
        Direction(Row.Arrow,MainName,Translation,Row.Route);
        Direction(Row.ExtraArrow,Row.Extra,Row.ExtraSecondary,Row.ExtraRoute);
        Direction(0,Row.Straight,FString(),FString());
    }
}
