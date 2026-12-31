// A single mapped band. All strips share the longitudinal terrain profile,
// so the furrows, water, banks and orchard trunks stay on the same support.
FString Use,Crop;
if(Row.Num()<11||!Row[6]->TryGetString(Use)||!Row[7]->TryGetString(Crop))continue;
const double Length=Number(Row,3,0.,1.,42.1)*100.,Width=Number(Row,4,0.,1.,10.1)*100.;
if(Length<100.||Width<100.)continue;
const FVector D=FRotator(0.,90.-Number(Row,5,0.,-360.,360.),0.).Vector(),Up=FVector::UpVector,S=FVector::CrossProduct(Up,D);
const bool Orchard=Use==TEXT("orchard"),Vine=Use==TEXT("vineyard"),Rice=Use==TEXT("rice"),
    Pasture=Use==TEXT("pasture"),Yard=Use==TEXT("farmyard"),Corn=Crop.Contains(TEXT("maize"))||Crop.Contains(TEXT("corn")),
    Grain=Crop.Contains(TEXT("wheat"))||Crop.Contains(TEXT("barley"))||Crop.Contains(TEXT("oat")),
    Tea=Crop.Contains(TEXT("tea")),Tall=Corn||Grain;
const int32 RowIndex=int32(Number(Row,8,0.,0.,8000.)),Border=int32(Number(Row,9,0.,0.,3.));
const bool Near=FVector::DistSquared2D(P,Pos)<FMath::Square(28500.);
const double Phase=Number(Row,10,0.,-5.3,5.3)*100.;
const int32 N=FMath::Clamp(FMath::CeilToInt(Length/485.),1,10);
FVector Grid[11][3];bool Valid=true;
for(int I=0;I<=N;++I)for(int J=0;J<3;++J){
    auto& P0=Grid[I][J];P0=P+D*(Length*(double(I)/N-.5))+S*((J-1)*Width*.5);
    if(!Ground(P0)){Valid=false;break;}
    P0.Z+=3.;
}
if(!Valid)continue;
auto At=[&](double X,double Y,double Z=0.){
    const double U=FMath::Clamp(X/Length,0.,1.)*N,V=FMath::Clamp(Y/Width,0.,1.)*2.;
    const int I=FMath::Min(N-1,FMath::FloorToInt(U)),J=FMath::Min(1,FMath::FloorToInt(V));
    return FMath::Lerp(FMath::Lerp(Grid[I][J],Grid[I+1][J],U-I),FMath::Lerp(Grid[I][J+1],Grid[I+1][J+1],U-I),V-J)+Up*Z;
};
auto Tone=[](uint32 C){return NRCityArchitecture::Color(C);};
const auto Loam=Tone(Yard?0x917d62:Rice?0x555b35:Pasture?0x758049:Orchard?0x69753c:0x70513d);
const auto Timber=Tone(0x846649),Bark=Tone(0x46382a);
auto Strip=[&](double X,double B,double Z0,double Z1,double Y0,double Y1,FLinearColor Mat){
    NRRoadRuntime::Panel(Grass,At(X,Y0,Z0),At(B,Y0,Z0),At(B,Y1,Z1),At(X,Y1,Z1),Mat);
};
auto Rod=[&](FVector A,FVector B,FVector Cross,double H,FLinearColor Tint){
    const auto V=Up*H;
    NRRoadRuntime::Panel(Grass,A-Cross+V,B-Cross+V,B+Cross+V,A+Cross+V,Tint);
    NRRoadRuntime::Panel(Grass,A-Cross,B-Cross,B-Cross+V,A-Cross+V,Tint*.76f);
    NRRoadRuntime::Panel(Grass,B+Cross,A+Cross,A+Cross+V,B+Cross+V,Tint*.86f);
    NRRoadRuntime::Panel(Grass,A+Cross,A-Cross,A-Cross+V,A+Cross+V,Tint);
    NRRoadRuntime::Panel(Grass,B-Cross,B+Cross,B+Cross+V,B-Cross+V,Tint);
};
const int Rows=Vine?2:FMath::Clamp(FMath::RoundToInt(Width/(Rice?46.:Tea?125.:Tall?78.:84.)),1,23);
for(int I=0;I<N;++I){
    const double X=Length*I/N,B=Length*(I+1)/N;
    const bool Flood=Rice&&FMath::Abs(Grid[I][1].Z-Grid[I+1][1].Z)<16.&&FMath::Abs(Grid[I][0].Z-Grid[I][2].Z)<23.;
    for(int J=0;J<2;++J)Strip(X,B,0.,0.,Width*.5*J,Width*.5*(J+1),Flood?Tone(0x697d72):Loam);
    if(Flood)++LandscapeCounts.FindOrAdd(TEXT("flooded-rice"));
    if(Rice){
        Strip(X,B,1.,19.,0.,15.,Loam);Strip(X,B,19.,1.,15.,32.,Tone(0x718440));
    }
    if(Pasture||Yard||Orchard)continue;
    for(int J=0;J<Rows;++J){
        const uint32 Hash=NRCityArchitecture::Mix(Seed+J*167u+I*233u);
        const double Span=(Width-(Rice?36.:0.))/Rows,Y=(Rice?36.:0.)+(J+.5)*Span;
        const double H=(Vine?136.:Rice?42.:Corn?161.:Grain?82.:Tea?95.:36.)*(.9+.18*(Hash%101)/100.);
        const double Radius=FMath::Min(Span*.44,Vine?38.:65.);
        if(Vine){
            Rod(At(X,Y,-4.)-D*3.,At(X,Y,-4.)+D*3.,S*3.,157.,Timber);
            Rod(At(X,Y,62.),At(B,Y,62.),S*3.,3.,Bark);
        }
        if(!Near&&H<100.)continue;
        const int32 Samples=FMath::Clamp(FMath::CeilToInt((B-X)/FMath::Max(57.,Radius*1.7)),1,7);
        for(int32 K=0;K<Samples;K++){
            const auto Site=At(FMath::Lerp(X,B,(K+.5)/Samples),Y,-3.);
            Vegetation.Add(Vine?ENRPlant::Campsis:Rice?ENRPlant::Cyperus:Tea?ENRPlant::Abelia:
                Tall?ENRPlant::Setaria:ENRPlant::Digitaria,Site,(B-X)*1.14/Samples,Radius*2.1,H,D.Rotation().Yaw,Hash+K*67u);
        }
    }
}
if(Orchard&&Width>295.){
    const double Step=520.;
    for(double X=FMath::Fmod(780.-Phase,Step);X<Length;X+=Step){
        if(X<65.||Length-X<65.||LandscapeCounts.FindRef(TEXT("fruit-trees"))>=2600)continue;
        const auto K=NRCityArchitecture::Mix(Seed+uint32(X));
        Vegetation.Tree(At(X,Width*.5),Crop.Contains(TEXT("olive"))?365.+K%73u:295.+K%73u,
            FMath::Min(Width*.85,390.),K);
        ++LandscapeCounts.FindOrAdd(TEXT("fruit-trees"));
        if(Near){
            const auto Stake=At(X,Width*.5+32.,-8.);
            Rod(Stake-D*3.,Stake+D*3.,S*3.,162.,Timber);
        }
    }
}
if(Pasture||Yard){
    for(int Edge=0;Edge<2;++Edge)if(Border&(1<<Edge)){
        const double Y=Edge?9.:Width-9.;
        const int Count=FMath::CeilToInt(Length/295.);
        for(int I=0;I<Count;++I){
            const auto FenceStart=At(Length*I/Count,Y,-7.),B=At(Length*(I+1)/Count,Y,-7.);
            Rod(FenceStart-D*6.,FenceStart+D*6.,S*6.,133.,Timber);
            for(double Z:{48.,103.})Rod(FenceStart+Up*Z,B+Up*Z,S*3.,12.,Timber);
        }
    }
    if(Pasture){
        for(int I=0;I<(Near?38:9);++I){
            const uint32 R=NRCityArchitecture::Mix(Seed+I*13);
            const auto Q=At(Length*(R%997)/997.,Width*((R>>12)%947)/947.);
            const double H=11.+R%23;
            Vegetation.Add(ENRPlant::Lolium,Q-Up*2.,72.,65.,H,R%360u,R);
        }
    }
    FString Stock;if(Row.Num()>11)Row[11]->TryGetString(Stock);
    if(Near&&Pasture&&Width>510.&&Length>930.&&Seed%6==0&&LandscapeCounts.FindRef(TEXT("livestock"))<34&&
       (Stock.Contains(TEXT("cattle"))||Stock.Contains(TEXT("cow"))||Stock.Contains(TEXT("sheep")))){
        #include "NRPastureAnimals.inl"
    }
    if((Yard||Seed%9==0)&&Width>390.&&Length>640.&&RowIndex%3==0){
        for(int Bale=0;Bale<3;++Bale){
            const auto Q=At(Length*.5+(Bale-1)*156.,Width*.5,75.);
            for(int I=0;I<14;++I){
                auto PointOn=[&](int J){return Q+(D*FMath::Cos(J*PI/7.)+Up*FMath::Sin(J*PI/7.))*72.;};
                const auto ArcStart=PointOn(I),B=PointOn(I+1),L=S*61.;
                NRRoadRuntime::Panel(Grass,ArcStart-L,ArcStart+L,B+L,B-L,Tone(I%2?0xb89451:0xc19b59));
                for(double Side:{-1.,1.})NRRoadRuntime::Panel(Grass,Q+L*Side,ArcStart+L*Side,B+L*Side,B+L*Side,Tone(0xd0ae67),Side>0.);
            }
        }
    }
}
++LandscapeCounts.FindOrAdd(Use);
