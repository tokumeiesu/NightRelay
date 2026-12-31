#pragma once
#include "NRDashCanvas.h"
#include "NRActionMath.h"

namespace NRWeaponGlyph {
// Designs use a 100 x 38 grid so the same silhouette reads in a wheel or
// a corner ammunition display. A raised optic, pump, guard and pommel are
// separate contours, with dark negative space around the trigger.
inline void Draw(const NRDash::Paint& D,int32 K,float X,float Y,float Size,FLinearColor Ink){
    using P=FVector2D;
    auto Rect=[&](float U,float V,float W,float H){D.box(X+(U-50)*Size,Y+(V-19)*Size,W*Size,H*Size,Ink);};
    auto Path=[&](std::initializer_list<P> Nodes){
        TArray<P> Shape;Shape.Reserve(int32(Nodes.size()));
        for(P Point:Nodes)Shape.Emplace(X+(Point.X-50.)*Size,Y+(Point.Y-19.)*Size);
        D.poly(Shape,Ink);
    };
    auto Line=[&](float A,float B,float C,float E,float T){D.line(X+(A-50)*Size,Y+(B-19)*Size,X+(C-50)*Size,Y+(E-19)*Size,Ink,T*Size);};
    auto Guard=[&](float U,float V){Line(U,V,U+8,V+1,1.6);Line(U+8,V+1,U+9,V-4,1.7);};
    if(K==NRAction::Pistol){
        Path({{26,6},{77,6},{77,14},{24,14}});Rect(31,14,34,3);Rect(69,4,4,2);
        Rect(29,4,5,2);Path({{31,15},{44,15},{37,34},{24,34}});Rect(24,32,14,3);
        Line(48,16,46,21,2);Guard(40,22);Rect(26,14,8,3);
    }else if(K==NRAction::Carbine||K==NRAction::Marksman||K==NRAction::Shotgun){
        const bool Precision=K==NRAction::Marksman,Pump=K==NRAction::Shotgun;
        Path({{4,14},{25,14},{25,19},{4,26}});Rect(3,13,3,14);Rect(23,14,8,5);
        Rect(30,12,23,9);Rect(52,12,Precision?15:21,7);Rect(66,13,30,2.7);Rect(91,12,6,5);
        Guard(35,25);Line(40,20,39,23,1.4);
        if(Pump){
            Path({{22,18},{32,18},{29,23},{19,21}});Rect(49,16,37,3);Rect(56,16,19,6);Rect(86,11,2,3);
        }else{
            Path({{33,19},{39,19},{35,31},{28,31}});Rect(37,8,9,5);Rect(33,7,18,3);
            if(Precision){
                Rect(28,5,26,4);Rect(26,4,7,6);Rect(41,2,5,5);
                Path({{50,5},{59,3},{59,11},{50,9}});Rect(45,20,9,7);Line(65,18,75,29,2.3);
            }else{
                Path({{44,19},{51,19},{58,32},{50,34}});Rect(67,9,3,4);Rect(53,10,18,2);
                Rect(33,6,12,2);Rect(41,4,5,3);Rect(64,19,3,4);
            }
        }
    }else if(K==NRAction::Saber){
        Path({{29,21},{82,8},{98,8},{89,13},{29,26}});
        Line(5,30,28,24,5.1);Line(23,15,32,32,3.6);Line(5,27,7,33,4.);
        for(int32 J=0;J<4;++J)Line(9+J*4,26-J,11+J*4,32-J,1.5);
    }else{
        Line(16,29,35,24,6.4);Line(35,24,86,9,5.2);Line(35,20,38,28,6.1);
        Line(15,25,17,33,4.1);Line(84,6,86,12,4.);
    }
}
}
