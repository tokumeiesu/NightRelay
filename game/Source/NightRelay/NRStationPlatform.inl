// Local axes are along the selected track, away from the train and up.
// The stop reference is the door centre, never the station-name centroid.
const bool Tram=Row.StopLink.Mode==TEXT("tram");
#include "NRIslandPlatformPlan.inl"
FVector Track,RailBase;
double End=0.,Width=0.,Gap=0.,Ramp=0.;
const double Rise=Tram?31.:NRTransportRail::FPlatform::StepHeight;
bool bIsland=false,Elevated=false;
const bool Close=FVector::Dist2D(XY,Focus)<15500.;
const auto Direction=NRRoadFixture::Facing(StationRow.bStationGeometry?StationRow.StationAxis:Row.StopLink.Axis);
const FVector LegacyAxis(Direction.x,Direction.y,0.);
auto PlatformGround=[&](const FVector& QueryXY,FVector& OutP,double& OutNormal,bool bAllowCorridorDeck)->bool{
    if(Ground(QueryXY,OutP,OutNormal))return true;
    if(!bAllowCorridorDeck||bEarthPreview)return false;
    FVector At=QueryXY;At.Z=RoadFixtureFocus.Z;FHitResult Hit;
    if(GetWorld()->LineTraceSingleByChannel(Hit,At+FVector(0,0,1800.),At-FVector(0,0,1800.),ECC_Visibility,Query)&&
       FMath::IsFinite(Hit.ImpactNormal.Z)&&Hit.ImpactNormal.Z>=0.80){
        for(const auto& W:CorridorGraph.Meshes){
            if(Hit.GetComponent()==W.Get()){
                OutNormal=Hit.ImpactNormal.Z;OutP=Hit.ImpactPoint;return !OutP.ContainsNaN();
            }
        }
    }
    double DeckZ=0.;
    if(CorridorGraph.SampleDeckSurface(FVector2D(QueryXY.X,QueryXY.Y),FVector2D(LegacyAxis.X,LegacyAxis.Y),450.,DeckZ)){
        OutP=FVector(QueryXY.X,QueryXY.Y,DeckZ);OutNormal=1.;return true;
    }
    if(TerrainAt(QueryXY,OutP)){OutNormal=1.;return true;}
    return false;
};
bool RejectedHeights=false;
double LaneHeightDelta=0.;
FString SkipReason=TEXT("no-ground");
for(bool UseIsland:{true,false}){
    if(UseIsland&&IslandPlan.Width<=0.)continue;
    if(UseIsland)Track=IslandPlan.Rail;
    else if(!LocalPosition(StationRow.bStationGeometry?StationRow.StationGeo:Row.StopLink.Center,Track)||FVector::Dist2D(Track,XY)>9000.)continue;
    double NormalZ=0.;
    if(!PlatformGround(Track,RailBase,NormalZ,true)||NormalZ<.92)continue;
    const auto LayoutAxis=UseIsland?IslandPlan.Along:LegacyAxis;
    Gap=UseIsland?185.:Tram?149.:NRTransportRail::FPlatform::TrainClear;
    Elevated=UseIsland?IslandPlan.Grade>0:StationRow.bStationGeometry&&StationRow.StationGrade>0;
    Ramp=UseIsland?0.:Tram?210.:Elevated?FMath::Max(1050.,StationRow.StationRise*2.45):505.;
    if(UseIsland){
        // These heights are the same terrain anchor used by the renderer of
        // both rail heads. A shared flat floor cannot bridge inconsistent
        // elevated rail levels without independently corroborated profiles.
        for(const double StationT:{-900.,0.,900.}){
            const auto RailA=IslandPlan.Rail+IslandPlan.Along*StationT;
            const auto RailB=RailA+IslandPlan.Across*(IslandPlan.Width+370.);
            FVector AHeight,BHeight;
            if(!TerrainAt(RailA,AHeight)||!TerrainAt(RailB,BHeight)){RejectedHeights=true;break;}
            LaneHeightDelta=FMath::Max(LaneHeightDelta,FMath::Abs(AHeight.Z-BHeight.Z));
        }
        if(RejectedHeights||LaneHeightDelta>45.){
            RejectedHeights=true;
            if(FApp::IsUnattended()&&IslandPlan.Primary)UE_LOG(LogTemp,Display,TEXT("NightRelay island rejected | %s | rail level mismatch %.1f cm | retain fallback platform"),*Row.Label,LaneHeightDelta);
            continue;
        }
    }
    const int32 MaxAttempts=UseIsland?1:(Tram?6:4);
    for(int32 Attempt=0;Attempt<MaxAttempts&&!Width;++Attempt){
        const bool CompactTram=Tram&&Attempt>=4;
        const bool Short=Attempt>=2;
        const double TryGap=CompactTram?137.:Gap;
        const double Side=(StationRow.bStationGeometry?StationRow.StationHand:Row.StopLink.Hand)*(Attempt%2?-1.:1.);
        F=UseIsland?LayoutAxis*(FVector::DotProduct(FVector::CrossProduct(Up,LayoutAxis),IslandPlan.Across)>0.?1.:-1.):LayoutAxis*Side;
        S=FVector::CrossProduct(Up,F);
        const double L=UseIsland?IslandPlan.End:Tram?(CompactTram?480.:(Short?690.:1075.)):(Short?1170.:2080.);
        const double W=UseIsland?IslandPlan.Width:Tram?(CompactTram?132.:(Short?156.:212.)):(Short?372.:515.);
        const auto Center=RailBase+S*(TryGap+W*.5);
        bool Fits=true;
        if(!UseIsland)for(const auto& Used:RoadsideReserved)if(FVector::DistSquared2D(Used,Center)<FMath::Square(220.)){Fits=false;SkipReason=TEXT("reserved");break;}
        for(double K:{-1.,-.5,0.,.5,1.})for(double D:{0.,1.}){
            if(!Fits)break;
            const auto Q=RailBase+F*(K*L)+S*(TryGap+D*W);
            FVector FloorWitness;double Tilt=0.;
            if(!PlatformGround(Q,FloorWitness,Tilt,!(UseIsland&&Elevated))){Fits=false;SkipReason=TEXT("no-ground");break;}
            if(UseIsland&&Elevated){
                const double Z=RailBase.Z+IslandPlan.Rise+Rise;
                if(FloorWitness.Z>Z-55.||!UpperDeckClear(FVector(Q.X,Q.Y,Z-72.),430.)){Fits=false;SkipReason=TEXT("upper-deck");break;}
            }else if(Tilt<(Tram?.84:.91)){Fits=false;SkipReason=FString::Printf(TEXT("tilt=%.2f"),Tilt);break;}
            else if(FMath::Abs(FloorWitness.Z-RailBase.Z)>(Tram?55.:70.)){Fits=false;SkipReason=FString::Printf(TEXT("dz=%.1f"),FloorWitness.Z-RailBase.Z);break;}
            else if(!UpperDeckClear(FloorWitness,Rise+358.)){Fits=false;SkipReason=TEXT("overhead-deck");break;}
        }
        if(!Fits)continue;
        if(StreetScenery.IsValid()&&StreetScenery->Published){
            using Obstacle=FStreetScenery::EObstacle;
            const auto& Streets=*StreetScenery;
            NRStreets::Cells(FVector2D(Center-F*(L+Ramp)),FVector2D(Center+F*(L+Ramp)),W*.5+125.,[&](FIntPoint KeyCell){
                const auto* Rows=Streets.SiteCells.Find(KeyCell);if(!Fits||!Rows)return;
                for(int32 K:*Rows){
                    const auto& O=Streets.Sites[K];
                    const bool OtherRail=O.Kind==Obstacle::Track;
                    if(!OtherRail&&O.Kind!=Obstacle::Building&&(Tram||O.Kind!=Obstacle::Water)&&
                       (Tram||O.Kind!=Obstacle::Crossing)&&(Tram||O.Kind!=Obstacle::Way))continue;
                    const FVector A=FVector(O.A,0.)-Center,B=FVector(O.B,0.)-Center;
                    const double Margin=OtherRail?(Tram?(CompactTram?28.:52.):116.):O.Radius;
                    double Lo=0.,Hi=1.;
                    auto Within=[&](FVector Unit,double Extent){
                        const double Base=FVector::DotProduct(A,Unit),D=FVector::DotProduct(B-A,Unit);
                        const double Limit=Extent+Margin;
                        if(FMath::Abs(D)<.001)return FMath::Abs(Base)<Limit;
                        const double First=(-Limit-Base)/D,Last=(Limit-Base)/D;
                        Lo=FMath::Max(Lo,FMath::Min(First,Last));Hi=FMath::Min(Hi,FMath::Max(First,Last));
                        return Lo<=Hi;
                    };
                    if(Within(F,Tram?L:L+Ramp)&&Within(S,W*.5)){Fits=false;SkipReason=FString::Printf(TEXT("obs=%d"),int32(O.Kind));break;}
                }
            });
        }
        if(Fits){End=L;Width=W;Gap=TryGap;bIsland=UseIsland;}
    }
    if(Width>0.)break;
    if(UseIsland&&FApp::IsUnattended()&&IslandPlan.Primary)
        UE_LOG(LogTemp,Display,TEXT("NightRelay island rejected | %s | station clearance | retain fallback platform"),*Row.Label);
}
if(Width<=0.||(bIsland&&!IslandPlan.Primary)){
    if(Tram)UE_LOG(LogTemp,Display,TEXT("NightRelay tram stop skipped | %s | %s"),*Row.Label,*SkipReason);
    continue;
}
if(Tram)UE_LOG(LogTemp,Display,TEXT("NightRelay tram stop built | %s | island %d | %.2f x %.2f m"),*Row.Label,bIsland?1:0,End*.02,Width*.01);
if(!Tram&&FApp::IsUnattended())UE_LOG(LogTemp,Display,TEXT("NightRelay named station platform | %s | elevated %d | %.2f m"),*Row.Label,Elevated?1:0,End*.02);
G=RailBase+S*Gap+Up*(Rise+(Elevated?(bIsland?IslandPlan.Rise:StationRow.StationRise):0.));
NRTransportRail::FPin StationPin;
if(CorridorGraph.Railway.Nearest(FVector2D(Track),530.,StationPin,FVector2D(F),Tram?1:0,-1,G.Z-Rise,StationRow.StationGrade)){
    if(StationPin.Tunnel)continue;
    if(FMath::Abs(StationPin.Heading|F)<.86)continue;
    const auto Correction=StationPin.P-Track;
    if(FMath::Abs(Correction|S)>304.)continue;
    G+=S*(Correction|S);G.Z=StationPin.P.Z+Rise;
    if(Elevated)Ramp=FMath::Max(Ramp,2.2*FMath::Max(0.,G.Z-RailBase.Z));
}
const auto At=[&](double X,double Y,double Z){return G+F*X+S*Y+Up*Z;};
if(CorridorGraph.Railway.InPlatformWay(At(-End,Width*.5,0.),At(End,Width*.5,0.),S,Width*.5,Elevated?42.:Rise+78.,365.))continue;
const auto Block=[&](double X,double Y,double Z,double L,double W,double H,FLinearColor Ink){
    Piece(At(X,Y,Z),F,S,L,W,H,Ink);
};
const FLinearColor PlatformGrey(.171f,.184f,.185f),Pale(.493f,.50f,.481f),TileTone(.315f,.322f,.317f),
    Safety(.83f,.535f,.047f),Rim(.033f,.041f,.045f),AquaSeat(.047f,.322f,.281f),
    IC(.015f,.273f,.581f),SignalGreen(.069f,.76f,.378f),Lamp(.91f,.91f,.78f);
