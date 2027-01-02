// A bridge abutment is part of the graded ground. Shape the *visible*
// riverbank before packing the shared terrain and physics triangles. Do
// not keep a second invisible copy of the uncut DEM above open water.
auto DryAbutment=[&](const FVector2D& UV,double Base,double Bed){
    if(Bed>=Base||TileBridgeSupports.IsEmpty())return Bed;
    const FVector2D WorldPt(Tile.X+(.5-UV.Y)*Span,Tile.Y+(UV.X-.5)*Span);
    double Amount=0.;
    for(const auto& Pad:TileBridgeSupports){
        const FVector2D Travel=Pad.End-Pad.Joint,Local=WorldPt-Pad.Joint;
        const double Run=Travel.Size();
        if(Run<1.||Local.SizeSquared()>FMath::Square(Run+Pad.HalfWidth+190.))continue;
        const FVector2D Dir=Travel/Run;
        const double Along=Local|Dir;
        if(Along< -55.||Along>Run)continue;
        const double Across=FMath::Abs(Local.X*Dir.Y-Local.Y*Dir.X);
        const double Feather=FMath::Clamp(Pad.HalfWidth*.32,55.,156.);
        const double Lateral=1.-NRRiver::smooth01((Across-Pad.HalfWidth+Feather*.36)/Feather);
        // Aprons extend back toward the dry road. At the first bridge
        // bearing release the river section, even for narrow waterways.
        const double A=NRRiver::smooth01((Along+55.)/55.);
        const double B=NRRiver::smooth01((Run-Along)/FMath::Max(1.,FMath::Min(350.,Run*.72)));
        Amount=FMath::Max(Amount,A*B*Lateral);
    }
    return FMath::Lerp(Bed,Base,Amount);
};
