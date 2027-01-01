// One entry strip per mapped surface-lot perimeter/service-way crossing.
// No routing link is created by these purely visual threshold details.
FVector A,B;
if(!LocalPosition(Row.Shape[0],A)||!LocalPosition(Row.Shape[1],B))continue;
const double Run=FVector::Dist2D(A,B);
if(Run<58.||Run>1210.)continue;
const auto Out=(B-A).GetSafeNormal2D(),Right=FVector::CrossProduct(Up,Out);
const double Half=FMath::Clamp(double(Row.MappedHeight)*50.,160.,380.);
auto At=[&](double X,double Y,double H){
    return Place(A+Out*X+Right*Y,H);
};
auto Avoid=[&](const FVector& P){
    const FVector2D V(P);
    if(const auto* Objects=S.Spatial.Find(CellOf(V)))for(const auto Index:*Objects){
        const auto& Test=S.Shapes[Index];
        if(Test.Kind==EStop::Building&&FBox2D(Test.A,Test.B).ExpandBy(15.).IsInsideOrOn(V))return true;
        if(Test.Section==-2)continue;
        if((Test.Kind==EStop::Track||Test.Kind==EStop::Water||Test.Kind==EStop::Tree||Test.Kind==EStop::Fixture)&&
            Distance(V,Test.A,Test.B)<Test.Radius+15.)return true;
    }
    return false;
};
const int32 Lanes=FMath::Clamp(FMath::CeilToInt(Half/68.),3,6);
const int32 Parts=FMath::Clamp(FMath::CeilToInt(Run/85.),1,15);
for(int32 I=0;I<Parts;++I){
    const double X=Run*I/Parts,Y=Run*(I+1)/Parts;
    const auto Mid=At(.5*(X+Y),0.,4.7);
    if(UnderRoad(Mid,3.)||Avoid(Mid))break;
    for(int32 J=-Lanes;J<Lanes;++J){
        const double U=Half*J/Lanes,V=Half*(J+1)/Lanes;
        const auto P=At(X,U,4.65),Q=At(Y,U,4.65),R=At(Y,V,4.65),T=At(X,V,4.65);
        if(UnderRoad((P+Q+R+T)*.25,5.)||Avoid(P)||Avoid(R)||FMath::Abs(R.Z-P.Z)>19.)continue;
        Pad(P,Q,R,T,false);
        if((J==-Lanes||J==Lanes-1)&&Item.Dist<10200.){
            const double Sign=J<0?-1.:1.;
            const auto L=At(X,Sign*(Half-12.),5.7),H=At(Y,Sign*(Half-12.),5.7);
            Pad(L,H,H+Right*(Sign*8.),L+Right*(Sign*8.),true);
        }
    }
}
// A slotted channel and paired concrete shoulders visually separate the
// private wearing course from the lowered public kerb. Leave the throat clear.
if(Item.Dist<9000.&&!UnderRoad(At(-14.,0.,4.),7.)){
    const int32 Panels=FMath::Max(3,FMath::CeilToInt(Half*2./78.));
    for(int32 I=0;I<Panels;++I){
        const auto L=At(-14.,-Half+2.*Half*I/Panels,5.76),H=At(-14.,-Half+2.*Half*(I+1)/Panels,5.76);
        if(Avoid(L)||Avoid(H)||UnderRoad(H,5.)||FMath::Abs(L.Z-H.Z)>13.)continue;
        Panel(S.Finishes,L-Out*8.,L+Out*8.,H+Out*8.,H-Out*8.,Seal);
        for(int32 Rib=0;Rib<7;++Rib){
            auto P=FMath::Lerp(L,H,(Rib+.5)/7.)+Up*.39;
            Panel(S.Finishes,P-Out*7.,P+Out*7.,P+Out*7.+Right*2.2,P-Out*7.+Right*2.2,Alloy);
        }
    }
}
for(double Sign:{-1.,1.}){
    auto Foot=At(-39.,Sign*(Half+47.),.35),Tip=At(21.,Sign*(Half+47.),.35);
    if(NoBarrier(Foot,37.)||NoBarrier(Tip,28.)||Avoid(Foot)||Avoid(Tip)||
        !S.ClearSite(Foot,128.)||FMath::Abs(Foot.Z-Tip.Z)>14.)continue;
    Beam(S.Finishes,Foot-Out*40.,Tip,Right*10.,13.,Granite,true);
    Beam(S.Finishes,Foot-Out*40.+Up*13.,Tip+Up*13.,Right*10.2,2.,Slab,true);
    if(Sign<0||Row.Use!=TEXT("parking-public-entry")){
        Bollard(S.Finishes,Foot+Up*15.);S.Placed.Add(Foot);continue;
    }
    // Restrict the P sign to sites with explicit customer/public access.
    const auto Blue=FLinearColor(.021f,.084f,.3f,.8f),White=FLinearColor(.75f,.765f,.75f,.8f);
    Post(S.Finishes,Foot+Up*15.,3.85,240.,.89,Alloy,8);
    auto Face=Foot+Up*195.+Out*5.;
    auto Mark=[&](double Offset,double Base,double Width,double Height,double Depth,FLinearColor Color){
        const auto Origin=Face+Up*Base+Out*Depth+Right*Offset;
        Beam(S.Finishes,Origin-Right*(.5*Width),Origin+Right*(.5*Width),Out*.55,Height,Color,true);
    };
    Mark(0.,0.,64.,66.,0.,White);Mark(0.,2.,60.,62.,1.2,Blue);
    Mark(12.,11.,8.,44.,2.4,White);Mark(-1.,47.,27.,8.,2.4,White);
    Mark(-1.,27.,27.,8.,2.4,White);Mark(-14.,31.,8.,20.,2.4,White);
    S.Placed.Add(Foot);
}

