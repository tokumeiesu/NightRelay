if(!Bearing)continue;
const bool JP=Row.Country==1;
const FLinearColor Black(.019f,.019f,.018f),Yellow(.93f,.54f,.016f),Red(.49f,.015f,.01f);
for(const double Approach:{1.,-1.}){
    FVector N=F*Approach,Base,Mid;
    double Hand=Row.bLeft?1.:-1.;
    if(!FindStreetSite(Row,XY+N*312.,N,Base,false,false,false,true,Hand,Mid))continue;
    const FVector X=FVector::CrossProduct(Up,N),Inside=-X*Hand;
    const auto Stripe=[&](int J){return JP?(J%2?Black:Yellow):(J%2?Porcelain:Red);};
    Piece(Base-Up*6.,N,X,48.,45.,22.,Concrete);
    for(int J=0;J<18;++J)Pipe(Base+Up*(J*23.),Base+Up*((J+1)*23.),7.7,JP?Stripe(J):Steel);
    for(double Z:{54.,217.,291.,383.})ClampRing(Base,7.7,Z);
    const FVector Cross=Base+Up*346.+N*14.;
    for(double CrossArmSign:{-1.,1.}){
        const FVector Run=(X+Up*(CrossArmSign*.78)).GetSafeNormal(),Perp=FVector::CrossProduct(N,Run);
        for(int J=0;J<7;++J){
            const FVector A=Cross+Run*(J*22.-77.)+N*(CrossArmSign*1.4),B=A+Run*22.;
            const FVector Width=Perp*9.2;
            const FLinearColor Tint=JP?Stripe(J):Porcelain;
            Quad(A-Width,B-Width,B+Width,A+Width,Tint);
            Quad(A+Width,B+Width,B-Width,A-Width,Tint);
        }
    }
    Plate(Cross+N*3.,X,12,9.,9.,0.,Steel);
    if(Row.bLights){
        const auto Bracket=Base+Up*257.;
        Pipe(Bracket-X*41.,Bracket+X*41.,3.,Black);
        for(double K:{-1.,1.}){
            const auto Lamp=Bracket+N*12.+(JP?Inside*35.+Up*(K*24.):X*(K*27.));
            Pipe(Lamp-N*12.,Lamp,15.,Black);
            if(JP)Pipe(Bracket+Inside*35.,Lamp-N*12.,2.6,Black);
            Lens(Lamp+N, N,12.,Red,24.);
        }
        if(JP){
            const auto Display=Base+N*19.+Up*171.;
            Piece(Display-Up*18.,N,X,21.,57.,36.,Black);
            for(double K:{-1.,1.})
                BoardArrow(Display+N*12.+Up*(K*8.)-X*(K*15.),N,X*K,31.,2.55,Red);
        }
    }
    if(Row.bBarrier){
        const auto Motor=Base+Inside*24.+N*47.;
        Piece(Motor,N,X,47.,43.,101.,Graphite);
        for(int J=0;J<6;++J)Piece(Motor+N*25.+Up*(J*16.),N,X,6.,42.,16.,Stripe(J));
        Plate(Motor+N*30.+Up*90.,X,16,25.,25.,0.,Steel);
        // Static open arm, clear of the running lane and catenary.
        const auto Pivot=Motor+N*34.+Up*89.,Step=Up*21.+Inside*1.55;
        for(int J=0;J<15;++J)Pipe(Pivot+Step*J,Pivot+Step*(J+1),4.,Stripe(J));
    }
    if(JP){
        Pipe(Base+Up*412.,Base+Up*430.,4.,Black);
        Pipe(Base+Up*425.,Base+Up*425.+Inside*22.,5.,Steel);
        Pipe(Base+Up*425.+Inside*22.,Base+Up*425.+Inside*35.,10.,Anodized);
    }
}
