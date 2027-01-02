if(WaterDatum==TEXT("EGM2008")&&!Fallback[1].IsEmpty()){
    FNRMeshData BedMesh;
    FHydroCache Bathymetry(WorldDirectory);
    auto InOcean=[&](double U,double V){
        for(const auto& R:Fallback[1])if(U>=R.l0&&U<=R.r0&&V>=R.y0&&V<=R.y1)return true;
        return false;
    };
    // Cell perimeter + centre checks avoid sparse coastal extrapolation. Small coarse grid only.
    constexpr int32 N=6;for(int32 BedRow=0;BedRow<N;++BedRow)for(int32 BedCol=0;BedCol<N;++BedCol){FVector Corners[4];double Levels[4];bool Valid=true;int32 J=0;
        for(double DY:{0.,.5,1.})for(double DX:{0.,.5,1.})if(!InOcean((BedCol+DX)/N,(BedRow+DY)/N))Valid=false;
        if(!Valid)continue;for(double DY:{0.,1.})for(double DX:{0.,1.}){const double U=(BedCol+DX)/N,V=(BedRow+DY)/N;FVector P(Tile.X+(.5-V)*Span,Tile.Y+(U-.5)*Span,0);bool Ocean=false;double B=0;if(!Bathymetry.WaterBed(LatLon(RiverTX+U,RiverTY+V),B,&Ocean)||!Ocean){Valid=false;continue;}Levels[J]=B;P.Z=(B-ReferenceHeight)*100.;Corners[J++]=P;}
        if(!Valid||J!=4||!NRWaterMotion::BedCell(Levels[0],Levels[1],Levels[2],Levels[3],true,true))continue;int32 K=BedMesh.V.Num();for(const auto& P:Corners)BedMesh.Vertex(P,FVector::UpVector,FVector2D(P.Y/1000.,P.X/1000.),FLinearColor(.14f,.17f,.12f,1),FVector::RightVector);BedMesh.I.Append({K,K+2,K+1,K+1,K+2,K+3});
    }

    FNRMeshData::Pack(MoveTemp(BedMesh),Packed.Water->Bed,false);
}
