// Overlay the georeferenced network before route guidance. Pages and the
// radar share the globe's double-precision basis even across the date line.
{
    auto& FeatureCache=Stream.Geography;FeatureCache.Visible=FeatureCache.LandVisible;
    const int32 WantedGeo=NRAtlas::GeographyLevel(AtlasZ(Zoom));
    const int32 DesiredGeo=NRAtlas::GeographyLevel(AtlasZ(DesiredZoom));
    const double GeoScale=FMath::Max(.01,double(atlas.s));
    struct FVisibleGeo {const NRAtlas::FGeoPage* Tile;double D;};
    TArray<FVisibleGeo,TInlineAllocator<32>> InFrame;
    int32 NearestGeo=99;
    for(const auto& Pair:FeatureCache.Pages){
        const auto& Tile=Pair.Value;
        if(!Tile.Valid||FMath::Abs(Tile.Zoom-WantedGeo)>2)continue;
        const double Halo=181./double(1<<Tile.Zoom);
        const double X=FMath::Abs(Tile.Center.Y-Frame.Lon);
        if(FMath::Abs(Tile.Center.X-Frame.Lat)>Frame.LatRange+Halo||FMath::Min(X,360.-X)>Frame.LonRange+Halo)continue;
        const auto V=Frame.Project(Tile.Center);
        InFrame.Add({&Tile,1.-V.Z});
        if(FMath::Abs(Tile.Zoom-WantedGeo)<FMath::Abs(NearestGeo-WantedGeo)||
            (Tile.Zoom==DesiredGeo&&FMath::Abs(Tile.Zoom-WantedGeo)==FMath::Abs(NearestGeo-WantedGeo)))NearestGeo=Tile.Zoom;
    }
    InFrame.Sort([](const FVisibleGeo& A,const FVisibleGeo& B){
        return A.D!=B.D?A.D<B.D:A.Tile->Key<B.Tile->Key;
    });
    struct FProjectedStroke {FVector2D A,B;int32 Kind,RGB;};
    struct FGeoCaption {FVector2D At,Geo;FString Value;int32 Kind;double Priority;};
    TArray<FProjectedStroke> Overlays[4];
    TArray<FGeoCaption> Captions;
    int32 LineCount=0;
    const int32 MaxLines=Moving?2150:5400,MaxNames=Moving?250:750;
    auto Caption=[&](const FVector& Projected,FVector2D Geo,const FString& Name,int32 Kind,double Rank){
        if(!bGlobeLabels||Projected.Z<=0.||Name.IsEmpty()||Captions.Num()>=MaxNames)return;
        if((Kind==5&&!bGlobeTransit)||(Kind==6&&!bGlobeRoads))return;
        if((Kind==0&&Zoom>8.)||(Kind==1&&(Zoom<1.3||Zoom>10.2))||
           (Kind==2&&Zoom<2.2)||(Kind==3&&Zoom<5.)||(Kind==4&&Zoom<8.8)||
           (Kind==5&&Zoom<7.)||(Kind==6&&Zoom<5.7)||(Kind==7&&Zoom<8.))return;
        const double X=(CX+R*Projected.X)/GeoScale,Y=(CY-R*Projected.Y)/GeoScale;
        if(X<12.||Y<91.||X>atlas.w-12.||Y>atlas.h-144.)return;
        const double Proximity=FMath::Square(X/atlas.w-.5)+FMath::Square(Y/atlas.h-.48);
        constexpr double Weight[]={0.,7.,9.,13.,20.,12.,11.,25.};
        Captions.Add({{X,Y},Geo,Name,Kind,Weight[Kind]+FMath::Min(18.,Rank*(Kind<5?.24:.029))+Proximity*42.});
    };
    if(bGlobeLabels&&bGlobeRoads&&Zoom>=10.5){
        // Local route numbers remain visible without a network connection.
        TSet<FString> SeenLocal;
        for(int32 I=0;I+1<Stream.RoadUnit.Num()&&GlobeRoadCache.IsValidIndex(I/2);I+=2){
            const auto& Stroke=GlobeRoadCache[I/2];
            if(Stroke.Reference.IsEmpty()||SeenLocal.Contains(Stroke.Reference))continue;
            const auto V=Frame.Project((Stream.RoadUnit[I]+Stream.RoadUnit[I+1]).GetSafeNormal());
            const int32 Before=Captions.Num();
            Caption(V,FVector2D::ZeroVector,Stroke.Reference,6,0.);
            if(Captions.Num()!=Before)SeenLocal.Add(Stroke.Reference);
        }
    }
    const bool LocalInk=bGlobeRoads&&Zoom>=11.&&GlobeRoadCache.Num()>=12;
    for(const auto& Page:InFrame){
        if(Page.Tile->Zoom!=NearestGeo)continue;
        for(const auto& Text:Page.Tile->Names){
            if(Captions.Num()>=MaxNames||!bGlobeLabels)break;
            if(Frame.MaySee(Text.Geo))Caption(Frame.Project(Text.At),Text.Geo,Text.Value,Text.Kind,Text.Rank);
        }
        for(const auto& Feature:Page.Tile->Lines){
            if(LineCount>=MaxLines)break;
            const int32 K=Feature.Kind;
            if(K<=2&&(!bGlobeLabels||Zoom<2.5||(K==1&&Zoom<2.)||(K==2&&Zoom<5.8)))continue;
            if(K>=3&&K<=5&&(!bGlobeTransit||Zoom<3.5||(K==4&&Zoom<6.5)))continue;
            if(K>=6&&K<=8&&(!bGlobeRoads||(K==6&&Zoom<3.8)||(K==7&&Zoom<5.5)))continue;
            if(K==9&&Zoom<6.5)continue;
            if(K==11&&(!bGlobeRoads||Zoom<9.8))continue;
            const auto A=Frame.Project(Feature.A),B=Frame.Project(Feature.B);
            if(A.Z<=0.||B.Z<=0.)continue;
            FVector2D P(CX+R*A.X,CY-R*A.Y),Q(CX+R*B.X,CY-R*B.Y);
            if(FMath::Max(P.X,Q.X)<0.||FMath::Min(P.X,Q.X)>W||FMath::Max(P.Y,Q.Y)<0.||FMath::Min(P.Y,Q.Y)>H)continue;
            if((P-Q).SizeSquared()<FMath::Square((Moving?1.9:.52)*GeoScale))continue;
            const int32 Layer=K>=3&&K<=5?3:K<=2?1:K==8||K==10?2:0;
            Overlays[Layer].Add({P,Q,K,Feature.RGB});++LineCount;
        }
    }
    for(const auto& Layer:Overlays)for(const auto& Piece:Layer){
        const int32 K=Piece.Kind;
        const auto& A=Piece.A;const auto& B=Piece.B;
        const bool Rail=K>=3&&K<=5,Hidden=K==5||K==8;
        const float LineSize=K==0?1.88f:K==1?1.34f:K==2?.92f:Rail?(K==4?1.55f:1.82f):K==6?1.68f:K==7?1.01f:K==8?2.16f:K==9?1.16f:K==11?.89f:3.05f;
        const float StrokeSize=LineSize*float(GeoScale);
        FLinearColor C=K==0?FLinearColor(.98f,.81f,.58f,.95f):K==1?FLinearColor(.95f,.82f,.72f,.85f):
            K==2?FLinearColor(.77f,.80f,.87f,.70f):Rail?(K==3?FLinearColor(.93f,.36f,.24f,.96f):FLinearColor(.33f,.92f,.87f,.96f)):
            K==6?FLinearColor(.99f,.76f,.35f,.8f):K==7?FLinearColor(.9f,.89f,.79f,.67f):
            K==8?FLinearColor(.83f,.67f,1.f,.95f):K==9?FLinearColor(.11f,.58f,.85f,.8f):K==11?FLinearColor(.93f,.94f,.97f,.60f):FLinearColor(.96f,.9f,.79f,1.f);
        if(Rail&&Piece.RGB>=0){
            const int32 RGB=Piece.RGB;
            C=FLinearColor::FromSRGBColor(FColor(uint8(RGB>>16),uint8(RGB>>8),uint8(RGB),255));
            if(.2126f*C.R+.7152f*C.G+.0722f*C.B<.12f)C=C*.79f+FLinearColor::White*.21f;
        }
        if(LocalInk&&(K==6||K==7||K==11))C.A*=.31f;
        if(Rail||Hidden||K==0||K==10)DrawLine(A.X,A.Y,B.X,B.Y,FLinearColor(.012f,.028f,.047f,.78f),StrokeSize+float(GeoScale)*1.86f);
        if(Hidden||K==1||K==2){
            const FVector2D Delta=B-A;
            const double Len=Delta.Size(),Step=FMath::Max((K==2?6.:10.)*GeoScale,Len/(Moving?6.:28.));
            for(double Pos=0.;Pos<Len;Pos+=Step){
                const auto U=A+Delta*(Pos/Len),V=A+Delta*FMath::Min(1.,(Pos+Step*(Hidden?.54:.7))/Len);
                DrawLine(U.X,U.Y,V.X,V.Y,C,StrokeSize);
            }
        }else DrawLine(A.X,A.Y,B.X,B.Y,C,StrokeSize);
        FeatureCache.Visible=true;
    }
    TransitRects.Add({19.,79.,413.,Places.Open?553.:139.});
    TransitRects.Add({atlas.w-86.,70.,atlas.w-10.,437.});
    TransitRects.Add({CX/GeoScale-18.,CY/GeoScale-36.,CX/GeoScale+18.,CY/GeoScale+19.});
    Captions.Sort([](const FGeoCaption& A,const FGeoCaption& B){
        return A.Priority!=B.Priority?A.Priority<B.Priority:A.Value<B.Value;
    });
    TArray<int32,TInlineAllocator<48>> PublishedNames;
    int32 CaptionCosts=0;
    for(int32 I=0;I<Captions.Num()&&PublishedNames.Num()<(Moving?15:35);++I){
        const auto& C=Captions[I];
        const bool Shield=C.Kind==6,Train=C.Kind==5,Water=C.Kind==7;
        const double X=C.At.X,Y=C.At.Y;
        if(PublishedNames.ContainsByPredicate([&](int32 Other){
            const auto& Prior=Captions[Other];
            return C.Kind==Prior.Kind&&C.Value==Prior.Value&&(Prior.At-C.At).SizeSquared()<FMath::Square(Shield?290.:490.);
        }))continue;
        if(++CaptionCosts>(Moving?34:93))break;
        const float Size=C.Kind==0?19.f:C.Kind==1?16.f:C.Kind==2?15.f:Shield?12.f:Train?12.5f:13.f;
        const bool Bold=C.Kind<=2||Shield;
        const double TextWidth=FMath::Clamp(double(atlas.measureWidth(C.Value,Size,Bold))+14.,Shield?28.:41.,Shield?112.:178.);
        const double TextHeight=Size+(C.Kind<=2?10.:7.);
        const NRMapProjection::LabelRect Box{X-TextWidth*.5,Y-TextHeight*.5,X+TextWidth*.5,Y+TextHeight*.5};
        if(Box.x0<7.||Box.x1>atlas.w-7.||Box.y0<80.||Box.y1>atlas.h-134.)continue;
        const NRMapProjection::LabelRect Margin{Box.x0-5.,Box.y0-3.,Box.x1+5.,Box.y1+3.};
        if(TransitRects.ContainsByPredicate([&](const auto& Prior){return NRMapProjection::overlaps(Margin,Prior);}))continue;
        if(Shield){
            atlas.tag(Box.x0-1.,Box.y0-1.,TextWidth+2.,TextHeight+2.,FLinearColor(.94f,.98f,1.f,.94f));
            const bool Motorway=C.Value.StartsWith(TEXT("E"))||C.Value.StartsWith(TEXT("M"))||C.Value.StartsWith(TEXT("C"));
            atlas.tag(Box.x0,Box.y0,TextWidth,TextHeight,Motorway?FLinearColor(.009f,.29f,.17f,.98f):FLinearColor(.009f,.114f,.41f,.98f));
        }else{
            atlas.tag(Box.x0,Box.y0,TextWidth,TextHeight,FLinearColor(.009f,.022f,.045f,C.Kind<=2?.73f:.82f));
            if(Train)atlas.box(Box.x0+4.,Box.y1-2.,TextWidth-8.,1.6,NRDash::Aqua);
        }
        atlas.label(C.Value,X,Y,Size,Train?NRDash::Aqua:Water?FLinearColor(.47f,.83f,1.f):NRDash::White,.5f,TextWidth-10.,false,Bold);
        if(!Shield)Places.Touch(Box.x0,Box.y0,Box.x1,Box.y1,C.Geo,C.Value,Train?NRPlaces::ESource::Transit:NRPlaces::ESource::Place);
        PublishedNames.Add(I);TransitRects.Add(Margin);FeatureCache.Visible=true;
    }
}
