// Insert the flowing surface in the same terrain job that cuts its bed.
FWaterBuild::Sheet(Channels,Rivers,Tile,Span,NRRiver::ReachField::cells,[&](FVector2D Q,double X,double Y){
    const double U=Q.X,V=Q.Y;
    const double Delta=FMath::Min(1./Field.cells,.5*180./Span);
    auto Level=[&](double EastFraction,double SouthFraction){return Field.at(EastFraction,SouthFraction);};
    const double GX=(Level(U,V-Delta)-Level(U,V+Delta))/(2.*Delta*Span);
    const double GY=(Level(U+Delta,V)-Level(U-Delta,V))/(2.*Delta*Span);
    const auto Normal=FVector(-GX,-GY,1.).GetSafeNormal();
    const auto Along=FVector(0.,1.,GY).GetSafeNormal();
    const bool Inner=Wet(U+Delta,V)&&Wet(U-Delta,V)&&Wet(U,V+Delta)&&Wet(U,V-Delta);
    Channels.Vertex(FVector(X,Y,Level(U,V)),Normal,FVector2D(Y*.001,X*.001),
        FLinearColor(.024f,.091f,.069f,Inner?1.f:.34f),Along);
});
