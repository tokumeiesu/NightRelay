#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

// Wall-local visual detail, centimetres. All distances refer to a fixed world
// edge, independent of frame order, worker schedule and camera movement.
namespace NRFrontage {
enum Face { Front, Shelf, Soffit, Left, Right };
enum Role { Rear, Street, Lane, Party, Gallery, Ribbon, Workshop };
struct Color { double r,g,b; };
inline Color Blend(Color a,Color b,double f){
    return {a.r+(b.r-a.r)*f,a.g+(b.g-a.g)*f,a.b+(b.b-a.b)*f};
}
inline Color Light(Color c,double f){
    return {std::clamp(c.r*f,0.,255.),std::clamp(c.g*f,0.,255.),std::clamp(c.b*f,0.,255.)};
}
inline unsigned Mix(unsigned a){
    a^=a>>16; a*=0x7feb352du; a^=a>>15; a*=0x846ca68bu; return a^(a>>16);
}
struct Wall {
    double width,storey;
    int levels,role;
    unsigned seed;
    // First three bits are blocked left/middle/right. Other bits encode
    // primary street entrance, generous setback, and building palette.
    // Bits 6..23 hold three six-bit counts of obstructed lower floors.
    int flags;
    Color finish;
    bool profiledEave=false;
};
template<class Draw>
void Build(const Wall& w,bool close,int& budget,Draw draw){
    if(budget<=0||w.width<165||w.width>9000||w.storey<205||w.storey>790||
       w.levels<1||w.levels>120||w.role<Rear||w.role>Workshop||w.role==Party)return;
    const bool tower=w.levels>=11;
    const bool service=!tower&&(w.role==Lane||w.role==Rear), gallery=w.role==Gallery;
    const bool office=w.role==Ribbon||(tower&&w.role!=Workshop),work=w.role==Workshop;
    const unsigned pattern=Mix(w.seed);
    const unsigned Curtain=office?(pattern>>6)%4:0;
    const double pitch=office?(Curtain==0?218.:Curtain==1?288.:Curtain==2?192.:256.):work?480.:gallery?336.:service?398.:305.;
    const int bays=std::clamp(int(std::round(w.width/(pitch*(.84+.035*(pattern%11))))),1,14);
    const double stride=w.width/bays;
    const bool dark=(w.flags&32)!=0;
    const Color metal=dark?Blend(w.finish,{37,46,55},.81):Blend(w.finish,{224,221,208},.70);
    const Color accent=Blend(w.finish,{63,67,72},.52);
    const Color stone=Light(w.finish,.70);
    const Color shade=Light(w.finish,.49);
    // Low-geometry framing for very tall unphotographed walls. Shaded
    // bands remain visible even if few individual windows fit this wall's budget.
    if(tower&&w.width>390&&budget>=6){
        const int bands=std::min({24,budget/3,std::max(5,w.levels/3)});
        budget-=bands;
        for(int j=1;j<=bands;++j){
            const double z=-double(j)*w.levels*w.storey/(bands+1.);
            draw(Front,1.,1.1,z,w.width-2.,std::clamp(w.storey*.16,19.,52.),Blend(w.finish,{43,53,64},.62));
        }
    }
    // Pick a clear ground-floor bay even if the nominal opening faces a party wall.
    int door=-1;
    if(w.flags&8)for(int k=0;k<bays;++k){
        const int bay=(int((pattern>>8)%bays)+k)%bays;
        if(!(w.flags&(1<<std::min(2,int((bay+.5)*3/bays))))){door=bay;break;}
    }
    const double recess=7.+(pattern%7);
    const bool deep=(w.flags&16)!=0;
    // Unphotographed low-rise walls only. The caller already excludes observed
    // faces. Keep relief shallow, below windows, and out of blocked sectors
    // and the selected entry bay; do not alter the structural wall or terrain.
    const bool residential=!tower&&!office&&!work&&!gallery&&w.levels<=5;
    const bool stoneBase=(pattern&3u)!=0;
    if(close&&residential&&w.width>=270.&&!(w.flags&7)&&budget>=6){
        const double base=-w.levels*w.storey;
        const double depth=stoneBase?8.:5.;
        const double h=std::min(w.storey*.21,34.+(pattern%5u)*5.);
        const Color toe=Blend(w.finish,dark?Color{54,58,59}:Color{104,99,91},stoneBase?.57:.41);
        const Color cap=Blend(w.finish,dark?Color{87,90,88}:Color{123,119,110},.53);
        // Limit to two spans. Leave the whole approach bay free rather than
        // drawing a step across an entry inferred from the street side.
        auto baseSpan=[&](double lo,double hi){
            const double len=hi-lo;
            if(len<68.)return;
            draw(Front,lo,depth,base+2.,len,h-2.,toe);
            draw(Front,lo,depth+3.,base+h-5.,len,5.,cap);
            draw(Shelf,lo,depth+3.,base+h,len,depth+3.,Light(cap,1.13));
        };
        if(door<0)baseSpan(2.,w.width-2.);
        else{baseSpan(2.,door*stride-1.);baseSpan((door+1)*stride+1.,w.width-2.);}
    }


    if(close&&!w.profiledEave&&w.width>220&&w.role!=Lane){
        const double Eave=deep?24.:10.;
        draw(Front,1.,Eave,-10.,w.width-2.,10.,metal);
        draw(Soffit,1.,Eave,-10.,w.width-2.,Eave,shade);
        draw(Shelf,1.,Eave,0.,w.width-2.,Eave,stone);
    }
    // When constrained, distribute windows over floors and across the entire
    // face; do not use the entire mesh budget on a ground-floor strip.
    const int passes=std::min(w.levels,std::max(1,budget/std::min(4,bays)));
    for(int pass=0;pass<passes&&budget>0;++pass){
        const int level=pass==0?w.levels-1:passes<=2?0:int(std::round(double(pass-1)*(w.levels-2)/(passes-2)));
        const int perFloor=std::min(bays,std::max(1,budget/(passes-pass)));
        const bool ground=pass==0;
        const double top=-level*w.storey;
        const double base=top-w.storey;
        const bool balcony=gallery&&!ground&&deep&&close;
        const bool strip=(office&&Curtain!=2)||(!service&&!ground&&!gallery&&w.levels>=4&&(pattern%4==0));
        if(close&&w.width>=300&&(!service||ground)&&budget>1){
            const double lip=balcony?56.:(strip?13.:8.);
            const double band=balcony?28.:(strip?16.:9.);
            draw(Front,2.,lip,base+12.,w.width-4.,band,balcony?stone:accent);
            draw(Shelf,2.,lip,base+12.+band,w.width-4.,lip,metal);
            if(balcony){
                draw(Front,2.,lip,base+40.,w.width-4.,59.,Light(w.finish,1.13));
                draw(Shelf,2.,lip,base+99.,w.width-4.,9.,metal);
                draw(Front,2.,lip+1.,base+96.,w.width-4.,5.,metal);
            }
        }
        for(int k=0;k<perFloor&&budget>0;++k){
            const int spread=perFloor==1?0:int(std::round(double(k)*(bays-1)/(perFloor-1)));
            const int bay=(spread+(ground&&door>=0?door:0))%bays;
            const int sector=std::min(2,int((bay+.5)*3/bays));
            if(w.flags&(1<<sector)){
                const int hidden=(w.flags>>(6+6*sector))&63;
                if(!hidden||w.levels-level<=hidden)continue;
            }
            const unsigned col=Mix(w.seed+unsigned(bay)*617u);
            const unsigned sample=Mix(col+unsigned(level)*941u);
            const bool entry=ground&&door==bay;
            if(!entry&&service&&perFloor>1&&((bays>=3&&col%3==0)||(ground&&sample%3==0)))continue;
            const bool narrow=service||(!entry&&!strip&&!gallery&&bays>1&&col%5==0);
            const bool wide=strip||gallery||work;
            const double ratio=entry?.64:strip?(office&&Curtain==1?.87:.94):office&&Curtain==2?.72:gallery?.78:work?.74:narrow?.34:.49+.045*((col>>6)%6);
            const bool houseEntry=entry&&!work&&!office&&!tower;
            const double pane=std::min(stride-18.,std::clamp(stride*ratio,56.,houseEntry?132.:wide?440.:225.));
            const double offset=wide||entry?0:((int((col>>4)%5)-2)*.07)*(stride-pane-12.);
            const double x=(bay+.5)*stride-pane*.5+offset;
            const double head=houseEntry?std::min(top-31.,base+234.):top-std::clamp(w.storey*(entry?.16:work?.12:.14+.02*((pattern>>12)%6)),32.,88.);
            const double z=entry?base+10.:balcony?base+41.:std::max(base+8.,head-std::min(w.storey*(narrow?.31:office&&Curtain!=3?.76:strip?.62:.52),work?115.:office&&Curtain!=3?278.:192.));
            const double h=head-z;
            if(h<32.||x<4.||x+pane>w.width-4.)continue;
            const double sky=(1.-double(level)/w.levels)*.26+.10+double(sample%27)/100.;
            Color glass=Blend({25,34,44},{129,161,191},sky);
            if(!office&&!entry&&sample%7==0)glass=Blend(glass,metal,.48);
            if(office){
                const Color Reflect=Curtain==0?Color{112,155,178}:Curtain==1?Color{132,148,158}:
                                      Curtain==2?Color{108,141,141}:Color{141,158,174};
                const double SkyBand=.15+.47*(1.-double(level)/w.levels);
                glass=Blend(glass,Reflect,SkyBand);
            }
            if(ground)glass=Light(glass,.78);
            if(entry&&work)glass=stone;
            if(houseEntry)glass=Blend(w.finish,dark?Color{56,47,40}:Color{120,82,56},.89);
            draw(Front,x,2.,z,pane,h,glass);
            --budget;
            if(!close)continue;
            draw(Front,x-4.,recess,z-5.,pane+8.,5.,metal);
            draw(Shelf,x-4.,recess,z,pane+8.,recess,metal);
            draw(Front,x-4.,recess,head,pane+8.,5.,metal);
            draw(Soffit,x-4.,recess,head,pane+8.,recess,shade);
            draw(Right,x,recess,z,recess-2.,h,accent);
            draw(Left,x+pane,recess,z,recess-2.,h,accent);
            draw(Front,x-4.,recess,z,4.,h,metal);
            draw(Front,x+pane,recess,z,4.,h,metal);
            // One short drip/sill group per eligible opening. Do not run
            // bands across windows or put a sill in an entrance.
            if(residential&&!entry&&!service&&pane>=69.&&z>=base+28.&&h>=65.){
                const double projection=stoneBase?recess+7.:recess+3.;
                const auto slab=Blend(w.finish,dark?Color{73,75,77}:Color{154,147,135},.56);
                draw(Front,x-6.,projection,z-8.,pane+12.,7.,slab);
                draw(Shelf,x-6.,projection,z-1.,pane+12.,projection,Light(slab,1.20));
                draw(Soffit,x-6.,projection,z-8.,pane+12.,projection,Light(slab,.63));
            }
            if(houseEntry){
                // Timber leaf, narrow sidelight, brushed pull and projecting threshold.
                const double lite=pane*.17;
                draw(Front,x+6.,3.,z+12.,lite,h-24.,{51,72,82});
                draw(Front,x+6.+lite,4.,z,4.,h,accent);
                draw(Front,x+pane-12.,6.,z+h*.38,3.,h*.27,{196,187,164});
                draw(Shelf,x-4.,deep?47.:16.,z-1.,pane+8.,deep?47.:16.,stone);
                draw(Front,x-4.,deep?47.:16.,base,pane+8.,9.,accent);
            }else{
                const int panes=std::clamp(int(std::round(pane/(strip?91.:79.))),1,4);
                // Cool sky reflection in the upper panes, with a shaded reveal below the lintel.
                draw(Front,x,3.,head-h*.32,pane,h*.32,Blend(glass,{141,170,192},.28));
                draw(Front,x,4.,head-7.,pane,7.,Light(glass,.63));
                for(int part=1;part<panes;++part)
                    draw(Front,x+pane*part/panes-2.,5.,z,4.,h,metal);
                if(entry||(!narrow&&h>110.&&(pattern&1u)))
                    draw(Front,x,6.,head-h*.32,pane,4.,metal);
            }
            if(entry&&deep){
                const double overhang=std::min(15.,std::min(x-1.,w.width-x-pane-1.));
                draw(Shelf,x-overhang,57.,head+13.,pane+overhang*2,57.,metal);
                draw(Front,x-overhang,57.,head+5.,pane+overhang*2,8.,accent);
                draw(Soffit,x-overhang,57.,head+5.,pane+overhang*2,57.,shade);
            }
        }
    }
}
}


