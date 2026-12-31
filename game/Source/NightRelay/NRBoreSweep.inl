// A very short source segment can kink an otherwise passable tunnel:
// a projected inner rail of its arch goes backwards. Relax only the
// intermediate cross-section directions. The driving centreline, both
// portals, branch openings and all deck heights remain pinned.
static bool FormSweep(const NRBore::Path& Path,const FPortal& A,const FPortal& B,TArray<FSection>& Rings){
    Rings.Reset();
    if(!Sections(Path,A,B,Rings))return false;
    const auto Ordered=[&](int32 I){
        const auto& L=Rings[I-1];const auto& R=Rings[I];
        const auto Advance=(R.P-L.P).GetSafeNormal();
        if((Advance|FVector2D(L.Right.Y,-L.Right.X))<.46||(Advance|FVector2D(R.Right.Y,-R.Right.X))<.46)return false;
        for(double Sign:{-1.,1.}){
            const FVector2D Edge=R.P+R.Right*(Sign*(R.Half+90.))-L.P-L.Right*(Sign*(L.Half+90.));
            if((Edge|Advance)<1.5)return false;
        }
        return true;
    };
    auto CanCut=[&](){
        for(int32 I=1;I<Rings.Num();++I){
            if(!Ordered(I))return false;
            NRRoadTrench::Cut Hull;
            if(!Prism(Rings[I-1],Rings[I],64.,64.,Hull,true))return false;
        }
        return true;
    };
    if(CanCut())return true;
    const auto Raw=Rings;
    for(int32 Pass=0;Pass<6;++Pass){
        const auto Prior=Rings;
        for(int32 I=1;I+1<Rings.Num();++I){
            const double DL=FMath::Max(1.,Prior[I].Along-Prior[I-1].Along);
            const double DR=FMath::Max(1.,Prior[I+1].Along-Prior[I].Along);
            const auto Blend=(Prior[I-1].Right*DR+Prior[I+1].Right*DL).GetSafeNormal();
            const auto Next=(Prior[I].Right*.38+Blend*.62).GetSafeNormal();
            if((Next|Raw[I].Right)>.86)Rings[I].Right=Next;
        }
        if(CanCut())return true;
    }
    return false;
}

static bool CanFormBore(const NRBore::Path& Path){
    if(Path.points.size()<2||Path.length<60.||Path.length>900000.)return false;
    FPortal A,B;
    A.Center=Endpoint(Path,0);B.Center=Endpoint(Path,1);
    A.Across={Path.acrossA.x,Path.acrossA.y};B.Across={Path.acrossB.x,Path.acrossB.y};
    A.Z=Path.zA;B.Z=Path.zB;
    TArray<FSection> Rings;
    return FormSweep(Path,A,B,Rings);
}
