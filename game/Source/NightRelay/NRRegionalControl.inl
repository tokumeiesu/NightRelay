if(Row.bMappedControl&&StreetScenery.IsValid()&&StreetScenery->Published){
    // The pole can slide along the verge. Paint stays on the control node.
    FFixtureSurface Lane;
    if(ReadMatchedRoad(XY,F,0,false,Lane)){
        const double Half=FMath::Clamp(Lane.Width*25.-19.,45.,205.),Hand=Row.bLeft?1.:-1.;
        const auto Center=FVector(Lane.Mid,Lane.Z)+S*(Hand*(Half+16.))+F*36.;
        auto Mark=[&](double X,double W,double Y,double Depth){
            const auto A=Center+S*X+F*Y;
            FVector Corners[]={A-F*Depth,A+F*Depth,A+F*Depth+S*W,A-F*Depth+S*W};
            for(auto& Q:Corners){
                double Z=0.,Gap=0.;
                if(!StreetScenery->Pavement.Sample(FVector2D(Q),4.,Z,Gap)||FMath::Abs(Z-Lane.Z)>50.)return;
                Q.Z=Z+1.65;
            }
            Quad(Corners[0],Corners[1],Corners[2],Corners[3],Porcelain);
        };
        if(Type==Sign::Yield){
            for(double X=-Half;X<Half-24.;X+=48.){
                Mark(X,25.,0.,9.);if(Row.RegionCode==TEXT("GB"))Mark(X,25.,40.,9.);
            }
        }else Mark(-Half,2.*Half,0.,Row.RegionCode==TEXT("US")?24.:16.);
    }
}
if(Type==Sign::Generic&&(Row.Symbol==TEXT("parking-ban")||Row.Symbol==TEXT("parking")||
    Row.Symbol==TEXT("oneway")||Row.Symbol==TEXT("crosswalk")||Row.Symbol==TEXT("school")||
    Row.Symbol==TEXT("cycle")||Row.Symbol==TEXT("rail")||Row.Symbol==TEXT("bump"))){
    const bool American=Row.RegionCode==TEXT("US")||Row.RegionCode==TEXT("CA")||Row.RegionCode==TEXT("AU");
    const auto Red=FLinearColor(.60f,.021f,.017f);
    if(Row.Symbol==TEXT("parking-ban")){
        Plate(C,S,32,66.,66.,0.,Red);Plate(C+F*.9,S,32,54.,54.,0.,Enamel);
        const auto Center=C+F*1.8;
        Quad(Center-S*24.+Up*17.,Center+S*17.-Up*24.,Center+S*24.-Up*17.,Center-S*17.+Up*24.,Red);
    }else if(Row.Symbol==TEXT("parking")){
        BoardFace(C,F,59.,66.,Enamel);Letter(C+F*2.,F,TEXT("P"),43.,46.);
    }else if(Row.Symbol==TEXT("oneway")){
        BoardFace(C,F,74.,47.,Enamel);BoardArrow(C+F*1.5-Up*17.,F,Up,35.,7.,Porcelain);
    }else{
        const auto Ink=American?Graphite:Porcelain;
        if(American)Plate(C,S,4,95.,95.,0.,FLinearColor(.91f,.603f,.02f));
        else BoardFace(C,F,66.,66.,Enamel);
        const auto Center=C+F*2.;
        if(Row.Symbol==TEXT("crosswalk")||Row.Symbol==TEXT("school")){
            Plate(Center+Up*16.,S,12,8.,8.,0.,Ink);
            auto Stroke=[&](double X,double Y,double A,double B){
                const auto L=Center+S*X+Up*Y,R=Center+S*A+Up*B;
                const auto V=FVector::CrossProduct(F,R-L).GetSafeNormal()*1.8;
                Quad(L-V,R-V,R+V,L+V,Ink);
            };
            Stroke(0,11,-3,-4);Stroke(-3,-4,-13,-16);Stroke(-3,-4,9,-17);
            Stroke(-11,2,-1,9);Stroke(-1,9,11,-1);
            for(int J=-2;J<=2;++J)Stroke(J*8-2.,-21.,J*8+3.,-21.);
        }else if(Row.Symbol==TEXT("cycle")){
            for(double X:{-13.,13.}){
                Plate(Center+S*X-Up*7.,S,16,19.,19.,0.,Ink);
                Plate(Center+S*X-Up*7.+F*.65,S,16,14.,14.,0.,American?FLinearColor(.91f,.603f,.02f):Enamel);
            }
            Pipe(Center-S*13.-Up*7.,Center+S*6.+Up*5.,1.5,Ink);
            Pipe(Center+S*13.-Up*7.,Center+S*5.+Up*13.,1.5,Ink);
            Pipe(Center-S*6.+Up*9.,Center+Up*(-6.),1.5,Ink);
            Pipe(Center-S*11.+Up*9.,Center-S*3.+Up*9.,1.8,Ink);
        }else if(Row.Symbol==TEXT("rail")){
            Pipe(Center-S*18.-Up*18.,Center+S*18.+Up*18.,3.,Ink);
            Pipe(Center+S*18.-Up*18.,Center-S*18.+Up*18.,3.,Ink);
        }else for(int I=0;I<12;++I){
            const auto BumpCurve=[&](int J){return Center+S*((J-6)*3.)+Up*(FMath::Sin(PI*J/12.)*14.-6.);};
            Pipe(BumpCurve(I),BumpCurve(I+1),2.5,Ink);
        }
    }
    ++RoadFixtureDrawn;continue;
}
