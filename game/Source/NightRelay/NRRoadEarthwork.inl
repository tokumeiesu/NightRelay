#include "Async/ParallelFor.h"
#include "NRBridgeGradeGuard.h"
#include "NRRoadProfiles.inl"

namespace NRFormation {
struct FWork {
    FIntPoint Key;
    TArray<int32,TInlineAllocator<3>> Runs;
    TArray<int32> Guards,Parcels,Channels,Hubs,Pads,Bridges;
    int32 Div=2,Required=1; bool SteepRoadBed=false;
    int32 Edge[4]={1,1,1,1};
    FCell Patch;
    double Peak=0.;
};
struct FGrader {
    const FRequest& In;
    const FSurvey& S;
    FAlignment Alignment;
    TArray<int32> Slots;
    TArray<FWork> Jobs;
    TArray<FKeep> Guards;
    TArray<FBridgeCeiling> Bridges;
    TArray<const FParcel*> Lots;
    int32 X0,Y0,X1,Y1;
    explicit FGrader(const FRequest& Query):In(Query),S(*Query.Source),Alignment(S){
        const auto Bounds=S.Bounds(In.Update);
        X0=Bounds.Min.X;Y0=Bounds.Min.Y;X1=Bounds.Max.X-1;Y1=Bounds.Max.Y-1;
        Slots.Init(INDEX_NONE,S.Grid*S.Grid);
    }
    int32 Index(int32 X,int32 Y)const{
        return X>=X0&&Y>=Y0&&X<=X1&&Y<=Y1?Slots[Y*S.Grid+X]:INDEX_NONE;
    }
    FWork& Cell(FIntPoint K){
        auto& Id=Slots[K.Y*S.Grid+K.X];
        if(Id==INDEX_NONE){Id=Jobs.AddDefaulted();Jobs[Id].Key=K;}
        return Jobs[Id];
    }
    // Iterate a narrow band around a line. A diagonal arterial does not need
    // every cell inside the rectangle enclosing its two ends.
    template<class Fn> void Corridor(FVector2D A,FVector2D B,double Pad,Fn Visit)const{
        const double AX=(A.Y+S.Extent)/S.Step,AY=(S.Extent-A.X)/S.Step;
        const double BX=(B.Y+S.Extent)/S.Step,BY=(S.Extent-B.X)/S.Step;
        const double Margin=Pad/S.Step+.0001;
        const int32 First=FMath::Max(Y0,FMath::FloorToInt(FMath::Min(AY,BY)-Margin));
        const int32 Last=FMath::Min(Y1,FMath::FloorToInt(FMath::Max(AY,BY)+Margin));
        for(int32 Y=First;Y<=Last;++Y){
            double L=AX,R=BX;
            if(FMath::Abs(AY-BY)>1.e-7){
                L=FMath::Lerp(AX,BX,FMath::Clamp((Y-Margin-AY)/(BY-AY),0.,1.));
                R=FMath::Lerp(AX,BX,FMath::Clamp((Y+1.+Margin-AY)/(BY-AY),0.,1.));
            }
            const int32 Begin=FMath::Max(X0,FMath::FloorToInt(FMath::Min(L,R)-Margin));
            const int32 End=FMath::Min(X1,FMath::FloorToInt(FMath::Max(L,R)+Margin));
            for(int32 X=Begin;X<=End;++X)Visit(FIntPoint(X,Y));
        }
    }
    static double Distance(FVector2D P,FVector2D A,FVector2D B){
        const auto D=B-A;
        const double T=FMath::Clamp(FVector2D::DotProduct(P-A,D)/FMath::Max(1.,D.SizeSquared()),0.,1.);
        return (P-A-D*T).Size();
    }
    bool Relevant(const FAxis& R)const{
        if(In.Update==INDEX_NONE)return true;
        const auto C=S.World((X0+X1+1.)*.5,(Y0+Y1+1.)*.5);
        const double Radius=S.Step*.5*FMath::Max(X1-X0+1,Y1-Y0+1)+14000.;
        return (FMath::Max(R.A.X,R.B.X)>=C.X-Radius&&FMath::Min(R.A.X,R.B.X)<=C.X+Radius&&
                FMath::Max(R.A.Y,R.B.Y)>=C.Y-Radius&&FMath::Min(R.A.Y,R.B.Y)<=C.Y+Radius);
    }
    void Build(){
        FBranchIndex Branches;
        double Length=0.;int32 Count=0;
        for(const auto& Page:In.Sheets)if(Page)for(const auto& R:Page->Roads)if(Relevant(R)){
            Length+=(R.B-R.A).Size();++Count;Branches.Remember(R);
        }
        const double Spacing=FMath::Max(435.,Length/420000.);
        Alignment.Runs.Reserve(Count);
        Alignment.Nodes.Reserve(FMath::CeilToInt(Length/Spacing)+Count*2);
        for(const auto& Page:In.Sheets)if(Page){
            for(const auto& R:Page->Roads)if(Relevant(R))
                Branches.Split(R,[&](const FAxis& Part){Alignment.Add(Part,Spacing);});
            Guards.Append(Page->Structures);
            Bridges.Append(Page->Bridges);
            for(const auto& Parcel:Page->Lots)Lots.Add(&Parcel);
        }
        // Solve flat bank-to-bank datum for every connected low/medium bridge span.
        if(!Bridges.IsEmpty()){
            const int32 BN=Bridges.Num();
            TArray<int32> Comp;Comp.Init(INDEX_NONE,BN);
            TMap<FIntPoint,TArray<int32,TInlineAllocator<4>>> Ends;
            auto Key=[](FVector2D P){return FIntPoint(FMath::RoundToInt(P.X/45.),FMath::RoundToInt(P.Y/45.));};
            for(int32 I=0;I<BN;++I){
                Ends.FindOrAdd(Key(Bridges[I].A)).Add(I);
                Ends.FindOrAdd(Key(Bridges[I].B)).Add(I);
            }
            TArray<int32> Stack;
            int32 NextComp=0;
            for(int32 Seed=0;Seed<BN;++Seed){
                if(Comp[Seed]!=INDEX_NONE)continue;
                const int32 CId=NextComp++;
                Stack.Reset();Stack.Add(Seed);Comp[Seed]=CId;
                TArray<int32> Members;
                TArray<TPair<FVector2D,double>> Anchors;
                while(!Stack.IsEmpty()){
                    const int32 Cur=Stack.Pop(EAllowShrinking::No);
                    Members.Add(Cur);
                    const auto& B=Bridges[Cur];
                    if(B.RiseA<=35.)Anchors.Emplace(B.A,S.Height(B.A));
                    if(B.RiseB<=35.)Anchors.Emplace(B.B,S.Height(B.B));
                    for(const FVector2D& Pt:{B.A,B.B}){
                        const FIntPoint K=Key(Pt);
                        for(int32 DY=-1;DY<=1;++DY)for(int32 DX=-1;DX<=1;++DX){
                            if(const auto* Bin=Ends.Find(K+FIntPoint(DX,DY)))for(int32 Peer:*Bin){
                                if(Comp[Peer]!=INDEX_NONE)continue;
                                const auto& PB=Bridges[Peer];
                                if(FVector2D::DistSquared(Pt,PB.A)<48.*48.||FVector2D::DistSquared(Pt,PB.B)<48.*48.){
                                    Comp[Peer]=CId;Stack.Add(Peer);
                                }
                            }
                        }
                    }
                }
                // Check whether this bridge crosses/touches a mapped river channel.
                bool bNearRiver=false;double WaterSum=0.;int32 WaterCnt=0;
                for(int32 M:Members){
                    const auto& Br=Bridges[M];
                    const FVector2D Mid=(Br.A+Br.B)*.5;
                    for(const auto& Ch:S.Channels){
                        if(!Ch.bHasWater)continue;
                        if(Mid.X>Ch.North+3500.||Mid.X<Ch.South-3500.||
                           Mid.Y<FMath::Min(Ch.LeftN,Ch.LeftS)-3500.||Mid.Y>FMath::Max(Ch.RightN,Ch.RightS)+3500.)continue;
                        bNearRiver=true;WaterSum+=Ch.At(Mid);++WaterCnt;
                        if(WaterCnt>=12)break;
                    }
                    if(WaterCnt>=12)break;
                }
                bool bClampedRiver=false;
                if(bNearRiver&&WaterCnt>0&&Anchors.Num()>=2){
                    const double WZ=WaterSum/WaterCnt;
                    double MinZ=Anchors[0].Value,MaxZ=Anchors[0].Value;
                    for(const auto& An:Anchors){MinZ=FMath::Min(MinZ,An.Value);MaxZ=FMath::Max(MaxZ,An.Value);}
                    // Estimate representative bank-to-bank chord length.
                    double SpanLen=0.;
                    for(int32 I=0;I<Anchors.Num();++I)for(int32 J=I+1;J<Anchors.Num();++J)
                        SpanLen=FMath::Max(SpanLen,FVector2D::Distance(Anchors[I].Key,Anchors[J].Key));
                    bool bC=false;
                    NRRiver::flatBankDatum(WZ,SpanLen,MinZ,MaxZ,bC);
                    if(bC){
                        for(auto& An:Anchors)if(An.Value>MaxZ){An.Value=MaxZ;bClampedRiver=true;}
                    }
                }
                auto EvalEnd=[&](const FVector2D& P,double Rise){
                    if(Rise<=35.){
                        for(const auto& An:Anchors)if(FVector2D::DistSquared(P,An.Key)<4.)return An.Value;
                        return S.Height(P);
                    }
                    if(Anchors.Num()>=2){
                        double SumW=0.,SumZ=0.;
                        for(const auto& An:Anchors){const double W=1./FMath::Max(100.,FVector2D::Distance(P,An.Key));SumW+=W;SumZ+=An.Value*W;}
                        return SumZ/SumW;
                    }
                    return Anchors.Num()==1?Anchors[0].Value:S.Height(P);
                };
                for(int32 M:Members){
                    Bridges[M].ZA=EvalEnd(Bridges[M].A,Bridges[M].RiseA);
                    Bridges[M].ZB=EvalEnd(Bridges[M].B,Bridges[M].RiseB);
                    Bridges[M].bFlatRiver=bClampedRiver||bNearRiver;
                }
            }
        }
        Branches.Buckets.Empty();Alignment.Finish();
        TSet<FIntPoint> Seats;
        auto JointId=[](FVector2D P){return FIntPoint(FMath::RoundToInt(P.X),FMath::RoundToInt(P.Y));};
        for(const auto& Page:In.Sheets)if(Page)for(const auto& L:Page->Landings){
            if(Alignment.ContinueToBridge(L))Seats.Add(JointId(L.Joint));
            else Guards.Add({L.Joint,L.Joint+(L.Deck-L.Joint).GetSafeNormal()*FMath::Min(460.,(L.Deck-L.Joint).Size()),L.Half+135.,1150.});
        }
        if(In.Update!=INDEX_NONE)for(const auto& Previous:In.Previous)
            if(!S.Locked.Contains(Previous.Key))Cell(Previous.Key);
        for(int32 I=0;I<Alignment.Runs.Num();++I){
            const auto& R=Alignment.Runs[I];
            const double Bed=FMath::Max3(R.Road.Half,R.Road.HubA,R.Road.HubB)+R.Buffer;
            const double Extent=Bed+R.Feather;
            Corridor(R.Road.A,R.Road.B,Extent,[&](FIntPoint Key){
                if(S.Locked.Contains(Key))return;
                const double D=Distance(S.World(Key.X+.5,Key.Y+.5),R.Road.A,R.Road.B)-.708*S.Step;
                if(D>Extent)return;
                FWork& Job=Cell(Key);Job.Runs.Add(I);
                const double Desired=D>Bed+175.?(R.Severity>135.?445.:840.):
                    R.Severity>102.||R.GradeChange>.054?128.:
                    R.Severity>19.||R.GradeChange>.011?215.:
                    R.Severity>3.?395.:740.;
                                // A coarse DEM can place both edges of one narrow road
                // inside a single terrain triangle despite adapting its centreline.
                // Reserve extra samples only where one existing road's own
                // observed transverse profile is steep, never between roads.
                const auto V=S.World(Key.X+.5,Key.Y+.5)-R.Road.A;
                const double U=FMath::Clamp(FVector2D::DotProduct(V,R.Dir),0.,R.Length);
                const auto P=R.Road.A+R.Dir*U;
                const FVector2D Right(-R.Dir.Y,R.Dir.X);
                const auto Off=Right*(R.Road.Half*.90);
                const double RawCross=FMath::Abs(S.Height(P+Off)-S.Height(P-Off));
                if(D<=R.Road.Half&&R.Road.HubA<=0.&&R.Road.HubB<=0.&&
                   RawCross>FMath::Max(75.,R.Road.Half*.24))
                    Job.SteepRoadBed=true;
                const int32 Div=S.Step>Desired*2.?4:2;
                Job.Div=FMath::Max(Job.Div,Div);
            });
        }
        for(int32 I=0;I<Alignment.Junctions.Num();++I){
            const auto& H=Alignment.Junctions[I];
            Corridor(H.P,H.P,H.Radius*1.85,[&](FIntPoint K){
                const int32 Id=Index(K.X,K.Y);if(Id==INDEX_NONE)return;
                auto& Job=Jobs[Id];Job.Hubs.Add(I);
                if(Job.Div>2&&S.Step/Job.Div>230.)Job.Div=FMath::Min(4,Job.Div*2);
            });
        }
        // Physical water and tunnel masks are independent of these pads.
        // Preserve the old pad for measured or unpaired landings only.
        for(const auto& Pad:S.Supports)if(!Seats.Contains(JointId(Pad.A)))Guards.Add(Pad);
        for(int32 I=0;I<In.CommittedSeats.Num();++I){
            const auto& Pad=In.CommittedSeats[I];
            Corridor(Pad.A,Pad.B,Pad.Half+Pad.Feather,[&](FIntPoint K){
                const int32 Id=Index(K.X,K.Y);if(Id!=INDEX_NONE)Jobs[Id].Pads.Add(I);
            });
        }
        for(int32 I=0;I<Guards.Num();++I){
            const auto& G=Guards[I];
            Corridor(G.A,G.B,G.Half+G.Feather,[&](FIntPoint K){
                const int32 Id=Index(K.X,K.Y);if(Id!=INDEX_NONE)Jobs[Id].Guards.Add(I);
            });
        }
        for(int32 I=0;I<Bridges.Num();++I){
            const auto& B=Bridges[I];
            // Expand corridor cleanly beyond grounded abutments so approaches blend smoothly with zero tent peaks.
            const FVector2D Dir=(B.B-B.A).GetSafeNormal();
            const double PadEnd=B.bFlatRiver?2800.:900.;
            Corridor(B.A-Dir*PadEnd,B.B+Dir*PadEnd,B.Half+950.,[&](FIntPoint K){
                const int32 Id=Index(K.X,K.Y);if(Id!=INDEX_NONE){Jobs[Id].Bridges.Add(I);Jobs[Id].Div=FMath::Max(Jobs[Id].Div,4);}
            });
        }
        for(int32 I=0;I<S.Channels.Num();++I){
            const auto& R=S.Channels[I];
            const int32 XMin=FMath::Max(X0,FMath::FloorToInt((FMath::Min(R.LeftN,R.LeftS)+S.Extent-420.)/S.Step));
            const int32 XMax=FMath::Min(X1,FMath::FloorToInt((FMath::Max(R.RightN,R.RightS)+S.Extent+420.)/S.Step));
            const int32 YMin=FMath::Max(Y0,FMath::FloorToInt((S.Extent-R.North-420.)/S.Step));
            const int32 YMax=FMath::Min(Y1,FMath::FloorToInt((S.Extent-R.South+420.)/S.Step));
            for(int32 Y=YMin;Y<=YMax;++Y)for(int32 X=XMin;X<=XMax;++X){
                const int32 Id=Index(X,Y);
                if(Id!=INDEX_NONE){Jobs[Id].Channels.Add(I);Jobs[Id].Div=FMath::Max(Jobs[Id].Div,4);}
            }
        }
        for(int32 I=0;I<Lots.Num();++I){
            const auto& P=*Lots[I];
            // AABB plus the foundation runout, in local tangent coordinates.
            const int32 Col0=FMath::Max(X0,FMath::FloorToInt((S.Extent+P.Min.Y-335.)/S.Step));
            const int32 Col1=FMath::Min(X1,FMath::FloorToInt((S.Extent+P.Max.Y+335.)/S.Step));
            const int32 Row0=FMath::Max(Y0,FMath::FloorToInt((S.Extent-P.Max.X-335.)/S.Step));
            const int32 Row1=FMath::Min(Y1,FMath::FloorToInt((S.Extent-P.Min.X+335.)/S.Step));
            for(int32 Y=Row0;Y<=Row1;++Y)for(int32 X=Col0;X<=Col1;++X){
                const int32 Id=Index(X,Y);if(Id!=INDEX_NONE)Jobs[Id].Parcels.Add(I);
            }
        }
        if(In.Update!=INDEX_NONE)for(auto& Job:Jobs){
            const auto K=Job.Key;
            if(K.X==X0||K.X==X1||K.Y==Y0||K.Y==Y1)
                if(const auto* Old=In.Previous.Find(K))Job.Div=FMath::Max(Job.Div,Old->N);
        }
    }
    double Form(const FWork& Job,FVector2D P,double Base)const{
        double Weight=0.,Sum=0.,Influence=0.,Lane=0.;
        for(int32 I:Job.Runs){
            const auto& R=Alignment.Runs[I];
            const auto V=P-R.Road.A;
            const double Along=FVector2D::DotProduct(V,R.Dir);
            const double U=FMath::Clamp(Along,0.,R.Length);
            const double D=(V-R.Dir*U).Size();
            const double Hub=FMath::Max(
                R.Road.HubA*(1.-Ease(U/FMath::Max(400.,R.Road.HubA*1.45))),
                R.Road.HubB*(1.-Ease((R.Length-U)/FMath::Max(400.,R.Road.HubB*1.45))));
            const double Width=FMath::Max(Hub,R.Road.Half);
            const double Margin=D-Width,FromEnd=FMath::Abs(Along-U);
            if(Margin>=R.Buffer+R.Feather)continue;
            const double Inside=1.-Ease((Margin-28.)/R.Buffer);
            const double Strength=1.-Ease((Margin-R.Buffer)/R.Feather);
            // The nearest carriageway owns its pavement. Allow secondary
            // influences in the verge but not over a lane in a switchback.
            const double EndInfluence=1./(1.+FMath::Square(FromEnd/FMath::Max(110.,Width*.65)));
            const double Score=Strength*EndInfluence*(.014+Inside*Inside*11.)/
                               (1.+FMath::Square(D/FMath::Max(Width,150.)));
            if(Score<.0000001)continue;
            const double Grade=U==0.?R.Tangents[0]:R.Tangents.Last();
            const double H=R.At(U,Alignment.Nodes)+Grade*FMath::Clamp(Along-U,-R.Buffer,R.Buffer);
            const double Cross=FMath::Min(R.Road.Half+70.,FMath::Abs(V.Y*R.Dir.X-V.X*R.Dir.Y));
            // A symmetric, softened crown. Never depends on source way direction.
            const double Shoulder=FMath::Min(11.,.014*(FMath::Sqrt(Cross*Cross+4900.)-70.));
            const double Crown=Shoulder*(1.-Ease(Hub/FMath::Max(1.,R.Road.Half)))*Ease(R.Severity/10.);
            Sum+=(H-Crown-Base)*Score;
            Weight+=Score;Influence=FMath::Max(Influence,Strength);Lane=FMath::Max(Lane,Inside);
        }
        if(Weight<1.e-10)return Base;
        double Bed=Sum/Weight;
        if(!Job.Hubs.IsEmpty()&&Lane>.01){
            double Target=0.,Total=0.,Mix=0.;
            for(int32 I:Job.Hubs){
                const auto& Hub=Alignment.Junctions[I];
                const double D=(P-Hub.P).Size()/Hub.Radius;
                if(D>=1.85)continue;
                const double Mask=1.-Ease((D-.77)/1.08);
                const double W=Mask*Mask/(.24+D*D);
                Target+=(Hub.At(P)-Base)*W;
                Total+=W;Mix=FMath::Max(Mix,Mask);
            }
            if(Total>1.e-9)Bed=FMath::Lerp(Bed,Target/Total,Mix*Lane);
        }
        if(Lane<.999){
            double Permit=1.;
            for(int32 I:Job.Parcels){
                Permit=FMath::Min(Permit,Ease(Lots[I]->Clearance(P,330.)/330.));
                if(Permit<=0.)break;
            }
            Influence*=FMath::Lerp(Permit,1.,Lane);
        }
        double Allowed=1.;
        for(int32 I:Job.Guards){
            const auto& G=Guards[I];
            Allowed=FMath::Min(Allowed,Ease((Distance(P,G.A,G.B)-G.Half)/G.Feather));
        }
        for(int32 I:Job.Channels){
            const auto& R=S.Channels[I];
            if(P.X>R.North+850.||P.X<R.South-850.||
               P.Y<FMath::Min(R.LeftN,R.LeftS)-850.||P.Y>FMath::Max(R.RightN,R.RightS)+850.)continue;
            const double V=FMath::Clamp((R.North-P.X)/FMath::Max(.0001,R.North-R.South),0.,1.);
            const double L=FMath::Lerp(R.LeftN,R.LeftS,V),H=FMath::Lerp(R.RightN,R.RightS,V);
            if(P.X<=R.North&&P.X>=R.South&&P.Y>=L&&P.Y<=H)return Base;
            const FVector2D A(R.North,R.LeftN),B(R.North,R.RightN),C(R.South,R.RightS),D(R.South,R.LeftS);
            const double Shore=FMath::Min(FMath::Min(Distance(P,A,B),Distance(P,B,C)),
                                          FMath::Min(Distance(P,C,D),Distance(P,D,A)));
            Allowed=FMath::Min(Allowed,Ease((Shore-140.)/660.));
            if(Allowed<=0.)return Base;
        }
        // Corrections are local to this window; the exact source boundary
        // remains available when a neighbouring window is streamed in.
        Allowed=FMath::Min(Allowed,Ease((S.Extent-FMath::Max(FMath::Abs(P.X),FMath::Abs(P.Y)))/
                                          FMath::Max(1800.,S.Step*1.3)));
        // At the outside of the paved band prevent a rejected spike from
        // reappearing as an artificial ridge along the verge. Retain full
        // source weight in parcels, at channels and outside the earthworks.
        const double Soft=S.Guide.IsEmpty()?0.:(S.RoadObservation(P)-Base)*(1.-Influence);
        return Base+Allowed*Influence*(Bed+Soft);
    }
    double Border(FIntPoint K,double U,double V)const{
        // Euclidean distance to the nearest excluded cell. Using all eight
        // neighbours also pins corners shared only diagonally with a river.
        double D=1.;
        for(int32 Y=-1;Y<=1;++Y)for(int32 X=-1;X<=1;++X){
            if((!X&&!Y)||Index(K.X+X,K.Y+Y)!=INDEX_NONE)continue;
            const double DX=X<0?U:X>0?1.-U:0.,DY=Y<0?V:Y>0?1.-V:0.;
            D=FMath::Min(D,DX*DX+DY*DY);
        }
        return Ease(FMath::Sqrt(D)*S.Step/FMath::Min(770.,S.Step));
    }
    double Shaped(const FWork& Job,double U,double V,double Base,const FCell* Old)const{
        const FIntPoint K=Job.Key;
        const FVector2D P=S.World(K.X+U,K.Y+V);
        double H=FMath::Lerp(Base,Form(Job,P,Base),Border(K,U,V));
        for(int32 I:Job.Bridges){
            const auto& B=Bridges[I];
            const FVector2D D=B.B-B.A;const double Len=D.Size();if(Len<10.)continue;
            const double Along=FVector2D::DotProduct(P-B.A,D/Len);
            const double T=FMath::Clamp(Along/Len,0.,1.);
            const double Dist=(P-(B.A+D*T)).Size();
            const double Margin=B.bFlatRiver?950.:650.;
            if(Dist>=B.Half+Margin)continue;
            const double LatW=1.-Ease((Dist-B.Half)/Margin);
            const double OutAlong=Along<0.?-Along:(Along>Len?Along-Len:0.);
            const double EndFade=B.bFlatRiver?2800.:900.;
            const double EndW=OutAlong<=0.?1.:(1.-Ease(OutAlong/EndFade));
            // Keep carriageway terrain cleanly below the +6.8cm road asphalt through the abutment seam
            // (-18cm at OutAlong=0, blending smoothly to 0cm over 14m outside and -56cm inside the bridge)
            // so coarse diagonal terrain triangles never poke through asphalt at bridge transitions.
            const double InSpan=OutAlong>0.?0.:FMath::Min(Along,Len-Along);
            const double Offset=OutAlong>0.?(-18.*(1.-Ease(OutAlong/1400.))):(-18.-38.*Ease(InSpan/280.));
            const double Ceiling=FMath::Lerp(B.ZA,B.ZB,T)+Offset;
            if(H>Ceiling&&LatW*EndW>0.)H=FMath::Lerp(H,Ceiling,LatW*EndW);
        }
        if(In.Update!=INDEX_NONE){
            // The original page edge has full weight. Fade only at the
            // perimeter of the wider correction area.
            const double D=FMath::Min(FMath::Min(K.X+U-X0,X1+1.-K.X-U),FMath::Min(K.Y+V-Y0,Y1+1.-K.Y-V))*S.Step;
            const double Prior=Old?Old->At(U,V):Base;
            double Mix=Ease(D/FMath::Max(2700.,S.Step*1.8));
            for(const auto I:Job.Pads){
                const auto& Pad=In.CommittedSeats[I];
                Mix=FMath::Min(Mix,Ease((Distance(P,Pad.A,Pad.B)-Pad.Half)/Pad.Feather));
            }
            H=FMath::Lerp(Prior,H,Mix);
        }
        return H;
    }
    void Raster(FWork& Job)const{
        const FIntPoint K=Job.Key;
        const auto* Old=In.Previous.Find(K);
        FCell& Out=Job.Patch;Out.N=Job.Div;
        const int32 N=Out.N;
        Out.Z.SetNumUninitialized((N+1)*(N+1));
        for(int32 J=0;J<=N;++J)for(int32 I=0;I<=N;++I){
            const double U=double(I)/N,V=double(J)/N;
            const double Base=S.Height(S.World(K.X+U,K.Y+V));
            const double H=Shaped(Job,U,V,Base,Old);
            Out.Z[J*(N+1)+I]=float(H);
            Job.Peak=FMath::Max(Job.Peak,FMath::Abs(H-Base));
        }
    }
    bool NeedsFinerBed(const FWork& Job)const{
        // Model the centre and both wheel paths, not just terrain vertices.
        // Otherwise a narrow road diagonal to a large DEM cell can fall
        // entirely between samples and inherit the hillside's side slope.
        const auto K=Job.Key;
        const auto NW=S.World(K.X,K.Y);
        const auto* Prior=In.Previous.Find(K);
        const double CellSize=S.Step/Job.Div;
        if(CellSize<85.||Job.Runs.IsEmpty())return false;
        for(const int32 ID:Job.Runs){
            const auto& R=Alignment.Runs[ID];
            if(!Job.SteepRoadBed&&R.Severity<2.&&R.GradeChange<.003)continue;
            const FVector2D Right(-R.Dir.Y,R.Dir.X);
            const double Half=R.Road.Half*.91;
            for(const double Track:{0.,-Half,Half}){
                const auto A=R.Road.A+Right*Track;
                double From=0.,To=R.Length;
                auto Slab=[&](double P,double D,double Low,double High){
                    if(FMath::Abs(D)<1.e-8)return P>=Low&&P<=High;
                    const double T0=(Low-P)/D,T1=(High-P)/D;
                    From=FMath::Max(From,FMath::Min(T0,T1));
                    To=FMath::Min(To,FMath::Max(T0,T1));
                    return From<=To;
                };
                if(!Slab(A.X,R.Dir.X,NW.X-S.Step,NW.X)||!Slab(A.Y,R.Dir.Y,NW.Y,NW.Y+S.Step))continue;
                const int32 Count=FMath::Clamp(FMath::CeilToInt((To-From)/FMath::Max(145.,CellSize*.72)),1,12);
                for(int32 J=0;J<Count;++J){
                    const auto P=A+R.Dir*FMath::Lerp(From,To,(J+.5)/Count);
                    const double U=(P.Y-NW.Y)/S.Step,V=(NW.X-P.X)/S.Step;
                    const double Target=Shaped(Job,U,V,S.Height(P),Prior);
                    if(FMath::Abs(Target-Job.Patch.At(U,V))>4.5)return true;
                }
            }
        }
        return false;
    }
    void Adapt(){
        // Decide independently from the full-resolution samples, then make
        // both sides honour any significant bend of their shared border.
        ParallelFor(Jobs.Num(),[this](int32 I){
            auto& Work=Jobs[I];const auto K=Work.Key;
            Raster(Work);
                        // Existing parcel/water/bridge masks and edge stitching still
            // apply; this only samples the same design surface more finely.
            const int32 MaxDiv=!Work.Channels.IsEmpty()?4:(Work.SteepRoadBed?(S.Step>1000.?16:8):(S.Step>2060.?8:4));
            while(Work.Div<MaxDiv&&NeedsFinerBed(Work)){
                Work.Div*=2;
                Raster(Work);
            }
            Work.Required=Work.Patch.Partition(2.2);
            for(int32 Side=0;Side<4;++Side)Work.Edge[Side]=Work.Patch.BorderDivision(Side,1.5);
            if(In.Update!=INDEX_NONE&&(!Work.Pads.IsEmpty()||K.X==X0||K.X==X1||K.Y==Y0||K.Y==Y1))
                if(const auto* Prev=In.Previous.Find(K))Work.Required=FMath::Max(Work.Required,Prev->N);
        });
        for(auto& A:Jobs){
            for(int32 Axis=0;Axis<2;++Axis){
                const int32 Other=Index(A.Key.X+(Axis==0),A.Key.Y+(Axis==1));
                if(Other==INDEX_NONE)continue;
                auto& B=Jobs[Other];
                const int32 Join=FMath::Max(A.Edge[2*Axis+1],B.Edge[2*Axis]);
                A.Required=FMath::Max(A.Required,Join);B.Required=FMath::Max(B.Required,Join);
            }
        }
        ParallelFor(Jobs.Num(),[this](int32 I){
            auto& Work=Jobs[I];
            Work.Div=Work.Required;
            if(Work.Div>Work.Patch.N)Raster(Work);
            else Work.Patch.Downsample(Work.Div);
        });
    }
    void Stitch(){
        // Quantise shared edges to the coarser partition, never the whole
        // fine cell. Both sides then tessellate exactly the same 3D polyline.
        for(auto& A:Jobs)for(int32 Edge=0;Edge<2;++Edge){
            const int32 B=Index(A.Key.X+(Edge==0),A.Key.Y+(Edge==1));
            if(B==INDEX_NONE)continue;
            auto& P=A.Patch;auto& Q=Jobs[B].Patch;
            const int32 N=FMath::Max(P.N,Q.N);
            auto FromP=[&](int32 I)->float&{return P.Z[Edge==0?I*(P.N+1)+P.N:P.N*(P.N+1)+I];};
            auto FromQ=[&](int32 I)->float&{return Q.Z[Edge==0?I*(Q.N+1):I];};
            if(P.N==Q.N){
                for(int32 I=0;I<=N;++I)FromQ(I)=FromP(I);
            }else{
                const int32 Coarse=FMath::Min(P.N,Q.N);
                for(int32 I=0;I<=N;++I){
                    const int32 K=I*Coarse/N,Next=FMath::Min(K+1,Coarse);
                    const float T=float(I*Coarse-K*N)/N;
                    if(P.N<Q.N)FromQ(I)=FMath::Lerp(FromP(K),FromP(Next),T);
                    else FromP(I)=FMath::Lerp(FromQ(K),FromQ(Next),T);
                }
            }
        }
    }
    FResult Solve(){
        Build();
        Adapt();
        Stitch();
        ParallelFor(Jobs.Num(),[this](int32 I){
            auto& Patch=Jobs[I].Patch;
            Patch.FarN=Patch.Partition(10.0);
        });
        if(In.Update==INDEX_NONE){
            int32 Count=0,Refined=0;
            for(const auto& Job:Jobs)if(Job.SteepRoadBed){
                ++Count;
                Refined+=Job.Patch.N>(S.Step>2060.?8:4)?1:0;
            }
            UE_LOG(LogTemp,Display,TEXT("NightRelay road cross-section | steep bed cells %d | refined beyond old limit %d"),Count,Refined);
        }
        FResult Output;Output.Cells.Reserve(Jobs.Num());Output.Bridges=Bridges;
        for(auto& Job:Jobs){
            if(In.Update!=INDEX_NONE){
                // Compare on the finer lattice. A previous fine patch cannot
                // be discarded merely because a few coarse corners coincide.
                const auto K=Job.Key;const auto* Prior=In.Previous.Find(K);
                const int32 N=Prior?FMath::Max(Prior->N,Job.Div):Job.Div;
                bool Different=false;
                for(int32 Y=0;Y<=N&&!Different;++Y)for(int32 X=0;X<=N;++X){
                    const double U=double(X)/N,V=double(Y)/N;
                    const double A=Prior?Prior->At(U,V):S.Height(S.World(K.X+U,K.Y+V));
                    if(FMath::Abs(A-Job.Patch.At(U,V))>0.8){Different=true;break;}
                }
                if(!Different)continue;
                Output.Changed.Add(K);
            }
            // Never discard a shared edge that was changed by its neighbour.
            if(Job.Peak<=.00001&&In.Update==INDEX_NONE){
                const auto K=Job.Key;const int32 N=Job.Patch.N;
                bool Unchanged=true;
                for(int32 J=0;J<=N&&Unchanged;++J)for(int32 I=0;I<=N;++I){
                    if(I&&J&&I!=N&&J!=N)continue;
                    if(Job.Patch.Z[J*(N+1)+I]!=float(S.Height(S.World(K.X+double(I)/N,K.Y+double(J)/N)))){
                        Unchanged=false;break;
                    }
                }
                if(Unchanged)continue;
            }
            Output.Peak=FMath::Max(Job.Peak,Output.Peak);
            Output.Owners.Add(S.Owner(Job.Key));
            Output.Cells.Add(Job.Key,MoveTemp(Job.Patch));
        }
        return Output;
    }
};
} // namespace NRFormation
