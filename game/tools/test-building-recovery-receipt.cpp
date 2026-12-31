// The real world-composite JSON and source path come from the invoking harness.
// No third-party imagery or resolved building coordinates are bundled.
#include "../Source/NightRelay/NRBuildingRecoveryPolicy.h"
#include "../Source/NightRelay/NRSHA256.h"
#include "../Source/NightRelay/NRCompositePolicy.h"
#include <array>
#include <cassert>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>
int main(int argc,char** argv){
    if(argc!=3)return 2;
    std::ifstream f(argv[1],std::ios::binary);
    const std::vector<std::uint8_t> bytes{std::istreambuf_iterator<char>(f),{}};
    const std::string hash=argv[2];
    if(bytes.empty()||bytes.size()>4*1024*1024||
       !NRSHA256::Matches(NRSHA256::Hash(bytes.data(),bytes.size()),hash.data(),int(hash.size())))return 3;
    using namespace NRRecovery;
    int rows=0;
    double span=0;
    if(!(std::cin>>rows>>span)||rows<1||rows>384)return 4;
    int admitted=0;
    for(int b=0;b<rows;++b){
        int n=0,source=0,shape=0,wantsUV=0;
        double height=0.;
        std::string roof,wall;
        if(!(std::cin>>n>>source>>shape>>height>>wantsUV>>roof>>wall)||n<3||n>32)return 5;
        std::array<Point,32> footprint{};std::array<int,90> index{};
        for(int i=0;i<n;++i)if(!(std::cin>>footprint[i].u>>footprint[i].v))return 6;
        for(int i=0;i<(n-2)*3;++i)if(!(std::cin>>index[i]))return 7;
        const auto proof=Evidence(false,true,true,wantsUV!=0,false);
        assert(proof.colour&&!proof.texture);
        const bool verified=Eligible(true,true,true,false,proof.colour,Height(source),Roof(shape),height,
            NRComposite::Hex(roof.data(),int(roof.size())).valid,NRComposite::Hex(wall.data(),int(wall.size())).valid);
        const bool validRing=Footprint(footprint.data(),n,index.data(),(n-2)*3,span);
        if(verified&&validRing)++admitted;
        else std::cout<<"withheld candidate "<<b<<": "<<(verified?"footprint":"source/height")<<" gate"<<std::endl;
    }
    std::cout<<"native proof/footprint admitted "<<admitted<<"/"<<rows<<" with no GPU texture or collision\n";
    return admitted*100>=95*rows?0:8;
}
