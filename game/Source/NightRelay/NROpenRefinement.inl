    // Executed by a terrain worker with an immutable copy of all road and
    // track grades. The coarse original stays available for a missed file.
    TSharedPtr<NRFormation::FCells> Refine(){
        if(!bNear||Relief.Side<65||!NROpenVolume::IsKey(Relief.Token))return {};
        const auto File=FPaths::Combine(WorldDirectory,TEXT("open-earth-v1/relief"),Relief.Token+TEXT(".nrh"));
        const int32 N=Relief.Side,Count=16+N*N*4,Step=TileGrid-1;
        // Keep a moving set of rows rather than making a complete 64 MB
        // copy of each neighbouring survey for every focus change.
        TUniquePtr<FArchive> Input(IFileManager::Get().CreateFileReader(*File));
        if(!Input||Input->TotalSize()!=Count)return {};
        uint8 Header[16]={};Input->Serialize(Header,sizeof(Header));
        if(Input->IsError()||FMemory::Memcmp(Header,"NRH1",4)||NROpenVolume::Word(Header+4)!=uint32(N)||
           NROpenVolume::Word(Header+8)!=uint32(Relief.TileX)||NROpenVolume::Word(Header+12)!=uint32(Relief.TileY))return {};
        TUniquePtr<FArchive> OwnerFile;
        if(!Relief.RejectLayer.IsEmpty()){
            OwnerFile.Reset(IFileManager::Get().CreateFileReader(*FPaths::ChangeExtension(File,TEXT("nri"))));
            if(!OwnerFile||OwnerFile->TotalSize()!=int64(N)*N)return {};
        }
        struct FRowBuffer {int32 Row=INDEX_NONE;TArray<float> H;TArray<uint8> Owners;};
        TArray<FRowBuffer> Cache;Cache.SetNum(FMath::Min(N,161));
        auto Read=[&](int32 I)->double{
            const int32 Row=I/N,Col=I%N;
            auto& Page=Cache[Row%Cache.Num()];
            if(Page.Row!=Row){
                Page.Row=Row;Page.H.SetNumUninitialized(N);
                Input->Seek(16+int64(Row)*N*4);Input->Serialize(Page.H.GetData(),int64(N)*4);
                if(OwnerFile){
                    Page.Owners.SetNumUninitialized(N);
                    OwnerFile->Seek(int64(Row)*N);OwnerFile->Serialize(Page.Owners.GetData(),N);
                }
            }
            if(Input->IsError()||(OwnerFile&&OwnerFile->IsError()))return NAN;
            if(OwnerFile&&(!Relief.RejectLayer.IsValidIndex(Page.Owners[Col])||Relief.RejectLayer[Page.Owners[Col]]))return NAN;
            return Page.H[Col];
        };
        auto Sample=[&](double X,double Y){
            const double U=FMath::Clamp(X/Step,0.,1.)*(N-1),V=FMath::Clamp(Y/Step,0.,1.)*(N-1);
            const int32 I=FMath::Min(int32(U),N-2),J=FMath::Min(int32(V),N-2),K=J*N+I;
            auto L=[](double A,double B,double F){return F<1.e-7?A:F>1.-1.e-7?B:A+(B-A)*F;};
            return L(L(Read(K),Read(K+1),U-I),L(Read(K+N),Read(K+N+1),U-I),V-J);
        };
        const int32 OX=Section%TileWidth*Step,OY=Section/TileWidth*Step;
        const double Spacing=RegionSize*100./(GridN-1),Half=RegionSize*50.;
        double Offset=Relief.Offset;
        if(!Relief.Anchored){
            TArray<double> Differences;
            for(int32 Y=1;Y<Step;Y+=2)for(int32 X=1;X<Step;X+=2){
                double DZ=Datum[(OY+Y)*GridN+OX+X]-Sample(X,Y);
                if(FMath::IsFinite(DZ)&&FMath::Abs(DZ)<160.)Differences.Add(DZ);
            }
            if(Differences.Num()<10)return {};
            Differences.Sort();Offset=Differences[Differences.Num()/2];
        }
        TArray<int32> Levels;Levels.Init(1,Step*Step);
        const int32 Finest=FMath::Clamp(FMath::RoundUpToPowerOfTwo(uint32(FMath::Max(2,FMath::CeilToInt32(Spacing/(100.*Relief.Pitch))))),2u,64u);
        auto Dense=[&](int32 X,int32 Y){
            const double D=FVector2D::Distance(Focus,FVector2D(Half-(OY+Y+.5)*Spacing,(OX+X+.5)*Spacing-Half));
            if(D<6200.)return Finest;
            if(D<10500.)return FMath::Min(Finest,32);
            if(D<22600.)return FMath::Min(Finest,8);
            if(D<39800.)return FMath::Min(Finest,4);
            if(!Relief.Anchored&&D<67000.)return 2;
            return 1;
        };
        // Shared boundaries use the coarser neighbour's tessellation, with
        // full road, sidewalk and rail cells taking precedence on every edge.
        // Localize tunnel-cut exclusions to affected cells instead of disabling
        // high-resolution relief for the entire tile.
        auto InTunnelCut=[&](const FIntPoint& Key){
            if(VerifiedTunnelCuts.IsEmpty())return false;
            const double CellMidX=Half-(Key.Y+.5)*Spacing,CellMidY=(Key.X+.5)*Spacing-Half;
            for(const auto& R:VerifiedTunnelCuts){
                const double Margin=R.length+R.half+Spacing*1.5;
                if(FMath::Abs(CellMidX-R.x)<=Margin&&FMath::Abs(CellMidY-R.y)<=Margin)return true;
            }
            return false;
        };
        for(int32 Y=0;Y<Step;++Y)for(int32 X=0;X<Step;++X){
            const FIntPoint Key(OX+X,OY+Y);
            if(!Cells.Contains(Key)&&!InTunnelCut(Key))Levels[Y*Step+X]=Dense(X,Y);
        }
        auto Output=MakeShared<NRFormation::FCells>();
        for(int32 Y=0;Y<Step;++Y)for(int32 X=0;X<Step;++X){
            const int32 D=Levels[Y*Step+X];if(D<=1)continue;
            const FIntPoint Key(OX+X,OY+Y);const int32 Base=Key.Y*GridN+Key.X;
            const double H=Datum[Base],R=Datum[Base+1],S=Datum[Base+GridN],B=Datum[Base+GridN+1];
            auto At=[&](double U,double V){
                const double A=U+V<=1.?H+(R-H)*U+(S-H)*V:B+(S-B)*(1.-U)+(R-B)*(1.-V);
                const double Cut=Sample(X+U,Y+V)+Offset;
                if(!FMath::IsFinite(Cut)||Cut< -8000.||Cut>9500.)return (A-ReferenceHeight)*100.;
                double F=FMath::Min(FMath::Min(X+U,Y+V),FMath::Min(Step-X-U,Step-Y-V));
                if(Cells.Contains(Key+FIntPoint(-1,0)))F=FMath::Min(F,U);
                if(Cells.Contains(Key+FIntPoint(1,0)))F=FMath::Min(F,1.-U);
                if(Cells.Contains(Key+FIntPoint(0,-1)))F=FMath::Min(F,V);
                if(Cells.Contains(Key+FIntPoint(0,1)))F=FMath::Min(F,1.-V);
                const double T=FMath::Clamp(F,0.,1.);
                const double Delta=FMath::Clamp(Cut-A,-Spacing*.0075,Spacing*.0075);
                return (A-ReferenceHeight+T*T*(3.-2.*T)*Delta)*100.;
            };
            NRFormation::FCell Cell;Cell.N=D;Cell.FarN=1;Cell.Z.SetNumUninitialized((D+1)*(D+1));
            for(int32 J=0;J<=D;++J)for(int32 I=0;I<=D;++I){
                const double U=double(I)/D,V=double(J)/D;
                double Z=At(U,V);
                auto Edge=[&](int32 DX,int32 DY,double Alpha){
                    const int32 NX=X+DX,NY=Y+DY;
                    if(const auto* Grade=Cells.Find(Key+FIntPoint(DX,DY)))return Grade->At(U-DX,V-DY);
                    const int32 Divide=NX>=0&&NY>=0&&NX<Step&&NY<Step?Levels[NY*Step+NX]:1;
                    if(Divide>=D)return Z;
                    if(Divide==1){
                        const double A=DX?(DX<0?H:R):(DY<0?H:S),C=DX?(DX<0?S:B):(DY<0?R:B);
                        return (FMath::Lerp(A,C,Alpha)-ReferenceHeight)*100.;
                    }
                    const double L=FMath::FloorToDouble(Alpha*Divide)/Divide,M=FMath::Min(1.,L+1./Divide);
                    return FMath::Lerp(DX?At(U,L):At(L,V),DX?At(U,M):At(M,V),(Alpha-L)*Divide);
                };
                if(I==0||I==D)Z=Edge(I?1:-1,0,V);
                if(J==0||J==D)Z=Edge(0,J?1:-1,U);
                // An edge touching a road cell's corner must meet that exact
                // corner even if its orthogonal neighbour is a plain DEM.
                if((I==0||I==D)&&(J==0||J==D)){
                    for(const int32 DX:{0,I?1:-1})for(const int32 DY:{0,J?1:-1})
                        if(auto* Grade=Cells.Find(Key+FIntPoint(DX,DY)))Z=Grade->At(U-DX,V-DY);
                }
                Cell.Z[J*(D+1)+I]=float(Z);
            }
            Output->Add(Key,MoveTemp(Cell));
        }
        return Output;
    }
