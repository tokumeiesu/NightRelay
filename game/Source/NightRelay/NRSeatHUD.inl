// Keep the wheel, latch, selector and starter visible in the middle of the
// frame. The same small readout continues through the pawn hand-off.
namespace NRSeatHUD {
using namespace NRDash;
inline void Draw(const Paint& D,const FNRSeatReadout& Car,float Y){
    if(Car.Opacity<=.005f)return;
    auto InkAt=[&](Tone C,float Scale=1.f){C.A*=Car.Opacity*Scale;return C;};
    const float R=D.w-26.f,X=R-162.f;
    const Tone Active=!Car.Live?Muted:Car.Open?Gold:Car.Reverse?Rose:Aqua;
    D.hgrad(X-42,Y-39,210,80,InkAt(Black,0.f),InkAt(Black,.69f));
    D.label(FString::Printf(TEXT("%03d"),FMath::Clamp(FMath::RoundToInt(Car.Kmh),0,999)),
        R-45,Y-7,43,InkAt(White),1.f,96,true,true);
    D.label(TEXT("km/h"),R,Y+3,12,InkAt(White,.87f),1.f,41,false,true);
    D.ring(X+12,Y-5,14,InkAt(Active,.85f),1.6f,32);
    D.label(!Car.Live||!Car.Drive?TEXT("P"):Car.Reverse?TEXT("R"):TEXT("D"),
        X+12,Y-5,16,InkAt(Active),.5f,20,true,true);
    const float Amount=FMath::Clamp(Car.Revs/7000.f,0.f,1.f);
    for(int32 I=0;I<22;++I){
        const float A=X+I*7.45f;
        const float H=I%5==0?6.f:4.f;
        D.poly({{A,Y+25},{A+2,Y+25-H},{A+7,Y+25-H},{A+5,Y+25}},
            InkAt(Amount*22>I?(I>=18?Rose:Active):White,Amount*22>I?.91f:.19f));
    }
    if(Car.Open)D.label(TEXT("DOOR"),R,Y-34,11,InkAt(Gold),1.f,64,true,true);
    else if(Car.Lamp>=0){
        const auto Lights=Car.Lamp==3?TEXT("AUTO"):Car.Lamp==2?TEXT("HI"):Car.Lamp==1?TEXT("LO"):TEXT("OFF");
        D.label(FString::Printf(TEXT("L  %s"),Lights),X,Y-35,10,InkAt(Car.Lamp?White:Muted),0.f,68,false,true);
        if(Car.Wiper>0)D.label(Car.Wiper==1?TEXT("U  LOW"):TEXT("U  HIGH"),R,Y-35,10,InkAt(Aqua),1.f,68,false,true);
    }
}
}
