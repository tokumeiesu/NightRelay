// Worker dimensions use metres, mesh dimensions are centimetres. The first
// nine fields are independent of the optional adjacent-building mask.
namespace NRCityArchitecture {
struct FPlan {
    int32 Kind=0,Levels=0,Front=INDEX_NONE,Roof=0,Accent=0;
    uint32 Seed=0,Party=0;
    double U=.5,Bay=2.8,Rise=0.;
    bool Read(const FJsonObject& O,int32 Sides){
        const TArray<TSharedPtr<FJsonValue>>* Data=nullptr;
        if(!O.TryGetArrayField(TEXT("assetPlan"),Data)||!Data||Data->Num()<9||Data->Num()>10)return false;
        double D[10]={};
        for(int32 I=0;I<Data->Num();++I){
            if(!(*Data)[I].IsValid()||!(*Data)[I]->TryGetNumber(D[I])||!FMath::IsFinite(D[I]))return false;
            if(I!=3&&I!=4&&I!=6&&FMath::FloorToDouble(D[I])!=D[I])return false;
        }
        if(D[0]<1||D[0]>6||D[1]<1||D[1]>150||D[2]<-1||D[2]>=Sides||
           D[3]<0||D[3]>1||D[4]<.85||D[4]>14||D[5]<0||D[5]>4||D[6]<0||D[6]>25||
           D[7]<0||D[7]>7||D[8]<0||D[8]>65535||D[9]<0||D[9]>16777215)return false;
        Kind=int32(D[0]);Levels=int32(D[1]);Front=int32(D[2]);U=D[3];Bay=D[4];Roof=int32(D[5]);
        Rise=D[6];Accent=int32(D[7]);Seed=uint32(D[8]);Party=uint32(D[9]);return true;
    }
    bool Shared(int32 I)const{return I>=0&&I<24&&(Party&(1u<<I))!=0;}
    int32 Family(bool Brick)const{
        switch(Kind){case 1:return Brick?2:1;case 2:return 4;case 3:return 6;case 4:return 3;case 5:return 5;default:return Brick?2:3;}
    }
    double EstimatedHeight()const{
        const double Storey=Kind==5?5.:Kind>=3?3.55:2.95;
        return FMath::Clamp(Levels*Storey+Rise,2.7,150.);
    }
};
inline uint32 Mix(uint32 S){
    S^=S>>16;S*=0x7feb352du;S^=S>>15;S*=0x846ca68bu;return S^(S>>16);
}
inline FLinearColor Color(uint32 RGB){
    return FLinearColor::FromSRGBColor(FColor(uint8(RGB>>16),uint8(RGB>>8),uint8(RGB)));
}
inline FLinearColor Blend(FLinearColor A,FLinearColor B,float MixAmount){
    return A*(1.f-MixAmount)+B*MixAmount;
}
struct FHouse {
    FPlan Plan;
    bool Station=false;
    FString StationName;
    struct FShopSpace{TWeakObjectPtr<AActor> Actor;int32 Side;double L,R;NROpenings::FBay Opening;};
    TArray<FShopSpace> ShopSpaces;
    TWeakObjectPtr<UProceduralMeshComponent> Source,ContactShell;
    TArray<FVector> Base;
    TArray<double> Cornice;
    TArray<double> SurveyStoreys;
    struct FRoofLine {FVector A,B,Normal;int32 Wall;};
    TArray<FRoofLine> RoofLines;
    // Keep the same ridges, valleys and eave profile as the triangulated
    // roof. In particular a gable does not get a horizontal gutter across it.
    void Profile(const FNRMeshData& M){
        if(Plan.Roof==0||M.I.Num()>420||Base.Num()<3||Base.Num()>40)return;
        struct FSegment {FVector A,B,N;bool Paired=false;};
        TArray<FSegment,TInlineAllocator<24>> Edges;
        for(int32 T=0;T+2<M.I.Num();T+=3){
            const FVector A=M.V[M.I[T]],B=M.V[M.I[T+1]],C=M.V[M.I[T+2]];
            FVector N=FVector::CrossProduct(C-A,B-A).GetSafeNormal();
            if(N.Z<0.)N=-N;
            if(N.Z<.14)continue;
            for(int32 K=0;K<3;++K){
                FVector P=M.V[M.I[T+K]],Q=M.V[M.I[T+(K+1)%3]];
                if(FVector::DistSquared2D(P,Q)<16.)continue;
                if(FVector::DotProduct(FVector::CrossProduct(Q-P,N),(A+B+C)/3.-P)>0.)Swap(P,Q);
                FSegment* Twin=Edges.FindByPredicate([&](const FSegment& E){
                    return !E.Paired&&E.B.Equals(P,.1)&&E.A.Equals(Q,.1);
                });
                if(!Twin){Edges.Add({P,Q,N,false});continue;}
                Twin->Paired=true;
                if((Twin->N|N)<.992&&RoofLines.Num()<56)
                    RoofLines.Add({P,Q,(Twin->N+N).GetSafeNormal(),INDEX_NONE});
            }
        }
        for(const auto& E:Edges){
            if(E.Paired||RoofLines.Num()>=88)continue;
            for(int32 I=0;I<Base.Num();++I){
                const auto A=FVector2D(Base[I]),D=FVector2D(Base[(I+1)%Base.Num()])-A;
                const double L=D.SizeSquared();
                if(L<1.)continue;
                auto Along=[&](const FVector& P){
                    const auto V=FVector2D(P)-A;
                    return (V-D*FMath::Clamp(FVector2D::DotProduct(D,V)/L,0.,1.)).SizeSquared()<.36;
                };
                if(Along(E.A)&&Along(E.B)){RoofLines.Add({E.A,E.B,E.N,I});break;}
            }
        }
    }
    TArray<uint8> Protected;
    FLinearColor Paint,Slates;
    FVector2D Center=FVector2D::ZeroVector;
    double RidgeZ=0.,Radius=0.;
    int32 MainEdge=-1,Family=1;
    bool Japan=false,Reverse=false,Composite=false,HasPhoto=false;
    int32 BayCount(double WallLength)const{
        return FMath::Clamp(FMath::RoundToInt(WallLength/FMath::Max(145.,Plan.Bay*100.)),1,24);
    }
    int32 EntranceBay(int32 Edge,int32 Count)const{
        if(Edge!=Plan.Front||Plan.Shared(Edge))return INDEX_NONE;
        return FMath::Clamp(FMath::FloorToInt(Count*(Reverse?1.-Plan.U:Plan.U)),0,Count-1);
    }
    void ProjectOpenings(const NROpenings::FReservations& Nearby){
        if(Base.Num()<3||Base.Num()!=Cornice.Num())return;
        Nearby.Within(Center,Radius,[&](const auto& Owner,const auto& Cut){
            for(int32 I=0;I<Base.Num();++I){
                const int32 Next=(I+1)%Base.Num();
                const auto& A=Base[Reverse?Next:I];const auto& B=Base[Reverse?I:Next];
                if(FMath::Min(A.Z,B.Z)>Cut.Center.Z+Cut.Height+20.||
                    FMath::Max(Cornice[I],Cornice[Next])+12.<Cut.Center.Z-Cut.Threshold)continue;
                const auto Axis=(B-A).GetSafeNormal2D();
                const double Cos=FMath::Abs(Axis|Cut.Across);
                if(Cos<.941)continue;
                const double Mid=(Cut.Center-A)|Axis,HalfWidth=Cut.Half*Cos+7.;
                if(Mid+HalfWidth<0.||Mid-HalfWidth>FVector::Dist2D(A,B))continue;
                if(FMath::Abs((Cut.Center-A)|FVector::CrossProduct(Axis,FVector::UpVector))>29.)continue;
                if(ShopSpaces.ContainsByPredicate([&](const auto& Old){return Old.Side==I&&Old.Actor==Owner;}))continue;
                ShopSpaces.Add({Owner,I,Mid-HalfWidth,Mid+HalfWidth,Cut});
            }
        });
    }
    // All intervals are measured along the exterior-facing edge, with absolute
    // finished heights. Snapshot rows intentionally have their weak actors reset.
    bool Reserved(int32 Edge,double L,double R,double Bottom,double Top,bool IncludeDesign)const{
        for(const auto& Space:ShopSpaces){
            if(Space.Side!=Edge||R+9.<=Space.L||L-9.>=Space.R)continue;
            const auto& Cut=Space.Opening;
            if(Top+8.>Cut.Center.Z-Cut.Threshold&&Bottom-12.<Cut.Center.Z+Cut.Height)return true;
        }
        if(!IncludeDesign||Edge!=Plan.Front||!Base.IsValidIndex(Edge))return false;
        const auto& A=Base[Edge];const auto& B=Base[(Edge+1)%Base.Num()];
        const double Grade=FMath::Max(A.Z,B.Z),W=FVector::Dist2D(A,B);
        if(Top<Grade-20.||Bottom>Grade+267.)return false;
        const int32 N=BayCount(W),K=EntranceBay(Edge,N);
        if(K<0)return false;
        const double Step=W/N,DoorBayCenter=(K+.5)*Step;
        const double Half=FMath::Min(Step*.5,FMath::Min(Step-28.,Plan.Kind==5?410.:Plan.Kind==3?185.:112.)*.5+28.);
        return R>DoorBayCenter-Half&&L<DoorBayCenter+Half;
    }
    void Shape(){
        Center=FVector2D::ZeroVector;
        for(const auto& P:Base)Center+=FVector2D(P);
        Center/=double(Base.Num());
        double Signed=0.,MaxEdge=0.,Best=-1.;
        int32 Candidate=INDEX_NONE;
        for(int32 I=0;I<Base.Num();++I){
            const FVector2D P=FVector2D(Base[I])-Center,Q=FVector2D(Base[(I+1)%Base.Num()])-Center;
            Signed+=FVector2D::CrossProduct(P,Q);
            Radius=FMath::Max(Radius,P.Size());
            const double Width=(Q-P).Size();
            if(Width>MaxEdge){MaxEdge=Width;MainEdge=I;}
            const double Score=Width/(1.+FMath::Abs(Base[I].Z-Base[(I+1)%Base.Num()].Z)/100.);
            if(Score>Best&&!Plan.Shared(I)&&(!Protected.IsValidIndex(I)||!Protected[I])){Best=Score;Candidate=I;}
        }
        Reverse=Signed<0;
        if(Plan.Front<0||Plan.Shared(Plan.Front))Plan.Front=Candidate;
    }
};
// Compact glass precisely inset inside the mapped material's window bays.
inline void UpperBays(FNRMeshData& M,const FVector& A,const FVector& B,const FVector& N,
                       double TopA,double TopB,double Base,double Pitch,int32 Floors,int32 Bays,int32 Family,uint32 Seed,int32 FaceLimit){
    const int32 Rows=Floors-4;
    if(Rows<=0||Bays<=0||Bays>24||Family<3||Family>6||Family==5||FaceLimit<4)return;
    const auto T=FVector(B.X-A.X,B.Y-A.Y,0.).GetSafeNormal();
    const float S=float(1u+Seed%255u);
    const double PX=FMath::Frac(S*.13183f),PY=FMath::Frac((S+7.f)*.37395f),PZ=FMath::Frac((S+13.f)*.61523f);
    const double Half=(Family==3?.442+.038*PX:Family==4?.312+.092*PX:.315+.044*PZ)*.78;
    const double Head=Family==3?.864:.779+.025*PZ;
    const int32 FloorChecks=FMath::Min(9,FMath::Min(Rows,FaceLimit/4));
    const int32 BayChecks=FMath::Min(Bays,FMath::Max(1,FaceLimit/(4*FloorChecks)));
    for(int32 Ft=0;Ft<FloorChecks;++Ft){
        const int32 F=FloorChecks>1?4+Ft*(Rows-1)/(FloorChecks-1):Floors-1;
        for(int32 Bt=0;Bt<BayChecks;++Bt){
            const int32 Bay=FMath::Clamp(FMath::FloorToInt(Bays*(Bt+.5)/BayChecks),0,Bays-1);
            const double Side=FMath::Frac(Bay*.5+PX)>=.5?1.:-1.;
            const double Sill=Family==3?.169+.087*PY:Family==4?.126+.016*Side:.256+.105*PY;
            const double U=(Bay+.5-Half)/Bays,V=(Bay+.5+Half)/Bays;
            const double Z0=Base+Pitch*(F+Sill+.07),Z1=Base+Pitch*(F+Head-.07);
            if(Z1>=FMath::Min(TopA,TopB)-3.||Z0<=FMath::Max(A.Z,B.Z)+4.||Z1-Z0<18.)continue;
            auto At=[&](double X,double Z){auto Q=FMath::Lerp(A,B,X)+N*1.15;Q.Z=Z;return Q;};
            const uint32 K=Mix(Seed+uint32(F*149+Bay*37));
            const FLinearColor Tint=Blend(Color(0x263648),Color(0x526b79),float(K%7u)*.085f);
            const FVector2D Data(Family*256.+S,double(K%256u));
            const int32 I=M.V.Num();
            M.Vertex(At(U,Z0),N,{0,0},Tint,T);M.Vertex(At(V,Z0),N,{1,0},Tint,T);
            M.Vertex(At(V,Z1),N,{1,1},Tint,T);M.Vertex(At(U,Z1),N,{0,1},Tint,T);
            for(int32 J=0;J<4;++J)M.Aux.Add(Data);
            if(FVector::DotProduct(FVector::CrossProduct(T,FVector::UpVector),N)>0.)M.I.Append({I,I+2,I+1,I,I+3,I+2});
            else M.I.Append({I,I+1,I+2,I,I+2,I+3});
        }
    }
}
 struct FGlow {FVector P;FLinearColor Tint;float Power;};
struct FParts {
    FNRMeshData Shell,Metal,Glass,Signs;
    TArray<FGlow> Lamps;
    int32 Count()const{return Shell.V.Num()+Metal.V.Num()+Glass.V.Num()+Signs.V.Num();}
    static void Face(FNRMeshData& M,FVector A,FVector B,FVector C,FVector D,FLinearColor Tint,FVector2D Param,bool UnitUV=false){
        FVector T=(B-A).GetSafeNormal(),N=FVector::CrossProduct(T,D-A).GetSafeNormal();
        if(N.IsNearlyZero())return;
        const int32 K=M.V.Num();
        const double X=UnitUV?1.:(B-A).Size()*.01,Y=UnitUV?1.:(D-A).Size()*.01;
        M.Vertex(A,N,{0,0},Tint,T);M.Vertex(B,N,{X,0},Tint,T);
        M.Vertex(C,N,{X,Y},Tint,T);M.Vertex(D,N,{0,Y},Tint,T);
        for(int32 I=0;I<4;++I)M.Aux.Add(Param);
        M.I.Append({K,K+2,K+1,K,K+3,K+2});
    }
    // Recessed dark glass behind a projecting frame. All spans follow the
    // source polygon, including reversed rings and a shared level datum.
    void Side(const FHouse& H,int32 I,bool Close,int32 Remaining=33000){
        const FPlan& Plan=H.Plan;
        const int32 J=(I+1)%H.Base.Num();
        const auto A=H.Base[H.Reverse?J:I],B=H.Base[H.Reverse?I:J];
        const double W=FVector::Dist2D(A,B);
        if(W<85.||W>16500.||(H.Protected.IsValidIndex(I)&&H.Protected[I]))return;
        const double TopA=H.Cornice[H.Reverse?J:I],TopB=H.Cornice[H.Reverse?I:J];
        const double Low=FMath::Max(A.Z,B.Z),Clear=FMath::Min(TopA,TopB)-Low;
        if(Clear<195.)return;
        const FVector X((B.X-A.X)/W,(B.Y-A.Y)/W,0.),Z=FVector::UpVector,Y=FVector::CrossProduct(X,Z);
        const FVector O(A.X,A.Y,Low);
        const bool Shared=Plan.Shared(I),Front=Plan.Front==I&&!Shared;
        const bool Flat=Plan.Kind==2,Shop=Plan.Kind==3,Office=Plan.Kind==4,Factory=Plan.Kind==5;
        const uint32 Seed=Mix(Plan.Seed+uint32(I)*593u);
        const FVector2D Id(H.Family*256.+1.+Plan.Seed%255u,Seed%256u);
        const auto Warm=Color(0xe8dfcd),Slate=Color(0x35414a),Bronze=Color(0x684635);
        const auto Paint=H.Paint;
        const auto Trim=Blend(Paint,(Plan.Accent%3==2)?Bronze:Slate,.71f);
        const auto Frame=(Plan.Accent&1)?Blend(Paint,Warm,.4f):Blend(Slate,Paint,.23f);
        const auto Reveal=Blend(Trim,Slate,.65f)*.49f;
        const auto Accent=Blend(Paint,Plan.Accent%2?Bronze:Slate,.4f);
        auto P=[&](double U,double V,double D){return O+X*U+Z*V+Y*D;};
        auto Quad=[&](FNRMeshData& M,double L,double R,double Bottom,double Top,double D,FLinearColor Tint,FVector2D Key,bool Unit){
            if(R>L&&Top>Bottom)Face(M,P(L,Bottom,D),P(R,Bottom,D),P(R,Top,D),P(L,Top,D),Tint,Key,Unit);
        };
        auto Plate=[&](double L,double R,double Bottom,double Top,double D,FLinearColor Tint){
            Quad(Metal,L,R,Bottom,Top,D,Tint,Id,false);
        };
        auto Box=[&](double L,double R,double Bottom,double Top,double Back,double D,FLinearColor Tint){
            if(R<=L||Top<=Bottom||D<=Back)return;
            Plate(L,R,Bottom,Top,D,Tint);
            Face(Metal,P(L,Top,D),P(R,Top,D),P(R,Top,Back),P(L,Top,Back),Tint*1.12f,Id);
            Face(Metal,P(L,Bottom,Back),P(R,Bottom,Back),P(R,Bottom,D),P(L,Bottom,D),Tint*.54f,Id);
            Face(Metal,P(L,Bottom,Back),P(L,Bottom,D),P(L,Top,D),P(L,Top,Back),Tint*.83f,Id);
            Face(Metal,P(R,Bottom,D),P(R,Bottom,Back),P(R,Top,Back),P(R,Top,D),Tint*.83f,Id);
        };
        // Complete solid cladding masks the distant window shader up to the
        // eaves. A physical inlet, sill and glazing are laid out on this plane.
        if(Shared||W<160.){Face(Shell,A+Y*1.95-Z*3.,B+Y*1.95-Z*3.,P(W,TopB-Low,1.95),P(0.,TopA-Low,1.95),Paint,Id);return;}
        const int32 Levels=FMath::Clamp(Plan.Levels,1,FMath::Max(1,int32(Clear/189.)));
        const double Storey=Clear/Levels;
        const int32 Bays=H.BayCount(W);
        // Leave the original mapped windows visible if even a full storey
        // would not fit in this block. Never stop in the middle of a bay.
        if(Remaining<186+32*Bays)return;
        const int32 Want=FMath::Min(Levels,Close?5:3);
        const bool Profiles=Close&&Remaining>=512+Bays*108*FMath::Min(2,Want);
        const int32 PerFloor=45+Bays*((Profiles?106:34)+(Flat&&(Front||I==H.MainEdge)?67:0));
        const int32 VisibleFloors=FMath::Clamp((Remaining-172)/PerFloor,1,Want);
        const double Cover=VisibleFloors*Storey;
        Face(Shell,A+Y*1.95-Z*3.,B+Y*1.95-Z*3.,P(W,VisibleFloors==Levels?TopB-Low:Cover,1.95),
             P(0.,VisibleFloors==Levels?TopA-Low:Cover,1.95),Paint,Id);
        const double Bay=W/Bays;
        const bool Through=H.ShopSpaces.ContainsByPredicate([](const auto& Space){return !Space.Opening.Window;});
        const int32 Door=Through?INDEX_NONE:H.EntranceBay(I,Bays);
        const bool Pitched=Plan.Roof!=0;
        const double D=Pitched?22.+Plan.Accent*1.9:9.;
        const double Top=Clear;
        if(FMath::Abs(TopB-TopA)<5.&&(!Pitched||H.RoofLines.IsEmpty())){
            Box(-1.,W+1.,Top-15.,Top+1.,.5,D,Pitched?H.Slates:Trim);
            Box(0.,W,Top-22.,Top-15.,1.,D*.62,Frame);
        }
        Face(Metal,A+Y*3.-Z*2.,B+Y*3.-Z*2.,P(W,33.,3.),P(0.,33.,3.),Accent*.64f,Id);
        if(Close&&W>420.){
            const double Drain=(Seed&1)?13.:W-13.;
            Box(Drain-4.,Drain+4.,9.,Top-14.,2.,13.,Trim);
            for(double V=52.;V<Top-20.&&V<1800.;V+=217.)Plate(Drain-5.,Drain+5.,V,V+4.,14.,Frame);
        }
        const int32 Style=Plan.Accent%4;
        const FLinearColor SignPalette[]={Color(0xf25732),Color(0x14b2ce),Color(0xffae37),Color(0xe64276),Color(0x19a694),Color(0x4364d3)};
        const auto Brand=SignPalette[Plan.Seed%6u];
        auto Light=[&](double U,double V,double Depth,FLinearColor Tint,float Power){
            if(Lamps.Num()<32)Lamps.Add(FGlow{P(U,V,Depth),Tint,Power});
        };
        const bool MappedSign=H.ShopSpaces.ContainsByPredicate([&](const auto& Space){
            return Space.Side==I&&!Space.Opening.Window;
        });
#include "NRStreetArchitecture.inl"
        if(Front&&Shop&&!MappedSign&&W>350.&&Storey>264.){
            const double Ht=FMath::Min(Storey-13.,359.),Board=FMath::Clamp(Ht*.205,49.,80.);
            Box(8.,W-8.,Ht-Board,Ht,.8,30.,Trim);
            Quad(Signs,13.,W-13.,Ht-Board+3.,Ht-3.,31.,Brand,{(H.Japan?0.:768.)+Plan.Seed%255u+1.,double(Seed%256u)},true);
            const double Awning=Style==2?76.:48.;
            Box(6.,W-6.,Ht-Board-8.,Ht-Board,1.,Awning,Style==2?Brand*.54f:Slate);
            Quad(Signs,14.,W-14.,Ht-Board-7.,Ht-Board-3.,Awning+1.,Warm,{513.,1.},true);
            Light(W*.5,Ht-Board-18.,100.,Blend(Color(0xffd09c),Brand,.31f),820.f);
            if(W>525.&&Clear>480.&&Close){
                const double U=(Seed&2)?30.:W-30.,H1=Ht+14.,H2=FMath::Min(Clear-35.,H1+315.);
                Box(U-10.,U+10.,H1,H2,3.,88.,Trim);
                const FVector2D K((H.Japan?256.:1024.)+1.+Seed%255u,Plan.Seed%256u);
                for(int32 S:{-1,1}){
                    const double U1=U+S*11.,L=S<0?11.:85.,R=S<0?85.:11.;
                    Face(Signs,P(U1,H1+5.,L),P(U1,H1+5.,R),P(U1,H2-5.,R),P(U1,H2-5.,L),Brand,K,true);
                }
                Light(U,H1+76.,105.,Brand,355.f);
            }
        }
        for(int32 F=0;F<VisibleFloors;++F){
            const bool Ground=F==0;
            const double Start=Storey*F;
            const bool Gallery=Flat&&!Ground&&W>420.&&(Front||I==H.MainEdge)&&Bay>=170.;
            if(!Ground&&(Flat||Office||Shop)){
                Box(0.,W,Start-8.,Start+9.,1.,Gallery?61.:13.,Accent);
            }
            for(int32 JBay=0;JBay<Bays;++JBay){
                const bool Entry=Ground&&Door==JBay;
                const bool Store=Shop&&Ground&&Front;
                const uint32 Key=Mix(Seed+uint32(F*151+JBay*23));
                const double Axis=Bay*(JBay+.5);
                if(Ground&&MappedSign&&H.ShopSpaces.ContainsByPredicate([&](const auto& Space){
                    return !Space.Opening.Window&&Space.Side==I&&Axis+Bay*.48>Space.L&&Axis-Bay*.48<Space.R;
                }))continue;
                const bool Service=!Front&&!Office&&!Gallery&&!Store&&(Key%7u<2u||Factory);
                if(!Entry&&((!Front&&!Office&&!Factory&&Ground&&Key%4u==0)||(Factory&&!Front&&JBay%3==2)))continue;
                const double Fraction=Store?.92:Office?.85:Gallery?.80:Service?.39:Style==1?.72:Style==3?.55:.64;
                const double Span=FMath::Min(Bay-28.,Entry?(Factory?410.:Store?185.:112.):Bay*Fraction);
                if(Span<51.)continue;
                const double L=Axis-Span*.5,R=Axis+Span*.5;
                const double Sill=Start+(Entry?6.:Store?18.:Gallery?23.:Service?Storey*.52:Office?Storey*.19:FMath::Min(104.,Storey*.31));
                double Head=Start+Storey*(Service?.79:Office?.89:.818);
                if(Entry&&!Factory)Head=FMath::Min(Storey-24.,Store?253.:223.);
                if(Store)Head=FMath::Min(Head,FMath::Min(Storey-13.,359.)*.795-15.);
                if(Head-Sill<35.||H.Reserved(I,L-6.,R+6.,Low+Sill-5.,Low+Head+7.,false))continue;
                const bool Detailed=Profiles&&(F<=2||Front);
                const auto Edge=Entry?Trim:Frame;
                if(Factory&&Entry){
                    Box(L,R,Sill,Head,1.,8.,Trim);
                    const double Pitch=Detailed?17.:38.;
                    for(double V=Sill+3.;V<Head;V+=Pitch)Plate(L+3.,R-3.,V,V+2.,9.5,Accent);
                    Box(L-8.,R+8.,Head,Head+12.,1.,43.,Frame);
                    continue;
                }
                // Reveals are geometrically deeper than the pane, with distinct
                // frames and a drip sill carrying a hard highlight.
                Plate(L-6.,R+6.,Sill-5.,Head+6.,3.5,Reveal);
                if(Entry&&!Store&&!Office){
                    Box(L,R,Sill,Head,3.,8.,Style==3?Bronze:Trim);
                    const double Inset=Span*.19;
                    Quad(Glass,L+Inset,R-Inset,Sill+58.,Head-13.,8.6,Color(0x394654),{Id.X,double(Key%256u)},true);
                    Box(R-12.,R-9.,Sill+71.,Sill+124.,8.6,14.,Warm);
                    Box(L-20.,R+20.,Head+7.,Head+18.,2.,58.,Accent);
                    Box(L-10.,R+10.,-5.,7.,1.,35.,Frame);
                    if(L>36.&&Plan.Kind!=1)Box(L-27.,L-12.,114.,141.,2.,9.,Slate);
                    Quad(Signs,L+5.,R-5.,Head+8.,Head+12.,59.,Warm,{513.,2.},true);
                    if(Close)Light(Axis,Head-17.,64.,Color(0xffca88),182.f);
                    continue;
                }
                const auto Pane=Blend(Color(0x1e2c39),Color(0x557086),float(Key%7u)*.091f);
                Quad(Glass,L,R,Sill,Head,4.5,Pane,{Id.X,double(Key%256u)},true);
                if(Detailed){
                    Box(L-5.,L+2.,Sill-4.,Head+5.,3.,11.,Edge);
                    Box(R-2.,R+5.,Sill-4.,Head+5.,3.,11.,Edge);
                    Box(L,R,Head-2.,Head+5.,3.,12.,Edge);
                    Box(L-6.,R+6.,Sill-6.,Sill+2.,2.,16.,Accent);
                }else{
                    Plate(L-3.,L+2.,Sill-4.,Head+4.,8.,Edge);
                    Plate(R-2.,R+3.,Sill-4.,Head+4.,8.,Edge);
                    Plate(L,R,Sill-5.,Sill+2.,9.,Edge);
                }
                if(Span>111.&&(!Office||Style!=0))Plate(Axis-2.2,Axis+2.2,Sill,Head,9.,Edge);
                if((Store||Office||Style==2)&&Head-Sill>120.)
                    Plate(L,R,Head-33.,Head-28.,9.,Edge);
                if(Gallery){
                    Box(Axis-Bay*.5+2.,Axis+Bay*.5-2.,Start+10.,Start+47.,51.,61.,Frame);
                    Box(Axis-Bay*.5+2.,Axis+Bay*.5-2.,Start+100.,Start+105.,53.,61.,Trim);
                    const double Pitch=Detailed?24.:52.;
                    for(double T=Axis-Bay*.5+7.;T<Axis+Bay*.5;T+=Pitch)
                        Plate(T-1.8,T+1.8,Start+45.,Start+102.,58.,Trim);
                }
                if(Detailed&&Gallery&&Bay>225.&&F<=3&&(Seed&2u)&&JBay==int32(Seed%uint32(Bays))){
                    const double U=Axis+((Seed&4u)?1.:-1.)*(Bay*.5-53.);
                    const auto Housing=Blend(Warm,Frame,.33f);
                    Box(U-38.,U+38.,Start+13.,Start+70.,14.,43.,Housing);
                    Plate(U-31.,U+18.,Start+19.,Start+63.,44.,Slate);
                    for(int32 G=0;G<8;++G)Plate(U-31.,U+18.,Start+21.+G*5.,Start+22.5+G*5.,44.6,Housing);
                    Plate(U+23.,U+33.,Start+46.,Start+57.,44.,Frame);
                }
                if(Detailed&&Service&&Sill>Start+107.&&Span>64.&&Key%3u==0){
                    Box(Axis-21.,Axis+21.,Sill-67.,Sill-29.,3.,16.,Frame);
                    Plate(Axis-18.,Axis+18.,Sill-63.,Sill-33.,16.5,Reveal);
                    for(int32 K=0;K<5;++K)
                        Plate(Axis-18.,Axis+18.,Sill-61.+K*6.,Sill-58.+K*6.,17.,Accent);
                }
                if(Detailed&&Plan.Kind==1&&!Entry&&!Service&&F==0&&Style==3&&Span>87.&&Head+23.<Cover){
                    Box(L-9.,R+9.,Head+7.,Head+20.,2.,25.,Accent);
                    Box(L-8.,L-2.,Sill,Head+7.,6.,16.,Frame);
                    Box(R+2.,R+8.,Sill,Head+7.,6.,16.,Frame);
                    const double Drop=(Head-Sill)*(.08+.40*double(Key%6u)/5.);
                    Plate(L,R,Head-Drop,Head+7.,14.,Blend(Trim,Warm,.36f));
                    for(double V=Head;V>Head-Drop;V-=6.)Plate(L,R,V-1.,V,14.5,Reveal);
                    Box(L,R,Head-Drop-3.,Head-Drop,5.,17.,Frame);
                }
                if(Entry&&Store)Plate(Axis+5.,Axis+9.,71.,131.,14.,Warm);
            }
        }
    }
    void Finish(const FHouse& H,bool Close){
#include "NRRoofServices.inl"
    }
};
}

