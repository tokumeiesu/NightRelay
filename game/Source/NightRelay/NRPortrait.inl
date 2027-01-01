    // Near LOD uses the same joint, height and expression as the distant
    // mesh. Facial contours are interpolated before normals are computed.
    bool Detailed=true;
    int32 EyeStart=0,EyeEnd=0;
    double EyeOffset=3.;
    void FaceFrame(V Start,V End,double Wide,double Thick,C Colour){
        const V D=End-Start;if(D.IsNearlyZero())return;
        Block(Skull,(Start+End)*.5,{D.Size()+.04,Wide,Thick},Colour,D.Rotation());
    }
    void Lenses(C Iris){
        EyeStart=Rest.Num();
        for(double S:{-1.,1.}){
            const V Center(6.74,S*EyeOffset,-.055);
            constexpr int Steps=24;
            const int First=Rest.Num();
            for(int RingIndex=0;RingIndex<=10;RingIndex++){
                const double Rads[]={0.,.132,.16,.293,.367,.40,.422,.65,.91,1.2,1.56};
                const double Theta=Rads[RingIndex];
                for(int k=0;k<=Steps;k++){
                    const double Phi=k*2*UE_DOUBLE_PI/Steps;
                    const V Normal(FMath::Cos(Theta),FMath::Sin(Theta)*FMath::Cos(Phi),FMath::Sin(Theta)*FMath::Sin(Phi));
                    const V Position=Center+Normal*1.526;
                    const C Tint=RingIndex<=1?C(.002f,.002f,.002f):RingIndex<=4?Iris*float(.85+.24*FMath::Cos(3.64*k)):RingIndex==5?Iris*.4f:
                        C(.78f,.718f,.662f)*float(.79-.25*Normal.Z-.24*FMath::Abs(Normal.Y));
                    Vert(Skull,Position,Normal,V(0,-FMath::Sin(Phi),FMath::Cos(Phi)),Tint,k/double(Steps),Theta*.6);
                    if(RingIndex&&k){
                        const int H=First+RingIndex*(Steps+1)+k;
                        Faces.Append({H-Steps-2,H,H-1,H-Steps-2,H-Steps-1,H});
                    }
                }
            }
            Oval(Skull,{8.262,S*EyeOffset-.13,.085},{.031,.053,.048},C(.95f,.96f,1.f),7);
        }
        EyeEnd=Rest.Num();
    }
    void Head(int Seed,C Skin,C Hair,bool Police){
        using namespace NRPortraitData;
        if(!Detailed){DistantHead(Seed,Skin,Hair,Police);return;}
        FRandomStream Random(Seed*859+7489);
        const bool Woman=Seed>0&&(Seed%7==1||Seed%7==3||Seed%7==4);
        const bool Senior=Seed>0&&!Police&&Seed%5==2;
        const int Origin=(Seed/11)%3;
        const int A=Origin*4+(Woman?2:0)+(Senior?1:0);
        const int B=((Origin+1+(Seed/7)%2)%3)*4+(Woman?2:0)+(!Senior&&(Seed%4==1)?1:0);
        const double Blend=Seed==0?.24:Random.FRandRange(.08f,.52f);
        EyeOffset=FMath::Lerp(double(Eye[A]),double(Eye[B]),Blend)*.01;
        if(Senior)Hair=FMath::Lerp(Hair,C(.31f,.288f,.27f),.59f);
        const int Cut=Police?0:(Seed/9+Seed%4)%6;
        const bool LongHair=Woman&&(Cut!=2&&Cut!=5),Beard=!Woman&&!Police&&Seed%4==1;
        const double Bulk=Cut==2?.22:Cut==0?1.25:Cut==5?.73:1.61;
        const int First=Rest.Num();
        TArray<V> Points,NormalsByPoint;
        Points.Reserve(NRPortraitData::Count);NormalsByPoint.SetNumZeroed(NRPortraitData::Count);
        for(int I=0;I<NRPortraitData::Count;I++){
            auto Read=[&](int k){return FMath::Lerp(double(Shape[A][I*3+k]),double(Shape[B][I*3+k]),Blend)*.01;};
            V P(Read(0),Read(1),Read(2));
            // Blend the cropped source neck inside the animated collar. Its
            // bottom ring otherwise flares out in the rear shoulder camera.
            const double BlendNeck=FMath::SmoothStep(9.1,14.4,-P.Z)*(1.-FMath::SmoothStep(2.6,5.1,P.X));
            P.Y=FMath::Lerp(P.Y,FMath::Clamp(P.Y,-3.92,3.92),BlendNeck);
            P.X=FMath::Lerp(P.X,FMath::Clamp(P.X,-4.65,3.55),BlendNeck);
            Points.Add(P);
        }
        for(int I=0;I<Triangles*3;I+=3){
            const int L=Face[I],H=Face[I+1],J=Face[I+2];
            auto Fn=V::CrossProduct(Points[H]-Points[L],Points[J]-Points[L]);
            NormalsByPoint[L]+=Fn;NormalsByPoint[H]+=Fn;NormalsByPoint[J]+=Fn;
            Faces.Append({First+L,First+J,First+H});
        }
        const auto Zone=[](double H,double K){return float(FMath::Exp(-H*H-K*K));};
        const C Lip=Skin*C(1.06f,.53f,.58f),Warm=Skin*C(1.09f,.87f,.87f);
        const double BrowH=Woman?1.69:1.49;
        TArray<float> Cover;Cover.Reserve(Points.Num());
        for(int I=0;I<Points.Num();I++){
            const auto& P=Points[I];const double Y=FMath::Abs(P.Y);
            const V Normal=NormalsByPoint[I].GetSafeNormal();
            const auto U=V::CrossProduct(V::UpVector,Normal).GetSafeNormal(SMALL_NUMBER,V::RightVector);
            C Pigment=Skin;
            const double Xo=P.X-1.;
            if(P.X>3.5){
                const double DZ=Shape[0][I*3+2]*.01,DY=FMath::Abs(Shape[0][I*3+1]*.01);
                const double LX=Shape[0][I*3]*.01;
                Pigment=FMath::Lerp(Skin,Warm,Zone((P.Z+2.)/1.86,(Y-4.)/2.15));
                Pigment=FMath::Lerp(Pigment,Warm,Zone((P.Z+4.)/1.6,Y/1.7));
                if(LX>7.31&&DY<2.81){
                    const float Mid=float(DZ+7.32);
                    const float LipTint=Zone(Mid/.93,DY/2.49);
                    Pigment=FMath::Lerp(Pigment,Lip,FMath::Min(1.f,1.48f*LipTint));
                    Pigment*=1.f-.76f*Zone(Mid/.23,DY/2.4);
                }
                if(Y<1.56&&P.Z < -3.6&&P.Z> -5.6&&Normal.Z<-.5)Pigment*=.66f;
                Pigment*=1.f-.41f*Zone((P.Z-.22)/1.12,(Y-EyeOffset)/1.74);
                Pigment*=1.f-.38f*Zone((P.Z+.01)/.51,(Y-EyeOffset)/1.34);
                Pigment*=1.f-.29f*Zone((P.Z+5.24)/.54,Y/1.39);
                if(Beard&&P.Z<-4.25&&P.X>4.&&P.Z<-5.45+.33*Y){
                    Pigment=FMath::Lerp(Pigment,Hair,Zone((P.Z+10.)/4.72,Y/10.)*.74f);
                }
            }
            const double Hairline=FMath::Clamp(-2.74+Xo*.86+.38*FMath::Abs(P.Y)/6.,-8.3,5.42)+
                (Senior?1.57:0.)+FMath::Sin(P.Y*1.68)*.21;
            // Leave the outer helix visible, with a thin sideburn in front.
            const auto Pinna=FMath::SmoothStep(6.58,7.16,Y)*(1.-FMath::SmoothStep(1.4,2.86,P.Z))*
                (1.-FMath::SmoothStep(1.5,3.42,P.X))*FMath::SmoothStep(-5.4,-3.6,P.Z);
            const float Coverage=float(FMath::SmoothStep(Hairline-.52,Hairline+.4,P.Z)*(1.-Pinna));
            Cover.Add(Coverage);
            Pigment=FMath::Lerp(Pigment,Hair*.67f,Coverage);
            if(P.Z<-9.1)Pigment*=.79f;
            if(P.X<-3.8&&P.Z< -9.)Pigment*=.81f;
            Pigment*=.982f+.021f*Random.FRand();
            Vert(Skull,P,Normal,U,Pigment,P.Y*.04,P.Z*.04);
        }
        // Eyebrows follow the surface of the interpolated brow ridge.
        for(double S:{-1.,1.}){
            V Previous=V::ZeroVector;
            for(int h=0;h<=18;h++){
                const double U=h/18.,Y=S*(EyeOffset-1.79+U*3.94);
                const double Z=BrowH+.43*FMath::Sin(UE_DOUBLE_PI*U)-.61*U*U;
                double HitX=0.,Sum=0.;
                for(const auto& Point:Points){
                    if(Point.X<4.||FMath::Abs(Point.Y-Y)>1.19||FMath::Abs(Point.Z-Z)>1.1)continue;
                    const double Influence=Zone((Point.Y-Y)*2.4,(Point.Z-Z)*2.3);
                    HitX+=Point.X*Influence;Sum+=Influence;
                }
                const V At(Sum>0?HitX/Sum+.202:8.18,Y,Z);
                if(h)FaceFrame(Previous,At,.172,.11+(Woman?.26:.38)*(1.-U*U),Hair*.85f);
                Previous=At;
            }
        }
        Lenses(Seed%6==4?C(.051f,.121f,.138f):Seed%8==2?C(.113f,.136f,.052f):C(.065f,.028f,.015f));
        SkinPass=false;
        TArray<int32> Roots;Roots.Init(-1,Points.Num());
        for(int I=0;I<Points.Num();I++){
            if(Cover[I]<.05f)continue;
            auto P=Points[I];auto N=NormalsByPoint[I].GetSafeNormal();
            const double Top=FMath::SmoothStep(1.,10.,P.Z);
            double Lift=(.19+Bulk*Top+Top*.24*FMath::Sin(P.Y*2.48+P.X*.31))*Cover[I];
            P+=N*Lift;P.X+=.52*Top;P.Y+=Top*(Cut%2?-.72:1.14);
            if(LongHair&&P.Z < 5.19&&(P.X<-3.||FMath::Abs(P.Y)>6.)){
                const double Drop=FMath::SmoothStep(5.19,16.,10.38-P.Z);
                P.Z-=Drop*(Cut==3?14.:6.2);P.X-=Drop*1.7;P.Y*=1.+Drop*.28;
            }
            Roots[I]=Rest.Num();
            Vert(Skull,P,N,Rest[First+I].T,Hair*(.79f+Random.FRand()*.44f),P.Y*.11,P.Z*.07);
        }
        for(int i=0;i<Triangles*3;i+=3){
            int U=Roots[Face[i]],B0=Roots[Face[i+1]],D=Roots[Face[i+2]];
            if(U>=0&&B0>=0&&D>=0)Faces.Append({U,D,B0});
        }
        if(Police){
            const C Navy(.025f,.046f,.081f);
            Loft(Skull,Navy,{{4.19,10.92,8.71,-.62},{5.2,11.1,8.89,-.6},{7.36,11.44,9.18,-.42},{9.75,10.19,8.07,-1.},{11.43,7.5,6.33,-2.47},{12.1,3.,3.,-3.}},32);
            Oval(Skull,{9.16,0,4.28},{6.41,8.49,.46},C(.016f,.02f,.023f),22);
            Block(Skull,{10.64,0,7.12},{.6,2.48,2.53},C(.58f,.412f,.097f));
        }else if(Seed%7==4||Seed%12==6){
            const C Frames(.035f,.029f,.028f);
            for(double S:{-1.,1.}){
                V Last=V::ZeroVector;
                for(int k=0;k<=24;k++){
                    const double T=2.*UE_DOUBLE_PI*k/24.;
                    const double Y=S*(EyeOffset+.43)+2.42*FMath::Cos(T);
                    const V Now(10.5-.153*FMath::Abs(Y),Y,-.19+1.82*FMath::Sin(T));
                    if(k)FaceFrame(Last,Now,.16,.145,Frames);Last=Now;
                }
                FaceFrame({9.59,S*5.81,.19},{1.,S*7.78,.84},.17,.17,Frames);
            }
            FaceFrame({10.44,-1.42,.42},{10.44,1.42,.42},.25,.17,Frames);
        }
        SkinPass=true;
    }
