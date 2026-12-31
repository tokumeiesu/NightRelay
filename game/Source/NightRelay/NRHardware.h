#pragma once
#include "CoreMinimal.h"
#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "GameFramework/Actor.h"

// Original reusable hard-surface parts. Units are centimetres. A section
// contains one draw stream, with the finish encoded independently of colour.
namespace NRHardware {
using P=FVector;
using C=FLinearColor;
inline C Matte(C V){V.A=.04f;return V;}
inline C Hide(C V){V.A=.22f;return V;}
inline C Alloy(C V){V.A=.43f;return V;}
inline C Paint(C V){V.A=.64f;return V;}
inline C Glaze(C V){V.A=.82f;return V;}
inline C Lit(C V){V.A=1.f;return V;}
inline C Shade(C V,float Factor){const float A=V.A;V*=Factor;V.A=A;return V;}
inline UMaterialInterface* Finish(){
    auto* M=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/NightRelayGenerated/M_NRFinish.M_NRFinish"),nullptr,LOAD_NoWarn);
    if(!M)M=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/NightRelayGenerated/M_Surface.M_Surface"),nullptr,LOAD_NoWarn);
    return M;
}
struct FParts {
    TArray<FVector> V,N;
    TArray<FVector2D> UV;
    TArray<FLinearColor> Tint;
    TArray<FProcMeshTangent> T;
    TArray<int32> I;
    void Vertex(P At,P Normal,P Right,FVector2D Tex,C Colour){
        V.Add(At);N.Add(Normal);UV.Add(Tex);Tint.Add(Colour);T.Emplace(Right,false);
    }
    void Quad(P A,P B,P D,P E,C Colour,double UScale=.01,double VScale=.01){
        const P X=B-A,Y=E-A,Z=P::CrossProduct(X,Y).GetSafeNormal(),Tangent=X.GetSafeNormal();
        if(Z.IsNearlyZero())return;
        const int32 K=V.Num();const double U=X.Size()*UScale,W=Y.Size()*VScale;
        Vertex(A,Z,Tangent,{0,0},Colour);Vertex(B,Z,Tangent,{U,0},Colour);
        Vertex(D,Z,Tangent,{U,W},Colour);Vertex(E,Z,Tangent,{0,W},Colour);
        I.Append({K,K+2,K+1,K,K+3,K+2});
    }
    void Prism(P Center,P X,P Y,P Z,C Colour){
        auto Face=[&](P D,P A,P B){Quad(Center+D-A-B,Center+D+A-B,Center+D+A+B,Center+D-A+B,Colour);};
        Face(X,Y,Z);Face(-X,-Y,Z);Face(Y,Z,X);Face(-Y,-Z,X);Face(Z,X,Y);Face(-Z,-X,Y);
    }
    void Box(P Center,P Size,C Colour,FRotator R=FRotator::ZeroRotator){
        const auto Q=R.Quaternion();
        Prism(Center,Q.GetAxisX()*Size.X*.5,Q.GetAxisY()*Size.Y*.5,Q.GetAxisZ()*Size.Z*.5,Colour);
    }
    void Beam(P A,P B,double Width,double Depth,C Colour){
        const auto D=B-A;
        if(D.IsNearlyZero())return;
        const auto Q=D.Rotation().Quaternion();
        Prism((A+B)*.5,D*.5,Q.GetAxisY()*Width*.5,Q.GetAxisZ()*Depth*.5,Colour);
    }
    void Tube(P A,P B,double R,C Colour,int32 Sides=12,double End=-1.,bool Caps=true){
        P U,W;const auto Axis=(B-A).GetSafeNormal();if(Axis.IsNearlyZero())return;
        Axis.FindBestAxisVectors(U,W);W=P::CrossProduct(Axis,U);
        if(End<0)End=R;
        const double L=P::Dist(A,B);
        const int32 K=V.Num();
        for(int H=0;H<=Sides;H++){
            const double T0=UE_DOUBLE_PI*2.*H/Sides;const P Ns=U*FMath::Cos(T0)+W*FMath::Sin(T0);
            const P Right=P::CrossProduct(Axis,Ns);
            const auto FaceNormal=(Ns+Axis*((R-End)/L)).GetSafeNormal();
            Vertex(A+Ns*R,FaceNormal,Right,{R*T0*.01,0},Colour);
            Vertex(B+Ns*End,FaceNormal,Right,{R*T0*.01,L*.01},Colour);
            if(H){const int J=K+2*H;I.Append({J-2,J-1,J,J,J-1,J+1});}
        }
        if(!Caps)return;
        for(int D=0;D<2;D++){
            const int J=V.Num();const P Nm=D?Axis:-Axis;
            const P Mid=D?B:A;
            for(int H=0;H<Sides;H++){
                const double T0=2.*UE_DOUBLE_PI*H/Sides;
                Vertex(Mid+(U*FMath::Cos(T0)+W*FMath::Sin(T0))*(D?End:R),Nm,U,
                    {FMath::Cos(T0)*R*.01,FMath::Sin(T0)*R*.01},Colour);
            }
            for(int H=2;H<Sides;H++){
                if(D)I.Append({J,J+H,J+H-1});else I.Append({J,J+H-1,J+H});
            }
        }
    }
    void Torus(P Center,P Axis,double Radius,double Thickness,C Colour,int32 Segments=36,int32 Sides=8){
        P U,W;Axis.Normalize();Axis.FindBestAxisVectors(U,W);W=P::CrossProduct(Axis,U);
        const int K=V.Num();
        for(int H=0;H<=Segments;H++){
            const double A=2.*UE_DOUBLE_PI*H/Segments;
            const auto R=U*FMath::Cos(A)+W*FMath::Sin(A);
            const auto X=P::CrossProduct(Axis,R);
            for(int S=0;S<=Sides;S++){
                const double B=2.*UE_DOUBLE_PI*S/Sides;
                const auto Y=R*FMath::Cos(B)+Axis*FMath::Sin(B);
                Vertex(Center+R*Radius+Y*Thickness,Y,X,{A*Radius*.01,B*Thickness*.01},Colour);
                if(H&&S){
                    const int J=K+H*(Sides+1)+S,L=J-Sides-2;
                    I.Append({L,J,J-1,L,L+1,J});
                }
            }
        }
    }
    void Cushion(P Center,P Size,double Trim,C Colour,FRotator R=FRotator::ZeroRotator){
        const P Half=Size*.5;const double K=FMath::Min(Trim,Half.GetMin()*.95);
        const auto Q=R.Quaternion();
        auto Pt=[&](int Edge,int Layer){
            const double Sx=(Edge<2||Edge>=6)?1.:-1.,Sy=Edge<4?1.:-1.;
            const bool Cut=Edge%4==1||Edge%4==2;
            const double Bevel=Layer==0||Layer==3?K*.56:0.;
            return Center+Q.RotateVector(P(Sx*(Half.X-(Cut?K:Bevel)),Sy*(Half.Y-(Cut?Bevel:K)),
                (Layer<=1?-1.:1.)*(Half.Z-((Layer==1||Layer==2)?K*.61:0.))));
        };
        for(int K0=0;K0<8;K0++){
            const int Next=(K0+1)%8;
            for(int J=0;J<3;J++)Quad(Pt(K0,J),Pt(Next,J),Pt(Next,J+1),Pt(K0,J+1),Colour);
            for(int J:{0,3}){
                const P Pivot=Center+Q.GetAxisZ()*(J==0?-Half.Z:Half.Z);
                const auto A=Pt(K0,J),B=Pt(Next,J);
                if(J)Quad(Pivot,A,A,B,Colour);else Quad(Pivot,B,B,A,Colour);
            }
        }
    }
    void Digits(P At,int32 Number,float H,int Count,C Colour){
        static constexpr uint8 Code[]={0x3f,0x06,0x5b,0x4f,0x66,0x6d,0x7d,0x07,0x7f,0x6f};
        for(int Q=0;Q<Count;Q++){
            P Pos=At+P(0,((Count-1)*.5-Q)*H*.73,0);
            const uint8 Digit=Code[FMath::Abs(Number%10)];Number/=10;
            for(int S=0;S<7;S++){
                if(!(Digit&(1<<S)))continue;
                const bool Flat=S==0||S==3||S==6;
                const double X=Flat?0.:(S==1||S==2?.265:-.265);
                const double Y=Flat?(S==6?0.:S==0?.5:-.5):((S==1||S==5)?.25:-.25);
                Box(Pos+P(0,H*X,H*Y),P(.065,H*(Flat?.47:.087),H*(Flat?.082:.417)),Colour);
            }
        }
    }
    void Set(UProceduralMeshComponent* Mesh,int Slot=0,bool Collision=false)const{
        if(!Mesh)return;
        if(I.IsEmpty()){Mesh->ClearMeshSection(Slot);return;}
        auto* Current=Mesh->GetProcMeshSection(Slot);
        bool Match=Current&&!Collision&&Current->ProcVertexBuffer.Num()==V.Num()&&Current->ProcIndexBuffer.Num()==I.Num();
        if(Match)for(int K=0;K<I.Num();K++)if(Current->ProcIndexBuffer[K]!=uint32(I[K])){Match=false;break;}
        if(Match)Mesh->UpdateMeshSection_LinearColor(Slot,V,N,UV,Tint,T,false);
        else Mesh->CreateMeshSection_LinearColor(Slot,V,I,N,UV,Tint,T,Collision,false);
    }
    UProceduralMeshComponent* Attach(AActor* Host,USceneComponent* Parent,UMaterialInterface* Material=nullptr,bool Shadows=true)const{
        if(!Host||!Parent)return nullptr;
        auto* M=NewObject<UProceduralMeshComponent>(Host);Host->AddInstanceComponent(M);M->SetupAttachment(Parent);
        M->SetCollisionEnabled(ECollisionEnabled::NoCollision);M->SetCastShadow(Shadows);
        M->SetGenerateOverlapEvents(false);M->SetCanEverAffectNavigation(false);
        M->RegisterComponent();M->SetMaterial(0,Material?Material:Finish());Set(M);
        return M;
    }
};
}