const auto Frame=Tram?Rim:Anodized;
auto FloorPatch=[&](FVector A,FVector B,FVector C,FVector D,FLinearColor Mat){
    NRRoadRuntime::Panel(StationDeck,A,B,C,D,Mat);
};
FloorPatch(At(-End,0,0),At(End,0,0),At(End,Width,0),At(-End,Width,0),PlatformGrey);
if(!Elevated)Block(0.,Width*.5,-Rise-76.,End*2.,Width,Rise+73.,Concrete);
else{
    Block(0.,Width*.5,-40.,End*2.,Width,38.,Concrete);
    if(!bIsland)for(double X:{-End*.8,-End*.27,End*.27,End*.8}){
        FVector Support;double Tilt=0.;
        if(Ground(At(X,Width*.54,0.),Support,Tilt)){
            const double Pier=FMath::Max(10.,G.Z-Support.Z-39.);
            if(!CorridorGraph.Railway.InTrainWay(Support,61.,Pier)&&
                !CorridorGraph.Driving.Occupied(FVector2D(Support),Support.Z,64.,Pier))Piece(Support,F,S,78.,85.,Pier,Concrete);
        }
    }
}
Block(0.,13.,-14.,End*2.,26.,15.,Pale);
Block(0.,42.,.3,End*2.,30.,1.4,Safety);
Block(0.,68.,0.,End*2.,17.,1.,TileTone);
if(!bIsland)for(double Hand:{-1.,1.}){
    // Sloping walkway plus an exposed concrete fascia. The upper surface
    // is a separate pawn-only collider owned by the streamed fixture.
    const double A=Hand*End,B=Hand*(End+Ramp);
    FVector Foot;double Tilt=0.;
    const double Low=PlatformGround(At(B,Width*.5,0),Foot,Tilt,true)?Foot.Z-G.Z+2.:-Rise;
    const auto P0=At(A,0,0),P1=At(B,0,Low),D=S*Width;
    if(CorridorGraph.Railway.InPlatformWay(P0+D*.5,P1+D*.5,S,Width*.5,Rise+76.,175.))continue;
    if(Hand>0.)FloorPatch(P0,P1,P1+D,P0+D,TileTone);else FloorPatch(P1,P0,P0+D,P1+D,TileTone);
    Quad(P0,P0-Up*(Rise+76.),P1-Up*56.,P1,Concrete);
    Quad(P1+D,P1+D-Up*56.,P0+D-Up*(Rise+76.),P0+D,Concrete);
    for(double Offset:{12.,Width-12.}){
        const auto Q=P0+S*Offset,R=P1+S*Offset;
        Pipe(Q,Q+Up*91.,3.,Frame);Pipe(R,R+Up*91.,3.,Frame);
        Pipe(Q+Up*91.,R+Up*91.,3.,Frame);
    }
    Block(A-Hand*20.,Width*.5,1.,32.,Width-8.,1.,Safety);
}
const double H=Tram?278.:325.,Back=Width-15.,Inner=Tram?Back:Width*.61;
const double RoofL=Tram?End*.72:End*.91;
const int32 N=Tram?4:(End>1500.?8:5);
const double Bay=2.*RoofL/N;
for(int32 I=0;I<=N;++I){
    const double X=I*Bay-RoofL;
    Block(X,Inner,-3.,Tram?8.:15.,Tram?9.:18.,H+9.,Frame);
    Block(X,Inner,0.,24.,24.,17.,Steel);
    Block(X,Width*.5,H-12.,11.,Width-15.,13.,Frame);
    if(!Tram){
        for(double SignY:{-1.,1.})Pipe(At(X,Inner,H-89.),At(X,Inner+SignY*101.,H-10.),5.,Frame);
        Block(X,Inner,96.,18.,22.,33.,Enamel);
    }
    if(I==N)continue;
    if(Tram){
        NRRoadRuntime::Panel(TransitGlass,At(X,Back,69.),At(X+Bay,Back,69.),
            At(X+Bay,Back,H),At(X,Back,H),FLinearColor(.164f,.217f,.247f));
        Block(X+Bay*.5,Back,0.,Bay,8.,73.,TileTone);
        Block(X+Bay*.5,Back,114.,Bay,8.,4.,Frame);
    }
    Block(X+Bay*.5,Width*.41,H-15.,Bay*.65,12.,5.,Lamp);
    if(!Close)continue;
    for(int32 K=0;K<3;++K){
        const double SeatX=X+Bay*.5+52.*(K-1.),Y=Tram?Width-43.:Inner+34.;
        if(!Tram&&SeatX<-End*.44)continue;
        Block(SeatX,Y,1.,9.,23.,39.,Frame);Block(SeatX,Y,40.,46.,43.,8.,Tram?Pale:AquaSeat);
        Block(SeatX,Y+19.,48.,45.,6.,42.,Tram?Pale:AquaSeat);
    }
}
if(Tram){
    for(int32 K=0;K<9;++K){
        auto EndPoint=[&](double X,int32 J){const double Angle=J*PI/18.;return At(X,12.+(Width-18.)*FMath::Sin(Angle),H+38.*FMath::Cos(Angle));};
        const auto A=EndPoint(-RoofL,K),B=EndPoint(RoofL,K),C=EndPoint(RoofL,K+1),D=EndPoint(-RoofL,K+1);
        Quad(A,B,C,D,Frame);Quad(D,C,B,A,Pale);
        for(int32 I=0;I<=N;++I)Pipe(EndPoint(-RoofL+I*Bay,K),EndPoint(-RoofL+I*Bay,K+1),3.,Frame);
    }
    for(double X:{-End,End}){
        Pipe(At(X,Back,0.),At(X,Back,105.),4.,Frame);
        Pipe(At(X,Back,103.),At(X*.72,Back,103.),3.,Frame);
        Block(X*.86,Back,24.,End*.28,6.,45.,FLinearColor(.68f,.155f,.035f));
    }
}else{
    Block(0.,Width*.5,H,RoofL*2.+48.,Width+37.,14.,Pale);
    for(int32 I=0;I<10;++I)Block(0.,Width*I/9.,H+14.,RoofL*2.+48.,5.,4.,Steel);
    for(double Y:{23.,Width-23.})Block(0.,Y,H-17.,RoofL*2.+48.,14.,20.,Anodized);
    // Pairs of screen door housings leave open door zones along the nose.
    if(!bIsland)for(int32 I=-4;I<=4;++I){
        const double X=I*445.;
        if(FMath::Abs(X)+198.>End)continue;
        for(double Side:{-1.,1.}){
            const double Pos=X+Side*147.;
            Block(Pos,12.,1.,124.,21.,104.,Porcelain);
            Block(Pos,12.,105.,124.,23.,6.,Steel);Block(Pos-Side*54.,12.,1.,14.,23.,104.,Enamel);
            Block(Pos,23.,84.,38.,1.,6.,FLinearColor(.6f,.074f,.043f));
        }
    }
    // These are inferred facilities around mapped platform geometry, not
    // aerially verified station buildings. Keep the through path ramp ->
    // concourse -> platform continuous and never enclose an unconfirmed stop.
    const bool HasWalkThroughHall=StationRow.bStationGeometry&&Width>=365.&&End>=1100.;
    const double HallX=-End*.67, HallHalf=FMath::Min(420.,End*.25), HallA=HallX-HallHalf, HallB=HallX+HallHalf;
    if(bIsland){
        Block(0.,Width-42.,.3,End*2.,30.,1.4,Safety);
        const auto MarkAt=At(End*.52,Width*.5,248.);
        for(double LabelSide:{-1.,1.}) {
            const auto Face=F*LabelSide;
            BoardFace(MarkAt,Face,258.,60.,Enamel);
            Letter(MarkAt+Face*2.,Face,IslandPlan.First+TEXT(" / ")+IslandPlan.Second,220.,27.);
        }
#if !UE_BUILD_SHIPPING
        NRIslandWalkQA::Offer(this,Row.Id,At(HallB-55.,Width*.50,0.),At(HallB+100.,Width*.50,0.),
            At(HallB+175.,116.,0.),At(HallB+175.,Width-116.,0.),F,S);
#endif
        if(FApp::IsUnattended())UE_LOG(LogTemp,Display,TEXT("NightRelay station island connection | %s | boarding %s/%s | width %.2f m | grade %d | floor %.2f %.2f %.2f | across %.4f %.4f"),
            *Row.Label,*IslandPlan.First,*IslandPlan.Second,Width*.01,IslandPlan.Grade,G.X,G.Y,G.Z,S.X,S.Y);
    }
    if(HasWalkThroughHall){
        const double WallBottom=5.,Lintel=225.,Roof=280.;
        const double SideA=83.,SideB=Width-(bIsland?83.:13.),mid=(SideA+SideB)*.5,sideSpan=SideB-SideA;
        Block(HallX,mid,Roof,2.*HallHalf+36.,sideSpan+28.,14.,Pale);
        for(double Side:{SideA,SideB}){
            // Leave the rail-side safety strip open; keep the back wall
            // and its light band wholly on this same platform deck.
            if(Side==SideA){
                Block(HallX,Side,Roof-44.,2.*HallHalf,12.,44.,Frame);
            }else{
                Block(HallX,Side,WallBottom,2.*HallHalf,12.,84.,TileTone);
                NRRoadRuntime::Panel(TransitGlass,At(HallA,Side,89.),At(HallB,Side,89.),
                    At(HallB,Side,Roof-18.),At(HallA,Side,Roof-18.),FLinearColor(.157f,.237f,.262f));
                Block(HallX,Side,Roof-18.,2.*HallHalf,13.,18.,Frame);
            }
            for(double X:{HallA,HallB})Block(X,Side,0.,16.,16.,Roof,Frame);
        }
        for(double X:{HallA,HallB}){
            // Both ends have the same broad door opening on the continuous
            // StationDeck; no threshold lip is added to collision.
            const double DoorWidth=FMath::Min(198.,sideSpan-44.);
            const double WallWidth=(sideSpan-DoorWidth)*.5;
            for(double Sign:{-1.,1.})Block(X,mid+Sign*(DoorWidth+WallWidth)*.5,0.,13.,WallWidth,Roof,TileTone);
            Block(X,mid,Lintel,14.,DoorWidth,Roof-Lintel,Frame);
        }
        if(FApp::IsUnattended())UE_LOG(LogTemp,Display,TEXT("NightRelay station walk-through hall | %s | inferred | deck continuous"),*Row.Label);
    }
    #include "NRTicketGates.inl"
}
if(Close){
    for(double D:{-9.,-3.,3.,9.})Block(0.,42.+D,1.7,2.*End,2.2,.58,Safety);
    for(double X=-End;X<End;X+=60.)Block(X,42.,1.72,1.,30.,.4,TileTone);
}
const FVector Title=At(0.,Tram?Back-12.:Inner-17.,H-66.);
for(double Hand:{-1.,1.}){
    const auto Facing=S*Hand,Center=Title+Facing*7.;
    BoardFace(Center,Facing,Tram?191.:255.,65.,Enamel);
    Letter(Center+Facing*2.+Up*8.,Facing,Row.Label,Tram?178.:238.,24.);
    if(!Row.Secondary.IsEmpty())Letter(Center+Facing*2.-Up*18.,Facing,Row.Secondary,180.,11.);
}
for(double X:{-85.,85.})Pipe(Title+F*X+Up*33.,Title+F*X+Up*66.,2.4,Frame);
TransitScene.SetLanding(Row.Id,At(0.,Tram?83.:112.,0.));
RoadsideReserved.Add(FVector(G.X,G.Y,180.));
