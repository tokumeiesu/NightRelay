// Camera looking at a sign sees -S to its right. A single convex perimeter
// supplies the printed fan, rolled edge and metal back. This avoids white
// corners, mirrored arrows, and separate actors/texture allocations per decal.
FNRMeshData Printed[2];
auto PrintedFace=[&](const FPostedPlate& P,const FVector& C,const FVector& Face,const FVector& Side){
    TArray<FVector2D,TInlineAllocator<36>> Rim;
    auto Corner=[&](double X,double Y){Rim.Emplace(X,Y);};
    auto Arc=[&](double X,double Y,double RX,double RY,double Start,double End,int32 N){
        for(int32 J=0;J<=N;++J){
            const double A=Start+(End-Start)*J/N;Corner(X+RX*FMath::Cos(A),Y+RY*FMath::Sin(A));
        }
    };
    switch(P.Outline){
    case 1:for(int32 J=0;J<32;++J){const double A=2.*PI*J/32.;Corner(.5+.497*FMath::Cos(A),.5+.497*FMath::Sin(A));}break;
    case 2:Corner(.5,.003);Corner(.997,.5);Corner(.5,.997);Corner(.003,.5);break;
    case 3:Corner(.05,0.);Corner(.95,0.);Corner(1.,.05);Corner(.53,.97);Corner(.5,1.);Corner(.47,.97);Corner(0.,.05);break;
    case 4:Corner(.47,.015);Corner(.53,.015);Corner(.99,.72);Corner(.99,1.);Corner(.01,1.);Corner(.01,.72);break;
    case 5:Corner(.21,.01);Corner(.79,.01);Corner(.93,.06);Corner(.997,.23);Corner(.96,.42);
        Corner(.70,.87);Corner(.58,.98);Corner(.5,.997);Corner(.42,.98);Corner(.30,.87);Corner(.04,.42);Corner(.003,.23);Corner(.07,.06);break;
    case 6:case 7:case 8:{
        const double U=FMath::Min(.17,.28*P.Height/P.Width);
        Corner(P.Outline==7?0.:U,0.);Corner(P.Outline==8?1.:1.-U,0.);Corner(1.,.5);
        Corner(P.Outline==8?1.:1.-U,1.);Corner(P.Outline==7?0.:U,1.);Corner(0.,.5);break;
    }
    case 9:Corner(.5,0.);Corner(.99,.09);Corner(.99,.91);Corner(.5,1.);Corner(.01,.91);Corner(.01,.09);break;
    case 10:Arc(.88,.5,.12,.496,-.5*PI,.5*PI,12);Arc(.12,.5,.12,.496,.5*PI,1.5*PI,12);break;
    case 11:Corner(.01,.01);Corner(.99,.01);Arc(.5,.61,.49,.39,0.,PI,12);break;
    default:{
        const double RX=FMath::Min(.05,2.3/P.Width),RY=FMath::Min(.09,2.3/P.Height);
        Arc(RX,RY,RX,RY,PI,1.5*PI,3);Arc(1.-RX,RY,RX,RY,-.5*PI,0.,3);
        Arc(1.-RX,1.-RY,RX,RY,0.,.5*PI,3);Arc(RX,1.-RY,RX,RY,.5*PI,PI,3);break;
    }}
    auto At=[&](FVector2D V){return C+Side*((.5-V.X)*P.Width)+Up*((.5-V.Y)*P.Height);};
    auto& InkMesh=Printed[P.Sheet];
    auto Add=[&](FVector2D V){
        FVector2D UV(FMath::Lerp(P.UV.X,P.UV.Z,P.bMirror?1.-V.X:V.X),FMath::Lerp(P.UV.Y,P.UV.W,V.Y));
        InkMesh.Vertex(At(V),Face,UV,FLinearColor::White,-Side);
    };
    const int32 Front=InkMesh.V.Num(),Back=Data.V.Num();
    Add(FVector2D(.5,.5));const FVector Depth=Face*1.7;
    Data.Vertex(C-Depth,-Face,FVector2D::ZeroVector,Steel,Side);
    for(const auto& V:Rim){Add(V);Data.Vertex(At(V)-Depth,-Face,V,Steel,Side);}
    for(int32 J=0;J<Rim.Num();++J){
        const int32 Next=(J+1)%Rim.Num();
        InkMesh.I.Append({Front,Front+1+Next,Front+1+J});Data.I.Append({Back,Back+1+J,Back+1+Next});
        const FVector U=At(Rim[J]),V=At(Rim[Next]);Quad(U,U-Depth,V-Depth,V,Anodized);
    }
    ++RoadFixtureParts;
};
auto DrawPostedPlate=[&](const FPostedPlate& P,const FVector& C,const FVector& Face,const FVector& Side){
    if(P.Sheet>=0&&P.Sheet<2){PrintedFace(P,C,Face,Side);return;}
    const FLinearColor Red(.67f,.007f,.012f);
    const FColor BlueText(6,64,127);
    if(P.Layout==TEXT("limit")||P.Layout==TEXT("parking")){
        const bool Ban=P.Layout==TEXT("parking"),Grade=P.Legend.EndsWith(TEXT("%"));
        if(Grade){
            Plate(C,Side,4,68.,68.,0.,Graphite);
            Plate(C+Face*.5,Side,4,64.,64.,0.,FLinearColor(.95f,.65f,.035f));
            Letter(C+Face*1.1+Up*4.,Face,P.Legend,36.,14.,FColor::Black);
            const FVector Rise=(Side*(P.Key==TEXT("212-3")?-1.:1.)+Up*.24).GetSafeNormal();
            BoardArrow(C+Face*1.3-Up*10.-Rise*16.,Face,Rise,32.,2.7,Graphite);return;
        }
        Plate(C,Side,32,61.,61.,0.,Red);Plate(C+Face*.5,Side,32,47.,47.,0.,Ban?Enamel:Porcelain);
        if(Ban){
            for(int32 J=0;J<(P.Key==TEXT("315")?2:1);++J){
                const auto D=Side*17.+Up*(J?-17.:17.),R=(Side*(J?-1.:1.)-Up)*1.94;
                const FVector O=C+Face*1.2;Quad(O-D-R,O+D-R,O+D+R,O-D+R,Red);
            }
            if(!P.Legend.IsEmpty())Letter(C+Face*2.+Up*25.,Face,P.Legend,24.,5.);
        }else{
            Letter(C+Face*1.5,Face,P.Legend,39.,P.Legend.Len()<4?23.:16.,BlueText);
            if(P.Key==TEXT("324"))Piece(C+Face*1.-Up*14.,Face,Side,.4,25.,1.7,Enamel);
            if(P.Key==TEXT("321")||P.Key==TEXT("322")){
                const FVector Axis=P.Key==TEXT("321")?Up:Side;
                for(double H:{-1.,1.})BoardArrow(C+Face*1.2+Axis*(H*23.),Face,-Axis*H,6.,1.9,Enamel);
            }
        }
        return;
    }
    const double W=P.Width,H=P.Height;
    if(P.Layout==TEXT("lanes")){
        // Side points to the left as seen by the approaching driver.
        const int32 Slots=P.Legend.Len();
        if(Slots<2||Slots>6)return;
        BoardFace(C,Face,W,H,Enamel);
        const double Pitch=(W-9.)/Slots;
        const double StrokeW=FMath::Clamp(Pitch*.105,1.85,3.35);
        const FVector Center=C+Face*1.2;
        const auto Line=[&](FVector A,FVector B,double WidthCm){
            const auto N=FVector::CrossProduct(Face,(B-A).GetSafeNormal())*(WidthCm*.5);
            NRRoadRuntime::Panel(EnamelFaces,A-N,B-N,B+N,A+N,Porcelain);
        };
        for(int32 J=0;J<=Slots;++J){
            const auto Boundary=Center+Side*((Slots*.5-J)*Pitch);
            for(int32 I=0;I<5;++I){
                const auto Begin=Boundary+Up*(I*12.5-28.);
                Line(Begin,Begin+Up*5.9,1.32);
            }
        }
        for(int32 J=0;J<Slots;++J){
            const int32 Mask=P.Legend[J]-'0';
            const auto O=Center+Side*((Slots*.5-J-.5)*Pitch);
            const double Tail=(Mask&1)&&!(Mask&6)?-.18:(Mask&4)&&!(Mask&3)?.18:0.;
            const auto Origin=O+Side*(Tail*Pitch);
            if(Mask&2)BoardArrow(Origin-Up*24.,Face,Up,50.,StrokeW,Porcelain);
            else Line(Origin-Up*24.,Origin+Up*7.,StrokeW);
            for(int32 Turn:{-1,1}){
                if(!(Mask&(Turn>0?1:4)))continue;
                const auto Bent=Side*double(Turn);
                const auto Joint=Origin+Up*((Mask&2)?0.:6.);
                const double Reach=(.405-Tail*Turn)*Pitch;
                const double Thick=FMath::Min(StrokeW,Reach*.216);
                BoardArrow(Joint-Bent*.65,Face,Bent,Reach,Thick,Porcelain);
            }
        }
        return;
    }
    if(P.Layout==TEXT("supplement")){
        BoardFace(C,Face,W,H,Porcelain);Letter(C+Face*1.1,Face,P.Legend,W-6.,12.,FColor::Black);return;
    }
    if(P.Layout==TEXT("shield")){
        const bool Exp=P.Key.StartsWith(TEXT("118-3")),Pref=P.Key.StartsWith(TEXT("118-2"));
        if(Exp)BoardFace(C,Face,W,H,MotorGreen);
        else if(Pref){
            Plate(C,Side,6,W,H*1.12,0.,Porcelain);Plate(C+Face*.5,Side,6,W-4.,H*1.12-4.,0.,Enamel);
        }else{
            Plate(C,Side,3,W+6.,H,-PI*.5,Porcelain);Plate(C+Face*.5,Side,3,W,H-5.,-PI*.5,Enamel);
        }
        const FVector O=C+Face*1.8+Up*(Exp||Pref?0.:12.);
        Letter(O,Face,P.Legend,W*(Exp?.86:.65),Exp?31.:25.);
        if(!Exp)Letter(O+Up*17.,Face,Pref?TEXT("地方道"):TEXT("国 道"),W*.45,8.);
        return;
    }
    const bool Green=P.Tone==TEXT("green"),Name=P.Layout==TEXT("name")&&!Green;
    const bool Smart=P.Key.StartsWith(TEXT("SMART")),Off=(P.Key.StartsWith(TEXT("110"))||P.Key.StartsWith(TEXT("111"))||P.Key.StartsWith(TEXT("112"))||P.Key.StartsWith(TEXT("113")));
    const FLinearColor Base=Green?MotorGreen:Name?Porcelain:Enamel;
    const FColor TextColour=Name?BlueText:FColor::White;
    BoardFace(C,Face,W,H,Base);
    const FVector O=C+Face*2.;
    if(W<H){
        const int32 N=FMath::Min(P.Legend.Len(),9);const double Step=FMath::Min(29.,(H-10.)/FMath::Max(1,N));
        for(int32 J=0;J<N;++J)Letter(O+Up*(((N-1)*.5-J)*Step),Face,P.Legend.Mid(J,1),W-6.,Step*.88,TextColour);
        return;
    }
    const bool HasArrow=!P.Direction.IsEmpty()||Off;
    const bool Left=P.Direction==TEXT("left")||P.Direction==TEXT("slight_left")||(Off&&P.Direction.IsEmpty());
    const FVector Legend=O-Side*(HasArrow?W*.10:0.);
    const double L=W*(HasArrow?.70:.90);
    if(HasArrow){
        FVector D=Left?Side:P.Direction==TEXT("right")?-Side:Up;
        if(Off)D=(D+Up).GetSafeNormal();
        BoardArrow(O+Side*(W*.36)-D*23.,Face,D,46.,6.,Name?Enamel:Porcelain);
    }
    if(Smart){
        BoardFace(C+Face*8.+Up*(H*.36),Face,W*.98,H*.235,FLinearColor(.17f,.018f,.32f));
        Letter(C+Face*10.+Up*(H*.36),Face,TEXT("ETC 専用  ONLY"),W*.76,16.);
    }
    Letter(Legend+Up*(Smart?6.:H*.15),Face,P.Legend,L,H*.30,TextColour);
    if(!P.Translation.IsEmpty()&&P.Translation!=P.Legend)Letter(Legend-Up*(H*.125),Face,P.Translation,L,H*.135,TextColour);
    const FString Bottom=(P.Route==P.Legend?FString():P.Route)+(!P.Sub.IsEmpty()?FString(TEXT("  "))+P.Sub:FString());
    if(!Bottom.TrimStartAndEnd().IsEmpty())Letter(Legend-Up*(H*.337),Face,Bottom,L,H*.16,TextColour);
};
auto InstallPostedPlates=[&](const FRoadFixtureRow& Item,const FVector& G0,const FVector& Face,const FVector& Side,const TOptional<FVector>& RailCap){
    double Stack=0.,Span=0.;
    for(const auto& P:Item.Plates){Stack+=P.Height+4.;Span=FMath::Max(Span,P.Width);}
    double Top=FMath::Max(250.,Stack+175.);
    if(!UpperDeckClear(G0,Top+10.))return;
    if(RailCap.IsSet()){
        const auto Cap=RailCap.GetValue();
        const auto Outward=(G0-Cap).GetSafeNormal2D();
        const auto Jaw=Cap+Outward*10.-Up*22.;
        Piece(Cap+Up*2.,Face,Side,24.,21.,4.,Steel);
        Piece(Jaw+Up*11.,Face,Side,24.,4.,26.,Steel);
        Pipe(Cap+Up*4.,G0,4.5,Steel);
        Pipe(Jaw,G0-Outward*5.,3.4,Steel);
    }
    const double Offset=Span>135.?Span*.325:0.;
    for(int32 J=0;J<(Offset>0.?2:1);++J){
        const FVector Foot=G0+Side*(J?-Offset:Offset);
        Piece(Foot,Face,Side,19.,19.,6.,Steel);Pipe(Foot,Foot+Up*(Top-9.),Offset>0.?5.:3.65,Steel);
    }
    for(const auto& P:Item.Plates){
        DrawPostedPlate(P,G0+Up*(Top-P.Height*.5)+Face*7.,Face,Side);Top-=P.Height+4.;
    }
};
