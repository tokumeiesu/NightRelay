// Open survey volumes are a visual refinement of the resident collision
// shell. Neither disk I/O, zlib, JPEG decode, nor per-face expansion runs on
// the game thread. Supports NRB2 (textured/UV0 with shared JPEG cache) and
// backward-compatible NRB1 (per-triangle flat sRGB).
namespace NROpenVolume {
inline bool IsKey(const FString& S){
    if(S.Len()!=64)return false;
    for(TCHAR C:S)if(!FChar::IsHexDigit(C))return false;
    return true;
}
inline uint32 Word(const uint8* P){
    uint32 U=0;FMemory::Memcpy(&U,P,sizeof(U));return U;
}
inline float FloatWord(const uint8* P){
    float F=0.f;FMemory::Memcpy(&F,P,sizeof(F));return F;
}
struct FResult {
    FProcMeshSection Section;
    bool bHasTex=false;
    FString TexHash;
    int32 TexW=0,TexH=0;
    TArray64<uint8> TexBGRA;
};
struct FRequest {
    FString Root,Hash,Embedded;
    FVector Anchor=FVector::ZeroVector;
    double Scale=1.;
    IImageWrapperModule* ImageMod=nullptr;
    TSet<FString> CachedTexHashes;
    FResult Build()const{
        FResult Res;
        FProcMeshSection& Out=Res.Section;
        if(!IsKey(Hash)||Anchor.ContainsNaN()||Scale<.8||Scale>1.2)return Res;
        TArray<uint8> Payload,Data;
        if(Embedded.Len()<=5600000&&!Embedded.IsEmpty())FBase64::Decode(Embedded,Payload);
        if(Payload.Num()<9){
            const auto File=FPaths::Combine(Root,TEXT("open-earth-v1/models"),Hash.Left(2),Hash+TEXT(".nrb"));
            const int64 Length=IFileManager::Get().FileSize(*File);
            if(Length<9||Length>4200000||!FFileHelper::LoadFileToArray(Payload,*File))return Res;
        }
        if(Payload.Num()<9)return Res;
        const bool bV2=Payload.Num()>=12&&FMemory::Memcmp(Payload.GetData(),"NRB2",4)==0;
        uint32 V=0,T=0;
        bool bHasTex=false;
        FString TexHash;
        const uint8* PPos=nullptr;
        const uint8* PUV=nullptr;
        const uint8* PIdx=nullptr;
        const uint8* PRGB=nullptr;
        if(bV2){
            const uint32 GeoSize=Word(Payload.GetData()+4);
            const uint32 CompSize=Word(Payload.GetData()+8);
            if(GeoSize<80||GeoSize>4000000||CompSize!=uint32(Payload.Num()-12))return Res;
            Data.SetNumUninitialized(int32(GeoSize));
            if(!FCompression::UncompressMemory(NAME_Zlib,Data.GetData(),GeoSize,Payload.GetData()+12,CompSize))return Res;
            const uint8* P=Data.GetData();
            if(FMemory::Memcmp(P,"NRG2",4))return Res;
            V=Word(P+4);T=Word(P+8);bHasTex=P[12]!=0;
            const uint64 Expected=80ULL+uint64(V)*12ULL+(bHasTex?uint64(V)*8ULL:0ULL)+uint64(T)*15ULL;
            if(V<3||V>110000||!T||T>90000||uint64(GeoSize)!=Expected)return Res;
            if(bHasTex){
                char Hex[65]={};FMemory::Memcpy(Hex,P+16,64);Hex[64]=0;
                TexHash=UTF8_TO_TCHAR(Hex);
                if(!IsKey(TexHash))bHasTex=false;
            }
            PPos=P+80;
            PUV=bHasTex?(PPos+uint64(V)*12ULL):nullptr;
            PIdx=PPos+uint64(V)*(bHasTex?20ULL:12ULL);
            PRGB=PIdx+uint64(T)*12ULL;
        }else{
            const uint32 Size=Word(Payload.GetData());
            if(Size<15||Size>3000000)return Res;
            Data.SetNumUninitialized(int32(Size));
            if(!FCompression::UncompressMemory(NAME_Zlib,Data.GetData(),Size,Payload.GetData()+4,Payload.Num()-4))return Res;
            const uint8* P=Data.GetData();
            if(FMemory::Memcmp(P,"NRB1",4))return Res;
            V=Word(P+4);T=Word(P+8);
            if(V<3||V>110000||!T||T>90000||Size!=12+V*12+T*15)return Res;
            PPos=P+12;
            PIdx=PPos+uint64(V)*12ULL;
            PRGB=PIdx+uint64(T)*12ULL;
        }
        TArray<FVector> XYZ;XYZ.Reserve(V);
        const uint8* Cur=PPos;
        for(uint32 I=0;I<V;++I,Cur+=12){
            const double X=int32(Word(Cur)),Y=int32(Word(Cur+4)),Z=int32(Word(Cur+8));
            if(FMath::Max3(FMath::Abs(X),FMath::Abs(Y),FMath::Abs(Z))>320100.)return Res;
            XYZ.Emplace(-Y*Scale,X*Scale,Z);
        }
        TArray<FVector2D> UVs;
        if(bHasTex&&PUV){
            UVs.Reserve(V);Cur=PUV;
            for(uint32 I=0;I<V;++I,Cur+=8){
                const float U=FloatWord(Cur),W=FloatWord(Cur+4);
                UVs.Emplace((FMath::IsFinite(U)?U:0.f),(FMath::IsFinite(W)?W:0.f));
            }
        }
        const uint8* IdxPtr=PIdx;
        const uint8* RGB=PRGB;
        Out.bEnableCollision=false;Out.ProcIndexBuffer.Reserve(T*3);Out.ProcVertexBuffer.Reserve(T*3);
        for(uint32 I=0;I<T;++I,IdxPtr+=12,RGB+=3){
            const uint32 A=Word(IdxPtr),B=Word(IdxPtr+4),C=Word(IdxPtr+8);
            if(A>=V||B>=V||C>=V)continue;
            const FVector X=XYZ[A],Y=XYZ[B],Z=XYZ[C];
            const FVector Normal=FVector::CrossProduct(Z-X,Y-X).GetSafeNormal();
            if(Normal.IsNearlyZero())continue;
            const FVector Tangent=(Y-X).GetSafeNormal(),Side=FVector::CrossProduct(Normal,Tangent);
            auto Paint=(*RGB||RGB[1]||RGB[2])?FLinearColor::FromSRGBColor(FColor(*RGB,RGB[1],RGB[2])):
                (FMath::Abs(Normal.Z)>.62?FLinearColor(.285f,.278f,.263f):FLinearColor(.56f,.525f,.478f));
            FColor VertCol=Paint.ToFColor(false);
            if(bV2)VertCol.A=0;
            const uint32 Indices[3]={A,B,C};
            const FVector Pts[3]={X,Y,Z};
            const uint32 K=uint32(Out.ProcVertexBuffer.Num());
            for(int32 M=0;M<3;++M){
                auto& Vertex=Out.ProcVertexBuffer.AddDefaulted_GetRef();
                Vertex.Position=Pts[M];Vertex.Normal=Normal;Vertex.Tangent=FProcMeshTangent(Tangent,false);
                Vertex.Color=VertCol;
                Vertex.UV0=(bHasTex&&UVs.IsValidIndex(Indices[M]))?UVs[Indices[M]]:FVector2D(.01*(Pts[M]|Tangent),.01*(Pts[M]|Side));
                Out.SectionLocalBox+=Pts[M];
            }
            Out.ProcIndexBuffer.Append({K,K+1,K+2});
        }
        if(bHasTex){
            Res.bHasTex=true;Res.TexHash=TexHash;
            if(!CachedTexHashes.Contains(TexHash)&&ImageMod){
                const auto TexFile=FPaths::Combine(Root,TEXT("open-earth-v1/models/tex"),TexHash.Left(2),TexHash+TEXT(".jpg"));
                const int64 Size=IFileManager::Get().FileSize(*TexFile);
                if(Size>16&&Size<=2*1024*1024){
                    TArray<uint8> Jpeg;
                    if(FFileHelper::LoadFileToArray(Jpeg,*TexFile)){
                        auto Wrapper=ImageMod->CreateImageWrapper(EImageFormat::JPEG);
                        if(Wrapper.IsValid()&&Wrapper->SetCompressed(Jpeg.GetData(),Jpeg.Num())){
                            const int32 W=int32(Wrapper->GetWidth()),H=int32(Wrapper->GetHeight());
                            if(W>=1&&H>=1&&W<=2048&&H<=2048&&Wrapper->GetRaw(ERGBFormat::BGRA,8,Res.TexBGRA)&&
                               Res.TexBGRA.Num()==int64(W)*H*4){
                                Res.TexW=W;Res.TexH=H;
                            }else Res.TexBGRA.Reset();
                        }
                    }
                }
            }
        }
        return Res;
    }
};
inline UTexture2D* UploadWrappedTexture(TArray64<uint8>& Pixels,int32 Width,int32 Height){
    if(Width<1||Height<1||Width>2048||Height>2048||Pixels.Num()!=int64(Width)*Height*4)return nullptr;
    auto* T=UTexture2D::CreateTransient(Width,Height,PF_B8G8R8A8);
    if(!T||!T->GetPlatformData()||T->GetPlatformData()->Mips.Num()==0)return nullptr;
    auto& Bulk=T->GetPlatformData()->Mips[0].BulkData;
    void* Dest=Bulk.Lock(LOCK_READ_WRITE);
    FMemory::Memcpy(Dest,Pixels.GetData(),Pixels.Num());
    Bulk.Unlock();
    T->SRGB=true;T->AddressX=TA_Wrap;T->AddressY=TA_Wrap;T->UpdateResource();
    return T;
}
}
struct ANRGameMode::FOpenVolumes {
    struct FItem {
        NROpenVolume::FRequest Request;
        TWeakObjectPtr<UProceduralMeshComponent> Shell,Display;
        bool bBuilding=false,bFailed=false,bBusy=false;
        int32 Section=0,Triangles=0;
        FString Kind;
        uint64 Ticket=0,LastPaving=MAX_uint64,LastAdmission=0;
        // All fragments share one admission and one visibility transition.
        TArray<FString> Fragments;
        TArray<TWeakObjectPtr<UProceduralMeshComponent>> Parts;
        int32 Expected=0,Charge=0;
        uint64 BuildSerial=0;
        bool Retiring=false,Placed=false;
        double Deck=-1.,NextPlacement=0.;
        FString Registry;
    };
    struct FJob {
        TSharedPtr<FItem> Item;
        TFuture<NROpenVolume::FResult> Future;
        uint64 BuildSerial=0;
    };
    TArray<TSharedPtr<FItem>> Items;
    TArray<FJob> Jobs;
    TMap<FString,TWeakPtr<FItem>> Unique;
    TMap<FString,TWeakObjectPtr<UTexture2D>> TexCache;
    TMap<FString,TWeakObjectPtr<UMaterialInstanceDynamic>> MidCache;
    TMap<int32,FString> LoadedStructureKeys;
    TArray<TWeakObjectPtr<AActor>> Retired;
    TArray<FString> Credits;
    TMap<int32,TArray<FString>> Layers;
    static void Budget(int32& MaxTris,double& LoadDist,double& DropDist,double& SoftTris,double& SoftDist){
        int32 ViewQ=2;
        if(const auto* CV=IConsoleManager::Get().FindConsoleVariable(TEXT("sg.ViewDistanceQuality")))ViewQ=CV->GetInt();
        int32 PoolMB=1200;
        if(const auto* CV=IConsoleManager::Get().FindConsoleVariable(TEXT("r.Streaming.PoolSize")))PoolMB=CV->GetInt();
        if(ViewQ<=0||PoolMB<=800){
            MaxTris=450000;LoadDist=45000.;DropDist=54000.;
        }else if(ViewQ>=3||PoolMB>=2000){
            MaxTris=2400000;LoadDist=120000.;DropDist=144000.;
        }else{
            MaxTris=1250000;LoadDist=80000.;DropDist=96000.;
        }
        SoftTris=double(MaxTris)*.88;
        SoftDist=LoadDist*.78;
    }
    void ReadLayers(const FJsonObject& Row,int32 Section){
        const TArray<TSharedPtr<FJsonValue>>* Rows=nullptr;
        if(!Row.TryGetArrayField(TEXT("openDetail"),Rows)||!Rows||Rows->Num()>64)return;
        auto& Result=Layers.FindOrAdd(Section);Result.Reset();
        for(const auto& V:*Rows){
            const TSharedPtr<FJsonObject>* Info=nullptr;FString Name;
            if(!V.IsValid()||!V->TryGetObject(Info)||!Info||!Info->IsValid()||
               !(*Info)->TryGetStringField(TEXT("id"),Name)||Name.Len()>48)continue;
            auto Value=[&](const TCHAR* Field){
                double X=0.;return (*Info)->TryGetNumberField(Field,X)&&FMath::IsFinite(X)&&X>0.?FMath::Min(1.e6,X):0.;
            };
            const int32 Tier=int32(Value(TEXT("tier"))),Count=int32(Value(TEXT("buildings")));
            const int32 Shapes=int32(Value(TEXT("models"))),RoadRows=int32(Value(TEXT("roads")));
            const double Pitch=Value(TEXT("resolution")),MaxDetail=Value(TEXT("lod"));
            FString Note=FString::Printf(TEXT("第%d階層　%s"),Tier,*Name);
            if(Count>0)Note+=FString::Printf(TEXT("　建物 %d 棟"),Count);
            if(Shapes>0)Note+=FString::Printf(TEXT("（3D %d 棟）"),Shapes);
            if(MaxDetail>0.)Note+=FString::Printf(TEXT("　最高 LOD %.2g"),MaxDetail);
            if(RoadRows>0)Note+=FString::Printf(TEXT("　道路 %d 区間"),RoadRows);
            if(Pitch>0.)Note+=FString::Printf(TEXT("　標高 %.3g m"),Pitch);
            Result.Add(MoveTemp(Note));
        }
    }
    // Load surveyed 3D road/rail/tunnel shells written by open_atlas.py directly
    // from structures.json without bloating live-enrichment's 24 MB packet.
    void ReadStructures(ANRGameMode& GM,int32 Section,int32 SurveyX,int32 SurveyY){
        if(GM.CenterX<0||GM.TileWidth<1||GM.RegionSize<=0.)return;
        const FString File=FPaths::Combine(WorldDir(),TEXT("open-earth-v1/tiles"),FString::Printf(TEXT("14-%d-%d/structures.json"),SurveyX,SurveyY));
        const int64 Bytes=IFileManager::Get().FileSize(*File);
        if(Bytes<16||Bytes>10*1024*1024)return;
        const FString Stamp=FString::Printf(TEXT("%d-%d-%lld"),SurveyX,SurveyY,Bytes);
        if(LoadedStructureKeys.FindRef(Section)==Stamp)return;
        FString Raw;
        if(!FFileHelper::LoadFileToString(Raw,*File))return;
        TSharedPtr<FJsonObject> Doc;
        if(!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Raw),Doc)||!Doc.IsValid())return;
        const TArray<TSharedPtr<FJsonValue>>* Rows=nullptr;
        if(!Doc->TryGetArrayField(TEXT("structures"),Rows)||!Rows)return;
        LoadedStructureKeys.Add(Section,Stamp);
        const double Span=GM.RegionSize*100./GM.TileWidth;
        int32 Added=0;
        for(int32 Pass=0;Pass<3&&Added<600;++Pass){
            const TCHAR* Want=Pass==0?TEXT("tunnels"):Pass==1?TEXT("rail"):TEXT("roads");
            for(const auto& Val:*Rows){
                if(Added>=600)break;
                const TSharedPtr<FJsonObject>* O=nullptr;FString Kind;
                if(!Val.IsValid()||!Val->TryGetObject(O)||!O||!O->IsValid()||
                   !(*O)->TryGetStringField(TEXT("kind"),Kind)||Kind!=Want)continue;
                const TArray<TSharedPtr<FJsonValue>>* Geo=nullptr;
                if(!(*O)->TryGetArrayField(TEXT("geo"),Geo)||!Geo||Geo->Num()!=2)continue;
                const double Lon=(*Geo)[0]->AsNumber(),Lat=(*Geo)[1]->AsNumber();
                if(!FMath::IsFinite(Lon)||!FMath::IsFinite(Lat)||FMath::Abs(Lat)>=85.)continue;
                const double Rad=FMath::DegreesToRadians(Lat);
                const double MX=(Lon+180.)/360.*16384.;
                const double MY=(1.-std::asinh(std::tan(Rad))/PI)*8192.;
                double DX=MX-(GM.CenterX+.5);DX-=FMath::RoundToDouble(DX/16384.)*16384.;
                const FVector2D XY(((GM.CenterY+.5)-MY)*Span,DX*Span);
                const double Ground=GM.GroundHeight(XY.X,XY.Y);
                if(!FMath::IsFinite(Ground))continue;
                const double Lift=Kind==TEXT("roads")?3.:Kind==TEXT("rail")?2.:0.;
                Register(**O,FVector(XY,Ground+Lift),Section,nullptr,FString(TEXT("structure-"))+Kind);
                ++Added;
            }
        }
    }
    int32 Faces=0,Cursor=0;
    double LastScan=0.;
    uint64 Ticket=0,CapacityEpoch=1;
    // Align a visual bridge to the same resolved clear deck as the cars.
    // Photogrammetry meshes and road/rail/tunnel structures follow ground directly.
    static bool Place(ANRGameMode& GM,FItem& Item){
        FVector2D P(Item.Request.Anchor);
        const bool Bridge=Item.Kind==TEXT("bridges");
        const bool FreeMesh=Item.Kind==TEXT("mesh")||Item.Kind.StartsWith(TEXT("structure-"));
        const FIntPoint C(FMath::FloorToInt(P.X/5000.),FMath::FloorToInt(P.Y/5000.));
        double Z=GM.GroundHeight(P.X,P.Y),Best=DBL_MAX;
        if(FreeMesh){
            if(!FMath::IsFinite(Z))return false;
            const double Lift=Item.Kind==TEXT("structure-roads")?3.:Item.Kind==TEXT("structure-rail")?2.:0.;
            Item.Request.Anchor.Z=Z+Lift;
            for(const auto& Part:Item.Parts)if(auto* M=Part.Get())M->SetWorldLocation(Item.Request.Anchor);
            return true;
        }
        for(int32 X=-1;X<=1;++X)for(int32 Y=-1;Y<=1;++Y){
            const auto K=C+FIntPoint(X,Y);
            if(Bridge){
                const auto* List=GM.ClearanceDeckCells.Find(K);if(!List)continue;
                for(int32 I:*List){
                    if(!GM.ClearanceDecks.IsValidIndex(I))continue;
                    const auto& D=GM.ClearanceDecks[I];const auto Dir=D.B-D.A;
                    const double T=FMath::Clamp(FVector2D::DotProduct(P-D.A,Dir)/FMath::Max(1.,Dir.SizeSquared()),0.,1.);
                    const auto Pt=D.A+Dir*T;
                    const double Dist=(P-Pt).Size();
                    if(Dist>D.Width+800.)continue;
                    const double Cost=Dist+(D.WorldZ?0.:90.);
                    if(Cost>=Best)continue;
                    double Height=FMath::Lerp(D.RiseA,D.RiseB,T);
                    if(!D.WorldZ)Height+=GM.GroundHeight(Pt.X,Pt.Y);
                    if(!FMath::IsFinite(Height))continue;
                    Z=Height-Item.Deck-12.;Best=Cost;
                }
            }else if(const auto* List=GM.GroundRoadCells.Find(K)){
                for(int32 I:*List){
                    if(!GM.GroundRoads.IsValidIndex(I))continue;
                    const auto& S=GM.GroundRoads[I];const auto Dir=S.B-S.A;
                    const double T=FMath::Clamp(FVector2D::DotProduct(P-S.A,Dir)/FMath::Max(1.,Dir.SizeSquared()),0.,1.);
                    if((P-S.A-Dir*T).SizeSquared()<FMath::Square(FMath::Max(20.,S.HalfWidth-72.)))return false;
                }
            }
        }
        if(!FMath::IsFinite(Z)||(Bridge&&(Best==DBL_MAX||Item.Deck<0.)))return false;
        Item.Request.Anchor.Z=Z;
        for(const auto& Part:Item.Parts)if(auto* M=Part.Get())M->SetWorldLocation(Item.Request.Anchor);
        return true;
    }
    static void Toggle(const FItem& Item,bool bBase){
        if(auto* M=Item.Shell.Get()){
            if(!M->ComponentHasTag(TEXT("NRVisibleMappedBase")))return;
            auto* GM=M->GetWorld()?M->GetWorld()->GetAuthGameMode<ANRGameMode>():nullptr;
            const bool ShowRoof=bBase&&(!GM||!GM->SuppressedRegionalRoofs.Contains(Item.Shell));
            const bool ShowWall=bBase&&(!GM||!GM->SuppressedRegionalWalls.Contains(Item.Shell));
            for(int32 I=0;I<FMath::Min(3,M->GetNumSections());++I)if(M->GetProcMeshSection(I))
                M->SetMeshSectionVisible(I,I==0?ShowRoof:I==1?ShowWall:ShowWall&&ShowRoof);
            if(bBase)M->ComponentTags.Remove(TEXT("NROpenSurvey"));
            else M->ComponentTags.AddUnique(TEXT("NROpenSurvey"));
        }
    }
    UMaterialInstanceDynamic* ResolveMaterial(ANRGameMode& GM,NROpenVolume::FResult& Data){
        if(!Data.bHasTex||Data.TexHash.IsEmpty()||!GM.SurfaceMaterial)return nullptr;
        if(auto* Existing=MidCache.Find(Data.TexHash);Existing&&Existing->IsValid())return Existing->Get();
        UTexture2D* Tex=nullptr;
        if(auto* CachedTex=TexCache.Find(Data.TexHash);CachedTex&&CachedTex->IsValid()){
            Tex=CachedTex->Get();
        }else if(!Data.TexBGRA.IsEmpty()&&Data.TexW>0&&Data.TexH>0){
            Tex=NROpenVolume::UploadWrappedTexture(Data.TexBGRA,Data.TexW,Data.TexH);
            if(Tex)TexCache.Add(Data.TexHash,Tex);
        }
        if(!Tex)return nullptr;
        auto* MID=UMaterialInstanceDynamic::Create(GM.SurfaceMaterial,&GM);
        if(!MID)return nullptr;
        MID->SetTextureParameterValue(TEXT("Photo"),Tex);
        MID->SetScalarParameterValue(TEXT("PhotoWeight"),1.f);
        MID->SetScalarParameterValue(TEXT("PhotoMaskWeight"),0.f);
        MID->SetScalarParameterValue(TEXT("PhotoColorSupport"),0.f);
        MidCache.Add(Data.TexHash,MID);
        return MID;
    }
    void Drop(FItem& Item){
        ++Item.BuildSerial;
        if(Item.Display.IsValid())Toggle(Item,true);
        for(auto& Part:Item.Parts)if(auto* M=Part.Get())if(auto* A=M->GetOwner();IsValid(A)){
            M->SetVisibility(false);Retired.Add(A);
        }
        if(Item.Charge>0){Faces=FMath::Max(0,Faces-Item.Charge);++CapacityEpoch;}
        Item.Parts.Reset();Item.Display.Reset();Item.Triangles=0;Item.Charge=0;
    }
    void Clear(){
        for(auto& P:Items)Drop(*P);
        for(auto& A:Retired)if(A.IsValid())A->Destroy();
        Jobs.Reset();Items.Reset();Unique.Reset();Retired.Reset();
        TexCache.Reset();MidCache.Reset();LoadedStructureKeys.Reset();
        Layers.Reset();Credits.Reset();Faces=0;
    }
    void Retire(TArray<TWeakObjectPtr<AActor>>& Actors){
        for(auto& A:Actors)if(A.IsValid()){
            A->SetActorEnableCollision(false);A->SetActorHiddenInGame(true);Retired.Add(A);
        }
        Actors.Reset();
    }
    void Register(const FJsonObject& O,FVector Origin,int32 Section,UProceduralMeshComponent* Shell,const FString& Kind=TEXT("buildings")){
        FString Hash;
        if(!O.TryGetStringField(TEXT("openShape"),Hash)||!NROpenVolume::IsKey(Hash)||Origin.ContainsNaN()||Items.Num()>35000)return;
        FString Packet;double Count=0.;
        const TArray<TSharedPtr<FJsonValue>>* Parts=nullptr;
        const bool Multi=O.TryGetArrayField(TEXT("openFragments"),Parts);
        if(Multi&&(!Parts||Parts->IsEmpty()||Parts->Num()>27||
            !O.TryGetStringField(TEXT("openPacket"),Packet)||!NROpenVolume::IsKey(Packet)))return;
        if(O.TryGetNumberField(TEXT("openFaceCount"),Count)){
            if(!FMath::IsFinite(Count)||Count<1||Count>350000||int32(Count)!=Count)return;
        }else if(Multi)return;
        const FString Key=(Multi?Packet:Hash)+FString::Printf(TEXT("-%d-%d-%d"),Section,FMath::RoundToInt(Origin.X),FMath::RoundToInt(Origin.Y));
        if(auto Existing=Unique.FindRef(Key).Pin()){
            Existing->Ticket=Ticket;Existing->Retiring=false;
            if(!Shell)return;
            if(Existing->Shell!=Shell){Drop(*Existing);Existing->Shell=Shell;Existing->bFailed=false;}
            Existing->Request.Anchor=Origin;
            for(const auto& Part:Existing->Parts)if(auto* M=Part.Get())M->SetWorldLocation(Origin);
            return;
        }
        auto Item=MakeShared<FItem>();Item->Section=Section;Item->Shell=Shell;Item->bBuilding=Shell!=nullptr;
        Item->Ticket=Ticket;Item->Registry=Key;Item->Expected=int32(Count);
        if(Multi)for(const auto& V:*Parts){
            FString H;
            if(!V.IsValid()||!V->TryGetString(H)||!NROpenVolume::IsKey(H))return;
            Item->Fragments.Add(MoveTemp(H));
        }
        double Deck=0.;
        if(Kind==TEXT("bridges")&&O.TryGetNumberField(TEXT("deck"),Deck)&&FMath::IsFinite(Deck)&&Deck>=0.&&Deck<450.)Item->Deck=Deck*100.;
        Item->Request.Root=WorldDir();Item->Request.Hash=Hash;Item->Request.Anchor=Origin;Item->Kind=Kind;
        O.TryGetNumberField(TEXT("openScale"),Item->Request.Scale);
        O.TryGetStringField(TEXT("openModel"),Item->Request.Embedded);
        Items.Add(Item);Unique.Add(Key,Item);
    }
    void ReadAssets(ANRGameMode& GM,const FJsonObject& Root){
        const TArray<TSharedPtr<FJsonValue>>* Sources=nullptr;
        if(Root.TryGetArrayField(TEXT("openSources"),Sources)&&Sources&&Sources->Num()<=512){
            for(const auto& V:*Sources){
                const TSharedPtr<FJsonObject>* Info=nullptr;FString Credit,License,Home;
                if(!V.IsValid()||!V->TryGetObject(Info)||!Info||!Info->IsValid()||
                   !(*Info)->TryGetStringField(TEXT("credit"),Credit)||Credit.IsEmpty()||Credits.Num()>=256)continue;
                (*Info)->TryGetStringField(TEXT("license"),License);
                (*Info)->TryGetStringField(TEXT("homepage"),Home);
                if(!License.IsEmpty())Credit+=TEXT(" / ")+License.Left(260);
                if(Home.StartsWith(TEXT("https://")))Credit+=TEXT(" / ")+Home.Left(220);
                Credits.AddUnique(Credit.Left(730));
            }
        }
        const TArray<TSharedPtr<FJsonValue>>* Assets=nullptr;
        if(!Root.TryGetArrayField(TEXT("openAssets"),Assets)||!Assets||Assets->Num()>3500)return;
        ++Ticket;
        for(const auto& Value:*Assets){
            const TSharedPtr<FJsonObject>* O=nullptr;FString Kind;double Section=-1;FVector2D XY;
            if(!Value.IsValid()||!Value->TryGetObject(O)||!O||!O->IsValid()||
               !(*O)->TryGetStringField(TEXT("kind"),Kind)||!(*O)->TryGetNumberField(TEXT("tileSection"),Section)||
               !FMath::IsFinite(Section)||Section<0||Section>=GM.TileWidth*GM.TileWidth)continue;
            const auto* At=(*O)->Values.Find(TEXT("at"));
            if(!At||!Point(*At,XY))continue;
            if(Kind!=TEXT("furniture")&&Kind!=TEXT("bridges")&&Kind!=TEXT("mesh"))continue;
            const double Ground=GM.GroundHeight(XY.X,XY.Y);
            Register(**O,FVector(XY,Ground),int32(Section),nullptr,Kind);
        }
        double Replaced=-1.;
        if(Root.TryGetNumberField(TEXT("section"),Replaced)&&Replaced>=0.&&Replaced<GM.TileWidth*GM.TileWidth){
            for(auto& Entry:Items)if(!Entry->bBuilding&&!Entry->Kind.StartsWith(TEXT("structure-"))&&Entry->Section==int32(Replaced)&&Entry->Ticket!=Ticket)Entry->Retiring=true;
        }
    }
    void Tick(ANRGameMode& GM,const FVector& Eye){
        for(int32 J=0;J<12&&!Retired.IsEmpty();++J){
            auto Old=Retired.Pop(EAllowShrinking::No);if(Old.IsValid())Old->Destroy();
        }
        int32 MaxTriangles=1250000;double LoadDist=80000.,DropDist=96000.,SoftTris=1100000.,SoftDist=62400.;
        Budget(MaxTriangles,LoadDist,DropDist,SoftTris,SoftDist);
        const double Now=FPlatformTime::Seconds();
        for(int32 J=0;J<Jobs.Num();++J){
            if(!Jobs[J].Future.IsReady())continue;
            auto Item=Jobs[J].Item;
            const uint64 Serial=Jobs[J].BuildSerial;
            auto Data=Jobs[J].Future.Get();Jobs.RemoveAtSwap(J,1,EAllowShrinking::No);
            Item->bBusy=false;Item->Request.Embedded.Empty();
            if(Serial!=Item->BuildSerial)break;
            if(Item->Retiring||(Item->bBuilding&&!Item->Shell.IsValid())||
               FVector::DistSquared2D(Eye,Item->Request.Anchor)>FMath::Square(DropDist+2000.)){
                Drop(*Item);break;
            }
            const int32 Count=Data.Section.ProcIndexBuffer.Num()/3;
            if(Count<=0){Drop(*Item);Item->bFailed=true;break;}
            if(!Item->Expected)Item->Expected=Count;
            if(Item->Triangles+Count>Item->Expected||(!Item->Fragments.IsEmpty()&&Count>12500)){
                Drop(*Item);Item->bFailed=true;break;
            }
            if(!Item->Charge){
                if(Item->Expected+Faces>MaxTriangles){Item->LastAdmission=CapacityEpoch;break;}
                Item->Charge=Item->Expected;Faces+=Item->Charge;
            }
            if(!Item->bBuilding&&!Place(GM,*Item)){Drop(*Item);Item->Placed=false;break;}
            auto* Mesh=MakeMesh(GM.GetWorld());
            if(!Mesh){Drop(*Item);break;}
            Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Mesh->SetVisibility(false);
            const bool bRoadSlab=Item->Kind==TEXT("structure-roads")||Item->Kind==TEXT("structure-rail");
            Mesh->SetCastShadow(!bRoadSlab&&(Item->bBuilding||Item->Kind==TEXT("mesh")));
            Mesh->SetWorldLocation(Item->Request.Anchor);
            Mesh->SetProcMeshSection(0,MoveTemp(Data.Section));
            if(Item->bBuilding||Item->Kind==TEXT("mesh"))NRImpact::Register(Mesh,NRImpact::EPart::Wall,0);
            else if(Item->Kind==TEXT("furniture"))NRImpact::Register(Mesh,NRImpact::EPart::Street,0);
            UMaterialInstanceDynamic* TexMat=ResolveMaterial(GM,Data);
            if(TexMat)Mesh->SetMaterial(0,TexMat);
            else if(GM.SurfaceMaterial)Mesh->SetMaterial(0,GM.SurfaceMaterial.Get());
            Item->Parts.Add(Mesh);Item->Triangles+=Count;
            if(Item->Parts.Num()==1+Item->Fragments.Num()){
                bool Valid=true;
                for(const auto& Part:Item->Parts)Valid&=Part.IsValid();
                if(!Valid){Drop(*Item);break;}
                Item->Display=Item->Parts[0];
                for(const auto& Part:Item->Parts){
                    if(Item->bBuilding)GM.AttachSurveySurface(Item->Shell.Get(),Part.Get());
                    Part->SetVisibility(true);
                }
                Toggle(*Item,false);
            }
            break;
        }
        if(Items.IsEmpty()||Jobs.Num()>=4||Now-LastScan<.022)return;
        LastScan=Now;
        TSharedPtr<FItem> Best,Evict;double Score=FMath::Square(LoadDist),Farthest=0.,Waiting=DBL_MAX;
        for(int32 I=0,N=FMath::Min(1440,Items.Num());I<N&&!Items.IsEmpty();++I){
            if(Cursor>=Items.Num())Cursor=0;
            auto& Item=*Items[Cursor];
            if((Item.Retiring||(Item.bBuilding&&!Item.Shell.IsValid()))&&!Item.bBusy){
                Drop(Item);Unique.Remove(Item.Registry);Items.RemoveAtSwap(Cursor,1,EAllowShrinking::No);continue;
            }
            const double D=FVector::DistSquared2D(Eye,Item.Request.Anchor);
            const bool Live=!Item.bBuilding||(Item.Shell.IsValid()&&Item.Shell->IsVisible()&&IsValid(Item.Shell->GetOwner())&&!Item.Shell->GetOwner()->IsHidden());
            if(Item.Charge&&(!Live||D>FMath::Square(Faces>SoftTris?SoftDist+4500.:DropDist)))Drop(Item);
            if(!Live||Item.Retiring||Item.bFailed){++Cursor;continue;}
            if(Item.Display.IsValid()&&!Item.bBusy&&D>Farthest){Farthest=D;Evict=Items[Cursor];}
            if(!Item.Charge&&(Item.LastAdmission==CapacityEpoch||Item.Expected+Faces>MaxTriangles||
                (Faces+Item.Expected>SoftTris&&D>FMath::Square(SoftDist)))){
                if(!Item.bBusy&&Item.Expected>0&&Item.Expected+Faces>MaxTriangles)Waiting=FMath::Min(Waiting,D);
                ++Cursor;continue;
            }
            if(!Item.bBuilding&&D<FMath::Square(LoadDist+4500.)){
                if(Item.LastPaving!=GM.PavingGeneration||(!Item.Placed&&Item.NextPlacement<=Now)){
                    Item.LastPaving=GM.PavingGeneration;Item.NextPlacement=Now+1.5;
                    Item.Placed=Place(GM,Item);
                    if(!Item.Placed&&Item.Charge)Drop(Item);
                }
                if(!Item.Placed){++Cursor;continue;}
            }
            // Prefer completing a resident packet over starting more work.
            const double Priority=Item.Charge?-.5+D*1.e-11:D;
            if(!Item.bBusy&&!Item.Display.IsValid()&&Priority<Score&&
               (!Item.bBuilding||Item.Shell.IsValid())&&GM.TerrainTiles.Contains(Item.Section)){
                Best=Items[Cursor];Score=Priority;
            }
            ++Cursor;
        }
        if(Evict&&Waiting<FMath::Square(17500.)&&FMath::Sqrt(Farthest)>FMath::Sqrt(Waiting)+7200.)Drop(*Evict);
        if(!Best||!GM.SurfaceMaterial)return;
        if(!Best->Charge&&Best->Expected>0){
            if(Faces+Best->Expected>MaxTriangles)return;
            Best->Charge=Best->Expected;Faces+=Best->Charge;
        }
        NROpenVolume::FRequest Request=Best->Request;
        Request.ImageMod=&FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
        Request.CachedTexHashes.Reset();
        for(const auto& Pair:MidCache)if(Pair.Value.IsValid())Request.CachedTexHashes.Add(Pair.Key);
        if(!Best->Parts.IsEmpty()){
            const int32 Index=Best->Parts.Num()-1;
            if(!Best->Fragments.IsValidIndex(Index)){Drop(*Best);Best->bFailed=true;return;}
            Request.Hash=Best->Fragments[Index];Request.Embedded.Empty();
        }
        Best->bBusy=true;
        auto& Job=Jobs.AddDefaulted_GetRef();Job.Item=Best;Job.BuildSerial=Best->BuildSerial;
        Job.Future=Async(EAsyncExecution::ThreadPool,[R=MoveTemp(Request)](){return R.Build();});
    }
};
