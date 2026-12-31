// Included inside NRRetail. The visible layer and collision layer are
// children of the moving mesh. No invisible, door-wide blocker remains.
inline void MovingChannel(UProceduralMeshComponent* PaneRoot,FVector Center,FVector Extent,TWeakObjectPtr<UBoxComponent>& Stored){
    auto* C=NRPanel::Block(PaneRoot,Center,Extent);
    C->SetCollisionResponseToChannel(ECC_Camera,ECR_Block);
    C->CanCharacterStepUpOn=ECB_No;Stored=C;
    for(int32 K=0;K<PaneRoot->GetNumSections();K++)NRImpact::Register(PaneRoot,NRImpact::EPart::Door,K);
    NRImpact::Register(C,NRImpact::EPart::Door);
}
inline USceneComponent* HandlePair(AActor* A,USceneComponent* Parent,FVector P,double Handed){
    const auto Brass=Finish::Metal(RGB(0xd1b382)),Deep=Finish::Metal(RGB(0x323940));
    NRCoach::FBody Model;
    for(double S:{1.,-1.}){
        Model.Part(S*3.1,0.,-6.,1.6,4.5,12.,Deep);
        Model.Part(S*6.,0.,-1.7,6.5,3.,3.4,Brass);
        Model.Part(S*9.,3.2*Handed,-1.1,2.,11.,2.2,Brass);
        Model.Part(S*8.,8.4*Handed,-1.2,3.8,1.7,2.4,Brass);
    }
    auto* L=Finish::Publish(Model,A);
    L->AttachToComponent(Parent,FAttachmentTransformRules::KeepRelativeTransform);L->SetRelativeLocation(P);
    NRImpact::Register(L,NRImpact::EPart::Door,0);
    return L;
}
inline void FitLeaf(FShop& Shop,int32 I,NRCoach::FBody& Body,double Head){
    auto* A=Shop.Actor.Get();if(!A)return;
    auto* L=Finish::Publish(Body,A);L->SetRelativeLocation(LeafCenter(Shop,I,0.));
    Shop.Leaves[I]=L;
    MovingChannel(L,{0.,0.,Head*.5},{3.1,Shop.Door*.25-.7,Head*.5},Shop.LeafBlock[I]);
    const double S=I?1.:-1.;
    Shop.Handles[I]=HandlePair(A,L,{0.,-S*(Shop.Door*.25-9.),102.},S);
}
inline FCasement& FitWindow(FShop& Shop,AActor* A,NRCoach::FBody& Trim,FVector Sill,double Width,double Height,
                            double HandHeight,bool Bronze,bool Slider){
    auto& W=Shop.Windows.AddDefaulted_GetRef();
    W.Owner=A;
    const auto Metal=Finish::Metal(RGB(Bronze?0x7b6253:0x385162)),Seal=Finish::Metal(RGB(0x172632));
    const auto Edge=Finish::Metal(RGB(Bronze?0xb9a48b:0xb6c6cf));
    const double X=Sill.X,Y=Sill.Y,Z=Sill.Z;
    for(double S:{-1.,1.}){
        Trim.Part(X,Y+S*(Width*.5-1.9),Z,17.,4.,Height,Metal);
        Trim.Part(X+8.9,Y+S*(Width*.5-2.3),Z+2.,1.7,1.8,Height-4.,Edge);
    }
    Trim.Part(X+1.2,Y,Z,20.,Width,4.1,Edge);Trim.Part(X,Y,Z+Height-4.,17.,Width,4.1,Metal);
    Trim.Part(X+9.8,Y,Z-1.7,6.,Width+5.2,3.3,Metal);
    W.Width=Slider?(Width-7.)*.5:Width-8.;W.Height=Height-8.;
    W.HandZ=FMath::Clamp(HandHeight-4.,10.,W.Height-9.);
    W.Swing=!Slider;W.Bottom={X+(Slider?4.2:0.),Y+(Slider?W.Width*.5:0.),Z+4.};
    if(Slider){
        const double Other=Y-W.Width*.5;
        Pane(Trim,X-3.,Other,Z+4.,W.Width-1.,Z+Height-4.);
        Trim.Part(X-3.,Y,Z+4.,5.,3.8,W.Height,Seal);
        Collider(A,{X-3.,Other,Z+Height*.5},{2.1,W.Width*.5,W.Height*.5});
    }
    NRCoach::FBody Sash;Pane(Sash,0.,0.,2.5,W.Width-4.,W.Height-2.5);
    for(double S:{-1.,1.}){
        Sash.Part(0.,S*(W.Width*.5-1.7),0.,5.,3.4,W.Height,Metal);
        Sash.Part(0.,0.,S<0.?0.:W.Height-3.1,5.,W.Width,3.1,Metal);
    }
    Sash.Part(1.,W.Width*.5-7.5,W.HandZ-7.,3.,12.,14.,Seal);
    auto* L=Finish::Publish(Sash,A);L->SetRelativeLocation(W.Bottom);W.Sash=L;
    W.Lever=HandlePair(A,L,{0.,W.Width*.5-10.,W.HandZ},-1.);
    MovingChannel(L,{0.,0.,W.Height*.5},{2.6,W.Width*.5-.35,W.Height*.5-.3},W.Blocker);
    if(W.Swing)for(double Z0:{9.,W.Height-17.})Trim.Part(X+2.,Y-Width*.5+4.,Z+Z0,5.,5.,9.,Edge);
    return W;
}
