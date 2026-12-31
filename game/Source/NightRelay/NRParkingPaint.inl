// A row is [front-left,front-right,back-right,back-left]. Height probes
// belong to the row lattice, not to the paint: each stripe uses the same
// triangulated surface, including changes of slope between individual bays.
// On old pages the strips themselves provide a forecourt. New pages
// also carry the measured outline, slightly below this wearing course.
FVector P[4];bool Located=true;
for(int32 I=0;I<4;++I)Located&=LocalPosition(Row.Shape[I],P[I]);
if(!Located)continue;
const double Length=FVector::Dist2D(P[0],P[1]),Depth=FVector::Dist2D(P[0],P[3]);
if(Length<120.||Length>2950.||Depth<140.||Depth>930.||
   FVector::Dist2D(P[2],P[3])>3000.||FVector::Dist2D(P[1],P[2])>970.||
   FVector::DotProduct((P[1]-P[0]).GetSafeNormal2D(),(P[2]-P[3]).GetSafeNormal2D())<.77)continue;
const int32 N=Row.Lanes?int32(Row.Lanes):FMath::Clamp(FMath::RoundToInt(Length/255.),1,10);
if(N<1||N>10||Length/N<115.||Length/N>590.)continue;
const int32 GridDepth=FMath::Clamp(FMath::CeilToInt(Depth/150.),2,7);
FVector Grid[11][8];bool Good[11][8]={};
for(int32 I=0;I<=N;++I){
    const FVector A=FMath::Lerp(P[0],P[1],double(I)/N),B=FMath::Lerp(P[3],P[2],double(I)/N);
    for(int32 J=0;J<=GridDepth;++J){
        Grid[I][J]=Place(FMath::Lerp(A,B,double(J)/GridDepth),4.3);
        Good[I][J]=FMath::IsFinite(Grid[I][J].Z);
    }
}
// Derive the pose from all four corners of a single stall. The entrance
// side, slope and depth follow the same lattice as the painted boundaries.
const bool Accessible=Row.Use==TEXT("accessible"),Charging=Row.Use==TEXT("charging");
const bool Dedicated=Accessible||Charging||Row.Use==TEXT("reserved");
if(Row.Lanes&&!Dedicated&&Depth>=419.&&Depth<685.&&Item.Dist<17900.&&S.PaintCandidates.Num()<1120){
    for(int32 I=0;I<N;++I){
        bool Flat=true;
        for(int32 J=0;J<=GridDepth;++J){
            if(!Good[I][J]||!Good[I+1][J]||FMath::Abs(Grid[I][J].Z-Grid[I+1][J].Z)>18.){Flat=false;break;}
        }
        if(!Flat)continue;
        const FVector A=Grid[I][0],B=Grid[I+1][0],C=Grid[I+1][GridDepth],D=Grid[I][GridDepth];
        const FVector Front=(A+B)*.5,Back=(C+D)*.5,Middle=(Front+Back)*.5;
        const auto Width=FMath::Min(FVector::Dist2D(A,B),FVector::Dist2D(C,D));
        if(Width<216.||Width>350.||FMath::Abs(Front.Z-Back.Z)>34.)continue;
        const FVector Deep=(Back-Front).GetSafeNormal(),Side=(B-A+C-D).GetSafeNormal();
        if(FMath::Abs(Deep|Side)>.16||FMath::Abs(Middle.Z-Place(Middle,4.3).Z)>6.)continue;
        FVector Normal=FVector::CrossProduct(Deep,Side).GetSafeNormal();if(Normal.Z<0)Normal*=-1.;
        if(Normal.Z<.992)continue;
        const FVector2D LL=GeographicPosition(Middle);
        if(!NRReality::ValidLocation(LL.X,LL.Y))continue;
        const FIntPoint Key(FMath::RoundToInt(LL.X*1000000.),FMath::RoundToInt(LL.Y*1000000.));
        if(!UnderRoad(Middle,30.)&&!UnderRoad(Back,10.)&&!UnderRoad(Front,6.)){
            S.PaintCandidates.Add({Key,A,B,C,D,!Row.bMarkedSpace});
        }
        if(S.AvailableBays.Num()>=320)continue;
        uint32 Seed=HashCombineFast(GetTypeHash(Key.X),GetTypeHash(Key.Y));
        Seed^=Seed>>16;Seed*=0x7feb352du;Seed^=Seed>>15;Seed*=0x846ca68bu;Seed^=Seed>>16;
        // Keep at least one space free per group. Forecourts inferred only
        // from an opening use a lower fill ratio than surveyed parking rows.
        if((N>1&&I==N/2)||((Seed>>12)%100u)>=(Item.Row<0?22u:Row.bMarkedSpace?45u:36u))continue;
        const double Scale=FMath::Min(FMath::Clamp((Width-23.)/208.,.91,1.035),.931+double((Seed>>6)%11)*.009);
        if(FVector::Dist2D(Front,Back)<390.*Scale+20.)continue;
        const bool Reverse=((Seed>>26)%5u)<3;
        const FVector Toward=Reverse?-Deep:Deep;
        const auto Pose=FRotationMatrix::MakeFromXZ(Toward,Normal).ToQuat();
        const FVector Occupied=Middle+Side*(double((Seed>>19)%9u)-4.)+Deep*(double((Seed>>9)%10u)-7.);
        for(double L:{-175.,0.,175.})for(double R:{-78.,78.}){
            const FVector Corner=Occupied+Pose.RotateVector(FVector(L*Scale,R*Scale,0.));
            if(NoBarrier(Corner,21.)||FMath::Abs(Place(Corner,4.3).Z-Corner.Z)>7.)Flat=false;
        }
        if(!Flat||UnderRoad(Occupied,95.))continue;
        bool Reserved=false;
        for(const auto& Lane:S.ReserveAisles)
            if(Distance(FVector2D(Occupied),Lane.Key,Lane.Value)<295.){Reserved=true;break;}
        if(Reserved)continue;
        for(const auto& Gap:S.DrivewayBreaks)
            if(Distance(FVector2D(Occupied),Gap.Key,Gap.Value)<186.){Reserved=true;break;}
        if(!Reserved)S.AvailableBays.Add(FNRParkedFleet::FBay{Key,Occupied,Pose,Seed,Scale});
    }
}
if((Accessible||Charging)&&N==1&&Length>165.&&Depth>=270.&&Item.Dist<14300.){
    #include "NRReservedPaint.inl"
}
auto Surface=[&](FVector A,FVector B,FVector C,FVector D,bool Paint){
    const auto Offset=Paint?Up*1.18:FVector::ZeroVector;
    Pad(A+Offset,B+Offset,C+Offset,D+Offset,Paint);
};
for(int32 I=0;I<N;++I)for(int32 J=0;J<GridDepth;++J){
    if(!Good[I][J]||!Good[I+1][J]||!Good[I+1][J+1]||!Good[I][J+1])continue;
    const auto A=Grid[I][J],B=Grid[I+1][J],C=Grid[I+1][J+1],D=Grid[I][J+1];
    if(FMath::Max(FMath::Abs(A.Z-D.Z),FMath::Abs(B.Z-C.Z))>29.||
       FMath::Max(FMath::Abs(A.Z-B.Z),FMath::Abs(D.Z-C.Z))>45.)continue;
    if(UnderRoad((A+B+C+D)*.25,8.))continue;
    Surface(A,B,C,D,false);
    if(!Row.Lanes)continue;
    if(!J&&Row.Use!=TEXT("inferred-parallel")&&Item.Dist<6050.&&Depth>410.&&S.Finishes.V.Num()<96000)
        EndStop(A,B,Grid[I+1][GridDepth],Grid[I][GridDepth]);
    const double W=FMath::Clamp(5.*N/Length,.008,.048);
    auto At=[&](double X,double Y){return X>=Y?A+(B-A)*X+(C-B)*Y:A+(D-A)*Y+(C-D)*X;};
    auto Band=[&](double X,double Y,double U,double V){Surface(At(X,Y),At(U,Y),At(U,V),At(X,V),true);};
    Band(0.,0.,I==0?2.*W:W,1.);Band(1.-(I==N-1?2.*W:W),0.,1.,1.);
    if(J==GridDepth-1)Band(0.,1.-10.*GridDepth/Depth,1.,1.);
    if(J==0){
        const double Tip=10.*GridDepth/Depth;
        Band(0.,0.,.14,Tip);Band(.86,0.,1.,Tip);
        if(Row.bMarkedSpace||Row.Use==TEXT("inferred-parallel"))Band(.14,0.,.86,Tip);
    }
}
