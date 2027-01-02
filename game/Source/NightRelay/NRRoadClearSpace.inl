// Subtract the space occupied by a road only where a wall actually crosses
// it. Work on render triangles before they become the collision section.
namespace NRPassage {
using V=FVector;
using V2=FVector2D;
using FCut=NRRoadTrench::Cut;
using FStrip=NRDriveSpace::FStrip;
inline bool Volume(const FStrip& S,FCut& Box,double Floor,double Head,double Margin){
    const auto R=S.Right();
    const auto A=S.A-S.Dir*2.,B=S.B+S.Dir*2.;
    const auto L0=R*FMath::Max(1.,S.H0-Margin),L1=R*FMath::Max(1.,S.H1-Margin);
    int32 I=0;
    for(auto P:{A-L0,B-L1,B+L1,A+L0})Box.p[I++]={P.X,P.Y,0.};
    if(!Box.prepare())return false;
    const auto G=S.Dir*((S.Z1-S.Z0)/S.Length);
    const double Bias=S.Z0-(G|S.A);
    Box.limits={{-G.X,-G.Y,1.,-Bias-Floor},{G.X,G.Y,-1.,Bias+Head}};
    return true;
}
inline void Trim(FNRMeshData& M,const NRDriveSpace::FNetwork& Roads,int32 First=0,bool Lining=false){
    if(Roads.Strips.IsEmpty()||First>=M.I.Num()||M.V.Num()!=M.UV.Num()||M.V.Num()!=M.N.Num()||
       M.V.Num()!=M.C.Num()||M.V.Num()!=M.T.Num())return;
    const bool Extra=M.Aux.Num()==M.V.Num();
    TArray<int32> Result;Result.Reserve(M.I.Num());
    if(First>0)Result.Append(M.I.GetData(),First);
    TArray<int32,TInlineAllocator<24>> Found;
    std::vector<NRTunnel::Poly> Faces,Next;
    for(int32 I=First;I+2<M.I.Num();I+=3){
        const int32 A=M.I[I],B=M.I[I+1],C=M.I[I+2];
        const V P=M.V[A],Q=M.V[B],R=M.V[C];
        const auto Low=P.ComponentMin(Q).ComponentMin(R),High=P.ComponentMax(Q).ComponentMax(R);
        const auto Start=Roads.Cell(V2(Low)),End=Roads.Cell(V2(High));
        const auto Normal=V::CrossProduct(Q-P,R-P).GetSafeNormal();
        const bool Wall=FMath::Abs(Normal.Z)<.78;
        if((!Wall&&!Lining&&FMath::Abs(Normal.Z)>.97)||(End.X-Start.X+1)*(End.Y-Start.Y+1)>240){
            Result.Append({A,B,C});continue;
        }
        bool Changed=false;Found.Reset();Faces.clear();
        const double Size=FMath::Max(High.X-Low.X,High.Y-Low.Y);
        for(int32 X=Start.X;X<=End.X;++X)for(int32 Y=Start.Y;Y<=End.Y;++Y){
            const auto* List=Roads.Bins.Find(FIntPoint(X,Y));if(!List)continue;
            for(const int32 Id:*List){
                const auto& S=Roads.Strips[Id];
                const double Head=S.Has(NRDriveSpace::Embedded)?565.:447.;
                const double Floor=Wall?-2.:53.;
                if(High.Z<=FMath::Min(S.Z0,S.Z1)+Floor||Low.Z>=FMath::Max(S.Z0,S.Z1)+Head)continue;
                if(Wall&&!Lining&&FMath::Abs(V2(Normal)|S.Dir)<.19)continue;
                const double Margin=Lining?-.8:13.;
                const auto Run0=S.Run(V2(P)),Run1=S.Run(V2(Q)),Run2=S.Run(V2(R));
                if(FMath::Min3(Run0,Run1,Run2)>S.Length+2.||FMath::Max3(Run0,Run1,Run2)<-2.)continue;
                const V2 Right=S.Right();
                const double D0=(V2(P)-S.A)|Right,D1=(V2(Q)-S.A)|Right,D2=(V2(R)-S.A)|Right;
                const double W=FMath::Max(S.H0,S.H1)-Margin;
                if(FMath::Min3(D0,D1,D2)>W||FMath::Max3(D0,D1,D2)<-W)continue;
                if(Size>670.||X!=End.X||Y!=End.Y||!Found.IsEmpty()){
                    if(Found.Contains(Id))continue;
                    Found.Add(Id);
                }
                FCut Cut;
                if(!Volume(S,Cut,Floor,Head,Margin))continue;
                if(!Changed){
                    Faces.push_back({{P.X,P.Y,P.Z,0.,0.},{Q.X,Q.Y,Q.Z,1.,0.},{R.X,R.Y,R.Z,0.,1.}});
                    Changed=true;
                }
                Next.clear();
                for(const auto& Loop:Faces)Cut.subtract(Loop,Next,true);
                Faces.swap(Next);
                if(Faces.empty())break;
            }
        }
        if(!Changed){Result.Append({A,B,C});continue;}
        if(Faces.size()==1&&Faces[0].size()==3&&Faces[0][0].u==0.&&Faces[0][0].v==0.&&
           Faces[0][1].u==1.&&Faces[0][2].v==1.){Result.Append({A,B,C});continue;}
        for(const auto& Face:Faces){
            if(Face.size()<3)continue;
            const int32 Base=M.V.Num();
            for(const auto& Point:Face){
                const double U=Point.u,W=Point.v;
                auto Mix=[&](const auto& Values){return Values[A]+(Values[B]-Values[A])*U+(Values[C]-Values[A])*W;};
                const auto N=Mix(M.N).GetSafeNormal();const auto UV=Mix(M.UV);
                const auto Tint=M.C[A]+(M.C[B]-M.C[A])*float(U)+(M.C[C]-M.C[A])*float(W);
                const auto Tangent=M.T[A];
                if(Extra){const V2 Aux=Mix(M.Aux);M.Aux.Add(Aux);}
                M.Vertex({Point.x,Point.y,Point.z},N,UV,Tint,Tangent.TangentX);
                M.T.Last().bFlipTangentY=Tangent.bFlipTangentY;
            }
            for(int32 J=Base+2;J<M.V.Num();++J)
                if(V::CrossProduct(M.V[J-1]-M.V[Base],M.V[J]-M.V[Base]).SizeSquared()>.002)Result.Append({Base,J-1,J});
        }
    }
    M.I=MoveTemp(Result);
}
}
