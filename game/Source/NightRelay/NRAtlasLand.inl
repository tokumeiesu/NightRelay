// Paint after the low-resolution overview and before native aerial imagery.
// Coordinates stay tile-local until they are transformed into viewport pixels.
// This keeps coastlines and courtyards sharp at a 16x overzoom.
auto DrawLand=[&](){
    if(Zoom<6.45||S.Geography.Pages.IsEmpty())return;
    const int32 TargetLevel=NRAtlas::GeographyLevel(AtlasZ(Zoom));
    const NRAtlas::FView Basis(ViewLat,ViewLon,FMath::Sqrt(FMath::Square(W*.51)+FMath::Square(H*.53))/R);
    const bool Panning=bDragging||bPinch||FMath::Abs(Zoom-DesiredZoom)>.06;
    const int32 Maximum=Panning?15000:S.ConserveMemory?24576:52000;
    struct FLandPage{const NRAtlas::FGeoPage* Asset;double Distance;};
    TArray<FLandPage,TInlineAllocator<36>> Pages;
    int32 BestLevel=-1;
    for(const auto& Pair:S.Geography.Pages){
        const auto& Page=Pair.Value;
        if(!Page.Valid||!Page.LandReady||Page.Zoom<8||FMath::Abs(Page.Zoom-TargetLevel)>2)continue;
        const double D=1.-Basis.Project(Page.Center).Z;
        const double Halo=182./double(1<<Page.Zoom);
        const double X=FMath::Abs(Page.Center.Y-ViewLon);
        if(FMath::Abs(Page.Center.X-ViewLat)>Basis.LatRange+Halo||FMath::Min(X,360.-X)>Basis.LonRange+Halo)continue;
        if(FMath::Abs(Page.Zoom-TargetLevel)<FMath::Abs(BestLevel-TargetLevel))BestLevel=Page.Zoom;
        Pages.Add({&Page,D});
    }
    if(Pages.IsEmpty())return;
    Pages.Sort([](const FLandPage& A,const FLandPage& B){return A.Distance<B.Distance;});
    // sRGB swatches for the same teal and slate scale as the road overlay.
    static const FColor Swatches[]={
        {65,85,92},{99,112,122},{114,120,132},{132,147,112},
        {53,96,78},{86,138,110},{134,129,132},{173,162,136},
        {188,204,214},{71,123,132},{89,117,105},{121,133,141},
        {43,114,151},{174,188,199}
    };
    FLinearColor Ink[14];
    for(int32 K=0;K<14;++K){
        Ink[K]=FLinearColor::FromSRGBColor(Swatches[K]);
        Ink[K].A=K==12?.90f:K==13?.78f:K==0?.42f:.60f;
    }
    const FCanvasTileItem Solid(FVector2D::ZeroVector,FVector2D(1.,1.),FLinearColor::White);
    Tris.Reset();
    auto Flush=[&](){
        if(!Tris.IsEmpty()){
            FCanvasTriangleItem Batch(Tris,Solid.Texture);
            Batch.BlendMode=SE_BLEND_Translucent;
            Canvas->DrawItem(Batch);
            Tris.Reset();
        }
    };
    int32 Used=0;
    auto Emit=[&](FVector2D A,FVector2D B,FVector2D C,FLinearColor Tint){
        auto& Entry=Tris.AddDefaulted_GetRef();
        Entry.V0_Pos=A;Entry.V1_Pos=B;Entry.V2_Pos=C;
        Entry.V0_UV=Entry.V1_UV=Entry.V2_UV=FVector2D::ZeroVector;
        Entry.V0_Color=Entry.V1_Color=Entry.V2_Color=Tint;
        if(Tris.Num()>=4096)Flush();
    };
    for(const auto& Candidate:Pages){
        const auto& Page=*Candidate.Asset;
        if(Page.Zoom!=BestLevel||Page.Areas.IsEmpty())continue;
        FVector2D Corners[4];
        FVector2D Lo(DBL_MAX,DBL_MAX),Hi(-DBL_MAX,-DBL_MAX);
        bool Facing=true;
        for(int32 I=0;I<4;++I){
            const auto V=Basis.Project(Page.Corners[I]);Facing&=V.Z>0.;
            auto& P=Corners[I];P={CX+R*V.X,CY-R*V.Y};
            Lo.X=FMath::Min(Lo.X,P.X);Lo.Y=FMath::Min(Lo.Y,P.Y);
            Hi.X=FMath::Max(Hi.X,P.X);Hi.Y=FMath::Max(Hi.Y,P.Y);
        }
        if(!Facing||Lo.X>=W||Lo.Y>=H||Hi.X<=0.||Hi.Y<=0.)continue;
        auto Project=[&](uint16 U,uint16 V){
            const double X=double(U)/16384.,Y=double(V)/16384.;
            const FVector2D A=Corners[0]+(Corners[1]-Corners[0])*X;
            return A+(Corners[2]+(Corners[3]-Corners[2])*X-A)*Y;
        };
        const double Scale=FMath::Abs((Hi.X-Lo.X)*(Hi.Y-Lo.Y))/(16384.*16384.);
        const double Threshold=(Panning?1.75:.15)/FMath::Max(1.e-12,Scale);
        S.Geography.LandVisible=true;
        Emit(Corners[0],Corners[1],Corners[3],Ink[0]);
        Emit(Corners[0],Corners[3],Corners[2],Ink[0]);
        for(const auto& Band:Page.Areas){
            if(Band.Paint==13&&(Zoom<11.3||Used>=Maximum))continue;
            const double Area=(Band.Bottom-Band.Top)*double(Band.Right0-Band.Left0+Band.Right1-Band.Left1);
            if(Band.Paint==13&&Area<Threshold)continue;
            const auto P=Project(Band.Left0,Band.Top),Q=Project(Band.Right0,Band.Top);
            const auto U=Project(Band.Left1,Band.Bottom),V=Project(Band.Right1,Band.Bottom);
            if(FMath::Min(P.X,U.X)>W||FMath::Max(Q.X,V.X)<0.||FMath::Min(P.Y,Q.Y)>H||FMath::Max(U.Y,V.Y)<0.)continue;
            if(Band.Left0!=Band.Right0)Emit(P,Q,V,Ink[Band.Paint]);
            if(Band.Left1!=Band.Right1)Emit(P,V,U,Ink[Band.Paint]);
            ++Used;
        }
    }
    Flush();
};