// Fold the triangulated footprint itself. Clipping each original triangle to
// the lowest roof plane preserves recesses and courtyard notches, even where
// the ridge crosses several triangles. Profile changes also split the walls.
namespace NRCityArchitecture {
struct FCreases {
    struct FPlane {
        FVector2D Normal;
        double Origin=0.,Run=1.;
        double Height(FVector2D Q)const{return (FVector2D::DotProduct(Normal,Q)-Origin)/Run;}
    };
    FPlane Planes[4];
    int32 Count=0;
    bool Plan(const TArray<FVector2D>& Ring,int32 LongEdge,int32 Type,bool Across){
        if(Ring.Num()<5||Ring.Num()>40||LongEdge<0||Type<1||Type>4)return false;
        FVector2D X=(Ring[(LongEdge+1)%Ring.Num()]-Ring[LongEdge]).GetSafeNormal();
        if(Across)X=FVector2D(-X.Y,X.X);
        const FVector2D Y(-X.Y,X.X);
        double L=1.e10,R=-1.e10,B=1.e10,T=-1.e10;
        for(const auto& Q:Ring){
            const double U=FVector2D::DotProduct(Q,X),V=FVector2D::DotProduct(Q,Y);
            L=FMath::Min(L,U);R=FMath::Max(R,U);B=FMath::Min(B,V);T=FMath::Max(T,V);
        }
        if(R-L<185.||T-B<185.||FMath::Max(R-L,T-B)>4800.)return false;
        const double Half=(T-B)*.5;
        Planes[Count++]={Y,B,Type==4?T-B:Half};
        if(Type!=4)Planes[Count++]={-Y,-T,Half};
        if(Type==2||Type==3){
            const double End=Type==3?(R-L)*.5:FMath::Min((R-L)*.34,Half);
            Planes[Count++]={X,L,End};Planes[Count++]={-X,-R,End};
        }
        return true;
    }
    double Peak(FVector2D P)const{
        double H=1.;for(int32 I=0;I<Count;++I)H=FMath::Min(H,Planes[I].Height(P));return FMath::Max(0.,H);
    }
    void Build(FNRMeshData& Roof,const TArray<FVector2D>& Ring,const TArray<int32>& Tris,double Eaves,double Rise,
               FVector2D Center,double Size,FLinearColor Shade)const{
        using FPolygon=TArray<FVector2D,TInlineAllocator<10>>;
        for(int32 J=0;J+2<Tris.Num();J+=3)for(int32 I=0;I<Count;++I){
            FPolygon Poly;for(int32 K=0;K<3;++K)Poly.Add(Ring[Tris[J+K]]);
            for(int32 C=0;C<Count&&Poly.Num()>=3;++C){
                if(C==I)continue;
                auto Inside=[&](FVector2D P){return Planes[C].Height(P)-Planes[I].Height(P);};
                FPolygon Next;
                for(int32 K=0;K<Poly.Num();++K){
                    const auto A=Poly[K],B=Poly[(K+1)%Poly.Num()];
                    const double U=Inside(A),V=Inside(B);
                    if(U>=0.)Next.Add(A);
                    if((U>0.&&V<0.)||(U<0.&&V>0.))Next.Add(FMath::Lerp(A,B,U/(U-V)));
                }
                Poly=MoveTemp(Next);
            }
            if(Poly.Num()<3)continue;
            const int32 First=Roof.V.Num();
            for(const auto& P:Poly){
                const FVector2D UV=Size>0.?FVector2D((P.Y-Center.Y)/Size+.5,.5-(P.X-Center.X)/Size):FVector2D::ZeroVector;
                Roof.Vertex(FVector(P,Eaves+Rise*Peak(P)),FVector::UpVector,UV,Shade,FVector::ForwardVector);
            }
            for(int32 K=2;K<Poly.Num();++K){
                const double Area=FVector2D::CrossProduct(Poly[K-1]-Poly[0],Poly[K]-Poly[0]);
                if(Area>.01)Roof.I.Append({First,First+K,First+K-1});
                else if(Area<-.01)Roof.I.Append({First,First+K-1,First+K});
            }
        }
    }
    void Close(FNRMeshData& Wall,TArray<FVector2D>& Tags,FVector2D A,FVector2D B,double Base,double Rise,double Rows,
               FVector N,FVector T,FLinearColor Tint,double Phase,bool Reverse)const{
        TArray<double,TInlineAllocator<8>> Steps;
        Steps.Add(0.);Steps.Add(1.);
        for(int32 I=0;I<Count;++I)for(int32 J=0;J<I;++J){
            const double U=Planes[I].Height(A)-Planes[J].Height(A),V=Planes[I].Height(B)-Planes[J].Height(B);
            if(U*V<0.)Steps.Add(U/(U-V));
        }
        Steps.Sort();
        for(int32 I=1;I<Steps.Num();++I){
            if(Steps[I]-Steps[I-1]<.0001)continue;
            const FVector2D L=FMath::Lerp(A,B,Steps[I-1]),R=FMath::Lerp(A,B,Steps[I]);
            const double H=Peak(L)*Rise,G=Peak(R)*Rise;
            if(FMath::Max(H,G)<.1)continue;
            const int32 First=Wall.V.Num();
            for(const auto& P:{FVector(L,Base),FVector(R,Base),FVector(R,Base+G),FVector(L,Base+H)}){
                Wall.Vertex(P,N,FVector2D(0.,Rows),Tint,T);Tags.Emplace(Phase,0.);
            }
            if(G>.05)Wall.I.Append({First,First+(Reverse?1:2),First+(Reverse?2:1)});
            if(H>.05)Wall.I.Append({First,First+(Reverse?2:3),First+(Reverse?3:2)});
        }
    }
};
}
