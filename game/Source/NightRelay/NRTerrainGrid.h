#pragma once
// Unreal-independent indexed terrain topology. Even the coarsest interior
// retains every source height on all four edges, so different LODs use the
// exact same boundary segments without downward (textured) skirts.
namespace NRTerrainGrid {
struct Point { int x,y; };
inline bool RetainWide(int oldWidth,int newWidth,int oldX,int oldY,int newX,int newY,int wrap){
    if(oldWidth<3||newWidth!=1||wrap<2||oldX<0||oldY<0||newX<0||newY<0||oldX>=wrap||newX>=wrap||oldY>=wrap||newY>=wrap)return false;
    int dx=newX-oldX;if(dx>wrap/2)dx-=wrap;if(dx< -wrap/2)dx+=wrap;
    const int dy=newY-oldY,r=(oldWidth-1)/2;
    return dx>=-r&&dx<=r&&dy>=-r&&dy<=r;
}
template<class Draw>
void Triangles(int step,int stride,Draw draw){
    if(step<1||stride<1||step%stride)return;
    for(int y=0;y<step;y+=stride)for(int x=0;x<step;x+=stride){
        const int x1=x+stride,y1=y+stride;
        const bool left=x==0,bottom=y1==step,right=x1==step,top=y==0;
        if(stride<2||!(left||bottom||right||top)){
            draw(Point{x,y},Point{x,y1},Point{x1,y});
            draw(Point{x1,y},Point{x,y1},Point{x1,y1});continue;
        }
        // Subdivide only edges shared across tile boundaries. Interior edges
        // remain shared at the coarse stride. Fan from an interior source node.
        const Point center{x+stride/2,y+stride/2};
        auto edge=[&](Point a,int dx,int dy,bool fine){
            const int gap=fine?1:stride;
            for(int i=0;i<stride;i+=gap)
                draw(center,Point{a.x+i*dx,a.y+i*dy},Point{a.x+(i+gap)*dx,a.y+(i+gap)*dy});
        };
        edge({x,y},0,1,left);edge({x,y1},1,0,bottom);
        edge({x1,y1},0,-1,right);edge({x1,y},-1,0,top);
    }
}
} // namespace NRTerrainGrid
