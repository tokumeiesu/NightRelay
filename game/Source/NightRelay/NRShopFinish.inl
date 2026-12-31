// Material codes are packed into the unused vertex alpha. The glass stays in a
// separate translucent section. Changing the near displays never recooks a wall.
namespace NRRetail {
namespace Finish {
inline FLinearColor Mark(FLinearColor C,float Which){C.A=Which;return C;}
inline FLinearColor Metal(FLinearColor C){return Mark(C,.14f);}
inline FLinearColor Wood(FLinearColor C){return Mark(C,.28f);}
inline FLinearColor Ceramic(FLinearColor C){return Mark(C,.42f);}
inline FLinearColor Panel(FLinearColor C){return Mark(C,.56f);}
inline FLinearColor Lamp(FLinearColor C){return Mark(C,.70f);}
inline FLinearColor Cloth(FLinearColor C){return Mark(C,.84f);}
inline UProceduralMeshComponent* Publish(NRCoach::FBody& Model,AActor* Owner){
    auto& Opaque=Model.Body;
    for(int32 I=0;I<Opaque.V.Num();++I){
        const FVector& P=Opaque.V[I];const auto N=Opaque.N[I].GetAbs();
        Opaque.UV[I]=N.Z>.65?FVector2D(P.X,P.Y):N.X>N.Y?FVector2D(P.Y,P.Z):FVector2D(P.X,P.Z);
    }
    auto* Mesh=Model.Publish(Owner);
    if(auto* Base=NamedMaterial(TEXT("M_NRShopSurface")))Mesh->SetMaterial(0,Base);
    if(Mesh->GetNumSections()>1){
        if(auto* Clear=NamedMaterial(TEXT("M_NRWindowGlass")))Mesh->SetMaterial(1,Clear);
    }
    if(!Owner->ActorHasTag(TEXT("NRPlacing"))){
        NRImpact::Register(Mesh,NRImpact::EPart::Interior,0);
        if(Mesh->GetNumSections()>1)NRImpact::Register(Mesh,NRImpact::EPart::Glass,1);
    }
    return Mesh;
}
// Vertical lathe with optional flared sides. Used only in close-up batches.
inline void Turn(NRCoach::FBody& B,FVector P,double Lower,double Upper,double H,FLinearColor C,int32 Count=8){
    const FVector Top=P+FVector(0.,0.,H);
    auto Spoke=[&](int32 K){
        const double Angle=2.*UE_DOUBLE_PI*K/Count;
        return FVector(std::cos(Angle),std::sin(Angle),0.);
    };
    auto A=Spoke(0);
    for(int32 I=0;I<Count;++I){
        const FVector D=Spoke(I+1);
        B.Face(P+A*Lower,P+D*Lower,Top+D*Upper,Top+A*Upper,C);
        B.Face(Top,Top+A*Upper,Top+D*Upper,Top+D*Upper,C);
        A=D;
    }
}
}
}
