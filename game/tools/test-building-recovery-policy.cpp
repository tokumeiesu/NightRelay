#include "../Source/NightRelay/NRBuildingRecoveryPolicy.h"
#include <cassert>
#include <iostream>
using namespace NRRecovery;
int main(){
 assert(NRRecovery::MeasuredPlane(6.,7.,1.5,24.,.18,.70));
 assert(!NRRecovery::MeasuredPlane(6.,7.,1.5,24.,.18,.32));
 assert(!NRRecovery::MeasuredPlane(6.,7.,1.5,24.,.39,.70));
 assert(!NRRecovery::MeasuredPlane(6.,31.,1.5,24.,.18,.70));

    assert(NRRecovery::MeasuredRidge(4.65,5.577,2.457,32.,.086));
    assert(!NRRecovery::MeasuredRidge(4.65,8.577,2.457,32.,.086));
    assert(!NRRecovery::MeasuredRidge(4.65,5.577,2.457,8.,.086));
    assert(!NRRecovery::MeasuredRidge(4.65,5.577,2.457,32.,2.));

    assert(Eligible(true,true,true,false,true,Height::MappedHeight,Roof::PhotoColor,12,true,true));
    assert(Eligible(true,true,true,false,true,Height::Floors,Roof::PhotoRidge,3.,true,true));
    assert(Eligible(true,true,false,true,false,Height::RelativeLaser,Roof::LaserFit,8,false,true));
    assert(!Eligible(true,true,false,false,true,Height::MappedHeight,Roof::PhotoColor,12,true,true)); // just an outline / tall-number row
    assert(!Eligible(true,false,true,false,true,Height::MappedHeight,Roof::PhotoColor,12,true,true));
    assert(!Eligible(true,true,true,false,false,Height::PhotoEstimate,Roof::PhotoColor,8,true,true)); // stale/noncanonical photos
    assert(!Eligible(true,true,true,false,true,Height::PhotoEstimate,Roof::PhotoColor,8,false,true));
    assert(!Eligible(true,true,false,true,true,Height::MappedHeight,Roof::LaserFit,8,true,true)); // not independent laser height
    assert(!Eligible(true,true,true,false,true,Height::PhotoEstimate,Roof::PhotoRidge,33,true,true));
    assert(!Eligible(true,true,true,false,true,Height::MappedHeight,Roof::PhotoColor,12,true,false));
    assert(ResolveOnSite(true,true,false,true)==OnSite::WallsOnly);
    assert(ResolveOnSite(false,false,false,true)==OnSite::RelativePhoto);
    assert(ResolveOnSite(false,false,true,true)==OnSite::Protect); // no substitute while surveyed scene retries
    assert(ResolveOnSite(false,true,false,true)==OnSite::Protect); // do not cover another observed part
    assert(ResolveOnSite(false,false,false,false)==OnSite::Protect); // no photo; no substitute geometry
    PartialRoofReceipt one;assert(one.Add(2.,true)&&one.Ready(1,0x4));
    assert(!one.Ready(0,0x4)&&!one.Ready(1,0)&&!one.Ready(1,0x5));
    PartialRoofReceipt two;assert(two.Add(0.,true)&&two.Add(3.,true));
    assert(two.Ready(2,0x9)&&!two.Ready(2,0x8)&&!two.Ready(1,0x9));
    PartialRoofReceipt duplicate;assert(duplicate.Add(1.,true)&&!duplicate.Add(1.,true)&&!duplicate.Ready(1,0x2));
    PartialRoofReceipt missing;assert(!missing.Add(1.,false)&&!missing.Ready(1,0x2));
    PartialRoofReceipt badIndex;assert(!badIndex.Add(0.5,true)&&!badIndex.Ready(1,1));
    PartialRoofReceipt full;
    for(int i=0;i<4;++i)assert(full.Add(i,true));
    assert(full.Ready(4,15)&&!full.Ready(4,7));
    auto tint=Evidence(false,true,true,true,true);
    assert(tint.colour&&!tint.texture); // even a malicious eligibility bit cannot project tint-only imagery
    auto absentGpu=Evidence(true,false,true,true,false);
    assert(absentGpu.colour&&!absentGpu.texture);
    assert(Evidence(true,false,true,true,true).texture);
    assert(!Evidence(false,false,true,true,true).colour); // failed digest or stale canonical receipt
    assert(!Evidence(true,true,false,true,true).colour); // no sample on the building
    const Point rect[]={{.1,.1},{.4,.1},{.4,.3},{.1,.3}};const int good[]={0,1,2,0,2,3};
    assert(Footprint(rect,4,good,6,50.));
    const int repeated[]={0,1,2,0,1,2};
    // Equal-area overlapping copies do not pass the adjacency proof.
    assert(!Footprint(rect,4,repeated,6,50.));
    const Point concave[]={{.1,.1},{.5,.1},{.5,.3},{.3,.3},{.3,.5},{.1,.5}};
    const int L[]={0,1,3,1,2,3,0,3,5,3,4,5};
    assert(Footprint(concave,6,L,12,100.));
    assert(!Inside(concave,6,{.42,.42})&&Inside(concave,6,{.2,.42}));
    const int fakeHull[]={0,1,2,0,2,4,0,4,5,2,3,4};
    assert(!Footprint(concave,6,fakeHull,12,100.));
    const Point bow[]={{.1,.1},{.4,.3},{.4,.1},{.1,.3}};
    assert(!Footprint(bow,4,good,6,50.));
    Mask observedRoof,observedWall;
    observedRoof.Mark({.21,.31,.27,.38});
    observedWall.Mark({.21,.31,.21,.38});
    assert(observedRoof.Overlap({.20,.30,.29,.39})&&!observedRoof.Overlap({.78,.8,.84,.85}));
    assert(observedWall.Overlap({.21,.31,.21,.38})&&!observedWall.Overlap({.27,.31,.27,.38}));
    assert(!observedWall.Overlap({-.30,.2,-.1,.5}));
    Mask edges;edges.Mark({.96,.9,1.,1.});assert(edges.Overlap({1.,1.,1.,1.}));
    Mask partial;
    const Point surveyed[]={{.50,.50},{.70,.50},{.50,.70}};
    partial.MarkTriangle(surveyed);
    const Point samePart[]={{.51,.51},{.58,.51},{.51,.58}};
    assert(partial.OverlapsShape(samePart,3));
    const Point neighbour[]={{.64,.64},{.70,.64},{.64,.70}};
    assert(!partial.OverlapsShape(neighbour,3)); // bounding boxes overlap, faces do not
    const Point diag[]={{.50,.74},{.74,.50}};
    assert(!partial.OverlapsShape(diag,2)); // diagonal edge spans the old AABB but is not observed
    const Point sampledWall[]={{.6,.60},{.6,.60},{.6,.70}};
    Mask wallPart;wallPart.MarkTriangle(sampledWall);
    const Point edgeA[]={{.60,.61},{.60,.69}},edgeB[]={{.64,.61},{.64,.69}};
    assert(wallPart.OverlapsShape(edgeA,2)&&!wallPart.OverlapsShape(edgeB,2));
    assert(GroundedEnvelope(true,false,true,Height::MappedHeight,false));
    assert(GroundedEnvelope(false,true,true,Height::RelativeLaser,false));
    assert(!GroundedEnvelope(false,true,false,Height::RelativeLaser,false));
    assert(!GroundedEnvelope(false,false,true,Height::MappedHeight,true));
    assert(!GroundedEnvelope(true,false,true,Height::PhotoEstimate,false));
    assert(GroundedEnvelope(true,false,true,Height::PhotoEstimate,true));
    std::cout<<"PASS recovery admits evidence-based footings / images / height, concave silhouette and preserves observed roof and wall reservations\n";
}
