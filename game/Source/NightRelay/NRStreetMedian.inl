// Unified real-time corridor infill between closely spaced, nearly parallel
// carriageways at street level (flush seam, raised median, or full-width tram reservation).
auto StreetFlow=[&](const FVector2D& At,const FVector2D& Heading){
    int Result=0;double Best=330.;
    if(const auto* List=S.Spatial.Find(CellOf(At)))for(int32 I:*List){
        const auto& O=S.Shapes[I];if(O.Kind!=EStop::Traffic)continue;
        const double Delta=Distance(At,O.A,O.B);
        const double Dot=FVector2D::DotProduct((O.B-O.A).GetSafeNormal(),Heading);
        if(Delta<Best&&FMath::Abs(Dot)>.87){Best=Delta;Result=Dot>0.?1:-1;}
    }
    return Result;
};
auto GreenMedian=[&](const FVector& At,const FVector& Tangent,double Half){
    const FVector2D P(At);
    if(const auto* List=S.Spatial.Find(CellOf(P)))for(int32 I:*List){
        const auto& O=S.Shapes[I];
        if(O.Kind==EStop::Tree&&Distance(P,O.A,O.B)<Half+18.)return true;
        if(O.Kind==EStop::Green&&(O.Section==-2?S.ContainsParcel(O,P,5.):Distance(P,O.A,O.B)<Half+24.))return true;
    }
    const double Span=RegionSize*100./TileWidth;
    for(const auto& Tile:PhotoTiles){
        const int32 Side=Tile.GreenSide;
        if(!Tile.GreenBits.IsValid()||Side<1||Span/Side>150.)continue;
        const auto D=P-Tile.Center;
        if(FMath::Max(FMath::Abs(D.X),FMath::Abs(D.Y))>=Span*.5)continue;
        int Green=0,Total=0;
        for(int I=-4;I<=4;++I)for(double Offset:{-.46,0.,.46}){
            const auto Q=D+FVector2D(Tangent)*double(I*84)+FVector2D(-Tangent.Y,Tangent.X)*(Half*Offset);
            const int X=FMath::FloorToInt((.5+Q.Y/Span)*Side),Y=FMath::FloorToInt((.5-Q.X/Span)*Side);
            if(X<0||X>=Side||Y<0||Y>=Side)continue;
            const int J=Y*Side+X;
            if((*Tile.GreenBits)[J>>3]&(1u<<(J&7)))++Green;
            ++Total;
        }
        if(Total>8&&Green*10>=Total*4)return true;
    }
    return false;
};
auto Median=[&](const FActiveStreets::FJob& MedianJob,const FVector& L,const FVector& H,
                const FVector& Along,const FVector& Out,bool Fork,double D){
    const auto& R=MedianJob.Road;
    if(R.Deck||R.Tube||R.Width<3.6||CorridorGraph.OwnsRow(R.SourceKey))return false;
    const FVector2D P((L+H)*.5),Axis(Along),Normal(Out);
    const auto Dot=[](const FVector2D& A,const FVector2D& B){return FVector2D::DotProduct(A,B);};
    int32 Pair=INDEX_NONE;
    double Gap=NRRoadCorridor::MaxGapCm;
    const auto Find=[&](const FVector2D& Test){
        const auto* List=S.Spatial.Find(CellOf(Test));if(!List)return;
        for(int32 I:*List){
            const auto& O=S.Shapes[I];
            if((O.Kind!=EStop::Way&&!(O.Kind==EStop::Deck&&O.bLowDeck))||(O.Section==MedianJob.Section&&O.Row==MedianJob.Row)||O.Radius<165.)continue;
            double CandGap=0.,CandCC=0.;
            if(NRRoadCorridor::ComputeParallelGap(P,Axis,Normal,R.Width*50.,O.A,O.B,O.Radius-5.,CandGap,CandCC)&&CandGap<Gap){
                Gap=CandGap;Pair=I;
            }
        }
    };
    Find(P);Find(P+Normal*520.);Find(P+Normal*1150.);Find(P+Normal*1850.);
    if(Pair==INDEX_NONE)return false;
    const auto& Opp=S.Shapes[Pair];
    const double Lane=Opp.Radius-5.;
    const int AFlow=StreetFlow(P-Normal*(R.Width*50.),Axis);
    const int BFlow=StreetFlow(P+Normal*(FMath::Max(0.,Gap)+Lane),Axis);
    if(AFlow&&BFlow&&AFlow==BFlow)return false;
    const bool Confirmed=AFlow!=0&&BFlow!=0;
    const bool bBoulevard=R.Avenue||R.Fast||Opp.Express;
    if(!NRRoadCorridor::IsCompatiblePair(R.Width,Lane*.02,R.Fast,Opp.Express,R.Avenue,bBoulevard,Confirmed))return false;
    const auto Cross=(Opp.B-Opp.A).GetSafeNormal();
    const auto Toward=FVector2D(-Cross.Y,Cross.X)*(Dot(Axis,Cross)>0.?1.:-1.);
    auto Other=[&](FVector A){
        const double W=(Dot(Opp.A-FVector2D(A),Toward)-Lane)/FMath::Max(.75,Dot(Normal,Toward));
        FVector B=A+Out*FMath::Clamp(W,1.,NRRoadCorridor::MaxGapCm+80.);
        double SampleZ=0.,EdgeGap=0.;
        if(S.Pavement.Sample(FVector2D(B),45.,SampleZ,EdgeGap)&&EdgeGap<35.)B.Z=SampleZ;
        else B.Z=Terrain(FVector2D(B))+5.+Lane*.0032;
        return B;
    };
    const auto E=Other(L),F=Other(H);
    const auto A=(L+E)*.5,B=(H+F)*.5,M=(A+B)*.5;
    // Weld ground TramBed seamlessly right up to bridge abutments at matching elevation.
    if(Opp.Kind==EStop::Deck&&FMath::Abs(E.Z-L.Z)>160.)return true;
    if(FMath::Abs(E.Z-L.Z)>180.||FMath::Abs(F.Z-H.Z)>180.||FMath::Abs(M.Z-(L.Z+H.Z)*.5)>190.)return true;
    const double Half=FMath::Min(FVector::Dist2D(L,E),FVector::Dist2D(H,F))*.5;
    // Keep the path across both carriageways open. A mapped crossing can
    // end on either kerb of this median, with no separate footway segment.
    bool Open=Fork||S.Flow.CrossingOver(A,B,Half+52.);
    bool HasTram=false;
    for(double K:{.04,.25,.5,.75,.96}){
        const FVector Mid=FMath::Lerp(A,B,K);
        const FVector2D At(Mid);
        // The raw ways can be offset from a fused carriageway. Never
        // overlay that lane with a new planter, railing, or asphalt seam.
        if(CorridorGraph.Driving.Occupied(At,Mid.Z,-9.,129.))return true;
        if(const auto* List=S.Spatial.Find(CellOf(At)))for(int32 I:*List){
            const auto& O=S.Shapes[I];
            if(I==Pair||(O.Section==MedianJob.Section&&O.Row==MedianJob.Row))continue;
            if(O.Kind==EStop::Building){
                if(FBox2D(O.A,O.B).ExpandBy(FMath::Max(15.,Half-10.)).IsInsideOrOn(At))return false;
            }else if(O.Section==-2){
                if(O.Kind==EStop::Private&&S.ContainsParcel(O,At,Half))return false;
            }else if(O.Kind==EStop::Water||O.Kind==EStop::Private){
                if(Distance(At,O.A,O.B)<O.Radius+Half)return false;
            }else if(O.Kind==EStop::Track&&O.Tram){
                if(Distance(At,O.A,O.B)<Half+125.&&FMath::Abs(Dot((O.B-O.A).GetSafeNormal(),Axis))>=.85)HasTram=true;
            }else if(O.Kind==EStop::Way||O.Kind==EStop::Walk){
                if(Distance(At,O.A,O.B)>O.Radius+Half+45.)continue;
                if(FMath::Abs(Dot((O.B-O.A).GetSafeNormal(),Axis))<.87)Open=true;
                else if(Distance(At,O.A,O.B)<O.Radius-12.)return false;
            }else if(O.Kind==EStop::Crossing&&Distance(At,O.A,O.B)<Half+185.)Open=true;
        }
    }
    // Choose ownership in world coordinates even if the far way is reversed.
    if(FMath::Abs(Out.X)>.5?Out.X<0.:Out.Y<0.)return true;
    auto& Mesh=S.Divider;
    auto Top=[&](FVector X,FVector Y,FVector Z,FVector W,FLinearColor C){
        Panel(Mesh,X,Y,Z,W,C,FVector::CrossProduct(Y-X,W-X).Z<0.);
    };
    auto AsphaltFill=[&](FVector X,FVector Y,FVector Z,FVector W){
        auto& RoadFill=S.Yard;
        const FVector Tan=(Y-X).GetSafeNormal();
        if(Tan.IsNearlyZero())return;
        const FVector N=(FVector::CrossProduct(Y-X,W-X).Z<0.?-FVector::CrossProduct(Y-X,W-X):FVector::CrossProduct(Y-X,W-X)).GetSafeNormal();
        if(N.IsNearlyZero())return;
        const int32 K=RoadFill.V.Num();
        const double U=(Y-X).Size()*.01,V=(W-X).Size()*.01;
        const FLinearColor BlankAsphalt(0.f,0.f,float(FMath::Clamp(Half*.02+6.,4.,24.)/32.),1.f);
        RoadFill.Vertex(X,N,{0,0},BlankAsphalt,Tan);
        RoadFill.Vertex(Y,N,{U,0},BlankAsphalt,Tan);
        RoadFill.Vertex(Z,N,{U,V},BlankAsphalt,Tan);
        RoadFill.Vertex(W,N,{0,V},BlankAsphalt,Tan);
        if(FVector::CrossProduct(Y-X,W-X).Z<0.)RoadFill.I.Append({K,K+1,K+2,K,K+2,K+3});
        else RoadFill.I.Append({K,K+2,K+1,K,K+3,K+2});
    };
    const auto Lift=Up*.25;
    // Alpha=1.0f selects smooth poured dark concrete in M_NRStreetKit (never .98f which triggers 0.4x0.2m paver blocks).
    const FLinearColor Tar(.054f,.055f,.058f,1.0f),TramBed(.11f,.11f,.115f,1.0f),Line(.648f,.661f,.614f,1.0f);
    const auto Kind=NRRoadCorridor::ClassifyInfill(Half*2.,HasTram,Open);
    const FVector Tuck=Out*42.; // Deep tuck under both inner curbs to leave zero dirt/grass slit on normal ground roads.
    if(Kind==NRRoadCorridor::EInfill::IntersectionFlush){
        if(HasTram)Top(L-Tuck-Up*1.2,H-Tuck-Up*1.2,F+Tuck-Up*1.2,E+Tuck-Up*1.2,TramBed);
        else AsphaltFill(L-Tuck+Lift,H-Tuck+Lift,F+Tuck+Lift,E+Tuck+Lift);
        return true;
    }
    if(Kind==NRRoadCorridor::EInfill::TramReservation){
        // Single unified paved tram reservation spanning edge-to-edge across
        // ALL parallel streetcar tracks between the twin carriageways.
        const int32 Segs=FMath::Clamp(FMath::CeilToInt(FVector::Dist2D(A,B)/350.),1,16);
        const auto TramLift=Up*.68;
        for(int32 K=0;K<Segs;++K){
            const double T0=double(K)/Segs,T1=double(K+1)/Segs;
            const FVector P0=FMath::Lerp(L,H,T0)-Tuck+TramLift;
            const FVector P1=FMath::Lerp(L,H,T1)-Tuck+TramLift;
            const FVector Q1=FMath::Lerp(E,F,T1)+Tuck+TramLift;
            const FVector Q0=FMath::Lerp(E,F,T0)+Tuck+TramLift;
            Top(P0,P1,Q1,Q0,TramBed);
        }
        // Subtle granite separator kerbs along both outer reservation edges.
        const FVector Right(-Along.Y,Along.X,0.);
        const double InSign=FVector::DotProduct(Out,Right)>0.?1.:-1.;
        const FVector InN=Right*InSign;
        if(Half>90.){
            Beam(Mesh,L+InN*14.-Up*10.,H+InN*14.-Up*10.,Right*10.,20.,Granite,true);
            Beam(Mesh,E-InN*14.-Up*10.,F-InN*14.-Up*10.,Right*10.,20.,Granite,true);
            Top(L+Up*1.4,H+Up*1.4,H+InN*12.+Up*1.4,L+InN*12.+Up*1.4,Line);
            Top(E-InN*12.+Up*1.4,F-InN*12.+Up*1.4,F+Up*1.4,E+Up*1.4,Line);
        }
        return true;
    }
    // Emit matching dark M_NRAsphalt across non-tram opposing road seams (zero pale glossy concrete strip).
    AsphaltFill(L-Tuck+Lift,H-Tuck+Lift,F+Tuck+Lift,E+Tuck+Lift);
    if(Kind==NRRoadCorridor::EInfill::FlushSeam||Half<18.||(!Confirmed&&!bBoulevard&&Half<33.))return true;
    const bool Planted=Half>55.&&GreenMedian(M,Along,Half);
    // Keep narrow non-planted seams (< 300 cm total gap) completely flat asphalt with NO pale concrete wedge or bollards.
    if(!Planted&&Half*2.<300.)return true;
    const double Raised=Planted?FMath::Min(Half-11.,240.):FMath::Min(42.,Half-4.);
    const FVector Right(-Along.Y,Along.X,0.);
    const double Length=FVector::Dist2D(A,B);
    // Drop median kerb skirt 20 cm below surface so slopes never expose an air gap underneath.
    Beam(Mesh,A-Up*20.,B-Up*20.,Right*Raised,36.,Granite,true);
    for(double Sign:{-1.,1.}){
        const auto N=Right*Sign;
        const auto In=N*(Raised-3.);
        Top(A+In+Up*16.2,B+In+Up*16.2,B+N*Raised+Up*14.,A+N*Raised+Up*14.,Slab);
        if(Half>32.){
            const FVector Start=Sign*FVector::DotProduct(Out,Right)>0.?E:FVector(L);
            const FVector End=Sign*FVector::DotProduct(Out,Right)>0.?F:FVector(H);
            const FVector X=Start+Up*1.35,Y=End+Up*1.35;
            Top(X,Y,Y-N*10.,X-N*10.,Line);
            if(!Planted&&Half>72.&&D<12800.){
                const int Marks=FMath::Max(1,FMath::RoundToInt(Length/95.));
                for(int J=0;J<Marks;++J){
                    const auto Hit=FMath::Lerp(A,B,(J+.5)/Marks)+Up*1.45;
                    const auto U=Hit+N*(Raised+7.)-Along*13.,V=Hit+N*(Half-9.)+Along*13.;
                    Top(U,V,V+Along*13.,U+Along*13.,Line);
                }
            }
        }
    }
    if(Planted){
        const double Width=Raised-10.;
        auto Crown=[&](FVector Base,double Angle){
            const double Height=47.+6.*FMath::Sin(Base.X*.011+Base.Y*.024);
            return Base+Right*(Width*FMath::Cos(Angle))+Up*(17.+Height*FMath::Pow(FMath::Max(0.,FMath::Sin(Angle)),.50));
        };
        const int Count=D<9200.?8:4;
        for(int J=0;J<Count;++J){
            const double T0=UE_DOUBLE_PI*J/Count,T1=UE_DOUBLE_PI*(J+1)/Count;
            const FLinearColor Green(.068f,.132f,.023f,.4f);
            auto Tone=Green*float(.74+.28*FMath::Sin(T1)+.08*FMath::Sin(A.X*.045+J));Tone.A=.4f;
            Top(Crown(A,T0),Crown(B,T0),Crown(B,T1),Crown(A,T1),Tone);
        }
    }else{
        const auto X=A+Up*16.,Y=B+Up*16.;
        Beam(Mesh,X+Up*74.,Y+Up*74.,Right*3.,5.,Powder);
        Beam(Mesh,X+Up*9.,Y+Up*9.,Right*1.8,3.,Powder);
        Post(Mesh,X,4.5,83.,.95,Powder);
        Post(Mesh,X+Up*83.,4.6,3.5,1.,Reflector);
        if(D<12400.){
            const int Bars=FMath::Clamp(FMath::RoundToInt(Length/(D<6900.?14.:25.)),1,28);
            for(int J=1;J<Bars;++J){
                const auto Base=FMath::Lerp(X,Y,double(J)/Bars)+Up*11.;
                const auto U=Along*1.1,V=Up*64.;
                Panel(Mesh,Base-U,Base+U,Base+U+V,Base-U+V,Powder);
                Panel(Mesh,Base+U,Base-U,Base-U+V,Base+U+V,Powder);
            }
        }
    }
    return true;
};
