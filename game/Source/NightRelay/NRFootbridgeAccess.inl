// Inside NRRoadRuntime::FDeck. Use the same stair surface, tread and
// handrail builder as mapped flights. Collision follows the continuous
// stringer profile and the visual tread nosings never form physics steps.
void AccessFlights(){
    const auto* Walk=Road.Foot&&Levels?Levels->Find(Road.SourceKey):nullptr;
    if(!Walk)return;
    for(const auto& F:Walk->Access){
        const FVector2D Out=(F.Landing-F.Mouth).GetSafeNormal();
        const FVector2D Along=(F.Toe-F.Landing).GetSafeNormal();
        const FVector2D Side(-Out.Y,Out.X);
        const double Radius=F.Width*.5;
        const FVector Axis(Out,0.),Right(Side,0.),Center(F.Landing,F.Top);
        const FVector Far=Center+Axis*Radius;
        const auto Mouth=Slice(F.AtStart?0.:1.);
        const FVector Left=F.AtStart?Mouth.R:Mouth.L;
        const FVector East=F.AtStart?Mouth.L:Mouth.R;
        const FVector FarL=Far-Right*Radius,FarR=Far+Right*Radius;
        Panel(M.Concrete,Left,FarL,FarR,East,Stone);
        Panel(M.Trim,Left-Up*27.,FarL-Up*27.,FarR-Up*27.,East-Up*27.,Steel,true);
        auto SideRail=[&](FVector From,FVector To){
            const auto D=To-From;
            if(D.SizeSquared()<1.)return;
            const auto Dir=D.GetSafeNormal();
            const FVector R(-Dir.Y,Dir.X,0.);
            Panel(M.Trim,From-Up*27.,To-Up*27.,To,From,Steel);
            Beam(M.Barrier,From,To,R*8.,15.,Stone,true);
            for(double Z:{42.,76.,112.})Beam(M.Barrier,From+Up*Z,To+Up*Z,R*3.,4.,Steel,true);
            const int32 Count=FMath::Max(1,FMath::CeilToInt(D.Size()/150.));
            for(int32 K=0;K<=Count;++K){
                const FVector Post=From+D*(double(K)/Count);
                Beam(M.Trim,Post-Dir*4.,Post+Dir*4.,R*4.,114.,Steel,true);
            }
        };
        const double Turn=FVector2D::DotProduct(Side,Along);
        if(FMath::Abs(Turn)>.5)SideRail(FarL,FarR);
        SideRail(Left,Turn<-.5?FarL-Axis*F.Width:FarL);
        SideRail(Turn>.5?FarR-Axis*F.Width:FarR,East);
        const double Base=Ground(F.Landing)-28.;
        if(F.Top-Base>135.&&(!Corridors||!Corridors->Driving.BlocksColumn(F.Landing,Base,F.Top-26.,54.,Road.SourceKey))){
            const auto Foot=FVector(F.Landing,Base);
            Beam(M.Barrier,Foot-Axis*32.,Foot+Axis*32.,Right*32.,F.Top-Base-26.,Stone,true);
            Beam(M.Trim,Center-Axis*42.-Up*57.,Center+Axis*42.-Up*57.,Right*(Radius-6.),31.,Steel,true);
        }
        auto Flight=[&](FVector2D Begin,FVector2D End,double Z0,double Z1){
            FSpan Part;
            Part.A=Begin;Part.B=End;
            Part.Deck=Part.Foot=Part.NonMotor=true;
            Part.Steps=FMath::Abs(Z1-Z0)>1.;
            Part.PortalB=Z1==F.Bottom;
            Part.Length=(End-Begin).Size(); Part.Width=F.Width*.01; Part.U1=Part.Length*.01;
            Part.LeftJoint=Part.RightJoint=FVector2D(-Along.Y,Along.X)*Radius;
            if(Part.Length<1.)return;
            TArray<double> Line{Z0,Z1};
            FDeck Stair{Part,M,Ground};
            Stair.UnifiedZ=&Line;
            Stair.Surface(FMath::Max(1,FMath::CeilToInt(Part.Length/320.)),2);
            Stair.Treads();
        };
        const FVector2D Lip=F.Landing+Along*Radius;
        if(F.Top-F.Bottom>330.&&(F.Toe-Lip).Size()>660.){
            const FVector2D Mid=(Lip+F.Toe)*.5;
            const double Z=(F.Top+F.Bottom)*.5;
            Flight(Lip,Mid-Along*70.,F.Top,Z);
            Flight(Mid-Along*70.,Mid+Along*70.,Z,Z);
            Flight(Mid+Along*70.,F.Toe,Z,F.Bottom);
        }else Flight(Lip,F.Toe,F.Top,F.Bottom);
    }
}
