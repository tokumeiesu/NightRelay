    // Build each hall section between adjacent rail samples. Walls, ceiling
    // and the stair cut use the same solids. Trim pieces never carry a rider.
    void Concourse(const NRTransportRail::FPlatform& H,NRRoadRuntime::FBatch& Batch){
        using NRRoadRuntime::Beam;
        using NRRoadRuntime::Panel;
        const auto Up=FVector::UpVector;
        const double Half=H.Width*.5,Back=Half+222.;
        const FLinearColor Tile(.355f,.372f,.379f),Teal(.03f,.289f,.307f),Lip(.87f,.56f,.048f),
            Slate(.085f,.105f,.139f),Light(.79f,.86f,.81f),Edge(.57f,.584f,.61f),Wall(.258f,.283f,.298f);
        auto& Net=Graph.Railway;
        const int32 Id=int32(&H-Net.Platforms.GetData());
        NRTransportRail::FNetwork Entries;
        auto Mouth=[&](FVector P,FVector Q,double HalfGap,double Head){
            const auto F=(Q-P).GetSafeNormal2D();
            if(F.IsNearlyZero())return;
            const auto W=FVector::CrossProduct(Up,F)*HalfGap;
            Entries.Aperture(P-F*12.,Q+F*16.,W,W,-45.,Head);
        };
        for(auto It=AccessRuns.CreateConstKeyIterator(Id);It;++It){
            const auto& Way=It.Value();
            Mouth(Way.Entry,Way.Foot,119.,318.);
            Mouth(Way.Foot,Way.Landing+(Way.Landing-Way.Foot).GetSafeNormal2D()*124.,130.,318.);
            Mouth(Way.Landing,Way.Goal,119.,314.);
        }
        // The same half-space clipping works on a vertical face. XY area
        // would wrongly discard all remaining wall panels at an entrance.
        auto Lining=[&](FVector A,FVector B,FVector C,FVector D,FLinearColor Colour,bool Reverse){
            auto& Mesh=Batch.Barrier;
            const auto Along=(B-A).GetSafeNormal();
            auto N=FVector::CrossProduct(Along,D-A).GetSafeNormal();
            if(N.IsNearlyZero())return;
            if(Reverse)N=-N;
            std::vector<NRTunnel::Poly> Faces(1);
            const auto Other=FVector::CrossProduct(N,Along);
            for(const auto P:{A,B,C,D})
                Faces[0].push_back({P.X,P.Y,P.Z,((P-A)|Along)*.01,((P-A)|Other)*.01});
            for(const auto& Hole:Entries.Cuts){
                std::vector<NRTunnel::Poly> Rest;
                for(const auto& Part:Faces)Hole.subtract(Part,Rest,true);
                Faces=std::move(Rest);
                if(Faces.empty())return;
            }
            for(const auto& Part:Faces){
                if(Part.size()<3)continue;
                const int32 Base=Mesh.V.Num();
                for(const auto& P:Part)Mesh.Vertex({P.x,P.y,P.z},N,{P.u,P.v},Colour,Along);
                for(int32 J=Base+2;J<Mesh.V.Num();++J){
                    if(FVector::CrossProduct(Mesh.V[J-1]-Mesh.V[Base],Mesh.V[J]-Mesh.V[Base]).SizeSquared()<.01)continue;
                    if(Reverse)Mesh.I.Append({Base,J-1,J});else Mesh.I.Append({Base,J,J-1});
                }
            }
        };
        const double RoofZ=384.;
        for(int32 I=1;I<H.Curve.Num();++I){
            const auto& L=H.Curve[I-1];const auto& R=H.Curve[I];
            const auto A=L.Center-L.Out*Half,B=R.Center-R.Out*Half;
            const auto C=R.Center+R.Out*Back,D=L.Center+L.Out*Back;
            const auto Lift=Up*RoofZ;
            Panel(Batch.Concrete,A,B,C,D,Tile);
            Panel(Batch.Barrier,A-Up*128.,B-Up*128.,B,A,Wall);
            Panel(Batch.Trim,A-Up*128.,B-Up*128.,C-Up*128.,D-Up*128.,Slate,true);
            const auto Stripe=[&](double Lo,double Hi,double Offset,FLinearColor Tint){
                const auto U=A+Up*Offset,V=B+Up*Offset;
                Panel(Batch.Trim,U+L.Out*Lo,V+R.Out*Lo,V+R.Out*Hi,U+L.Out*Hi,Tint);
            };
            Stripe(4.,13.,1.4,Edge);Stripe(31.,59.,1.5,Lip);
            const FVector P=L.Center+L.Out*111.,Q=R.Center+R.Out*111.;
            Net.Floor(P,Q,Half+111.);
            Net.Aperture(P,Q,L.Out*(Half+113.),R.Out*(Half+113.),-139.,RoofZ+19.,false);
            // Extend the ceiling into the running tunnel crown. Its edge
            // stays above the loading gauge even at a curved platform.
            const auto Front0=A-L.Out*115.+Lift,Front1=B-R.Out*115.+Lift;
            Lining(Front0,Front1,C+Lift,D+Lift,Slate,true);
            Lining(D-Up*30.,C-Up*30.,C+Lift,D+Lift,Wall,false);
            Lining(D-L.Out*1.2+Up*151.,C-R.Out*1.2+Up*151.,C-R.Out*1.2+Up*170.,D-L.Out*1.2+Up*170.,Teal,false);
            if(I==1)Lining(A-Up*21.,D-Up*21.,D+Lift,A+Lift,Wall,false);
            if(I+1==H.Curve.Num())Lining(B-Up*21.,C-Up*21.,C+Lift,B+Lift,Wall,true);
        }
        const auto Free=[&](FVector P,double Pad){
            for(const auto& Cut:Entries.Cuts)
                if(Cut.overlaps(P.X-Pad,P.Y-Pad,P.X+Pad,P.Y+Pad))return false;
            return true;
        };
        for(double K=-H.Half+230.;K<H.Half-180.;K+=610.){
            const auto Row=H.Section(K);
            const auto A=Row.Center,W=Row.Out,F=FVector::CrossProduct(W,Up);
            if(Free(A,139.)){
                Beam(Batch.Trim,A-F*126.+Up*375.,A+F*126.+Up*375.,W*9.,9.,Light,true);
                Beam(Batch.Trim,A-F*125.+Up*374.,A+F*125.+Up*374.,W*4.,1.5,Edge);
            }
            const auto Column=A+W*(Half-41.);
            if(!Free(Column,108.))continue;
            Beam(Batch.Barrier,Column-F*16.,Column+F*16.,W*16.,384.,Edge,true);
            Beam(Batch.Trim,Column-F*17.+Up*161.,Column+F*17.+Up*161.,W*17.,23.,Teal,true);
            if(FMath::Abs(K)<320.||K+450.>H.Half)continue;
            const auto Seat=H.At(K+247.,Half-46.);
            if(!Free(Seat,136.))continue;
            Beam(Batch.Trim,Seat-F*95.+Up*40.,Seat+F*95.+Up*40.,W*22.,7.,Teal,true);
            Beam(Batch.Trim,Seat-F*95.+W*20.+Up*47.,Seat+F*95.+W*20.+Up*47.,W*4.,35.,Teal,true);
            for(double Offset:{-68.,68.})Beam(Batch.Trim,Seat+F*(Offset-3.),Seat+F*(Offset+3.),W*15.,40.,Slate,true);
        }
    }
