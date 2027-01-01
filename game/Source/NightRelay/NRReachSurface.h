#pragma once
// Included inside NRRiver after Section. The knots describe a height surface,
// independent of where a polygon happened to be sliced for transport.
struct ReachField {
 static constexpr int cells=128, pitch=cells+1;
 std::vector<double> levels,widths,lowBank,bankLevels,rawLevels,knots;
 double at(double u,double v)const{
  if(knots.empty())return 0.;
  const double gx=std::clamp(u,0.,1.)*cells,gy=std::clamp(v,0.,1.)*cells;
  const int x=std::min(int(gx),cells-1),y=std::min(int(gy),cells-1),k=x+y*pitch;
  const double a=gx-x,b=gy-y;
  return a+b<=1.?knots[k]+a*(knots[k+1]-knots[k])+b*(knots[k+pitch]-knots[k]):
    knots[k+pitch+1]+(1.-a)*(knots[k+pitch]-knots[k+pitch+1])+(1.-b)*(knots[k+1]-knots[k+pitch+1]);
 }
 template<class DEM>
 void build(const Section* sections,int count,double span,DEM&& h){
  knots.clear();levels.clear();widths.clear();lowBank.clear();bankLevels.clear();rawLevels.clear();
  if(count<=0||span<1.)return;
  levels.resize(count);widths.resize(count);lowBank.resize(count);bankLevels.resize(count);rawLevels.resize(count);
  constexpr int size=pitch*pitch;
  knots.assign(size,0.);
  std::vector<double> sum(size,0.),mass(size,0.),target(size,0.);
  std::vector<int> touched; touched.reserve(size/8);
  auto deposit=[&](int k,double z,double w){
   if(w<1.e-12)return;
   if(mass[k]==0.)touched.push_back(k);
   sum[k]+=z*w;mass[k]+=w;
  };
  // Area weighting avoids bias towards short rows, river bends and islands.
  // A long east-west reach gets independent samples along the flow as well.
  int budget=size*8+count;
  for(int i=0;i<count;++i){
   const auto& s=sections[i];
   const double average=(s.r0+s.r1-s.l0-s.l1)*.5;
   widths[i]=std::max(1.,average*span);
   const double rise=std::max({s.y1-s.y0,std::abs(s.l1-s.l0),std::abs(s.r1-s.r0)});
   int ny=std::clamp(int(std::ceil(rise*cells*1.35)),1,192);
   int nx=std::clamp(int(std::ceil(average*cells*1.4)),1,192);
   if(ny*nx>budget-(count-i-1))nx=ny=1;
   budget-=ny*nx;
   double total=0.,lower=0.;
   for(int j=0;j<ny;++j){
    const double v=s.y0+(j+.5)*(s.y1-s.y0)/ny,l=s.left(v),r=s.right(v);
    const double za=h(l,v),zb=h(r,v),w=std::max(1.,span*(r-l));
    lower+=std::min(za,zb);
    const double centre=surface(h((l+r)*.5,v),za,zb,w);
    for(int m=0;m<nx;++m){
     const double u=l+(m+.5)*(r-l)/nx;
     const double du=std::min(.25/cells,(r-l)*.3),dv=.22/cells;
     const double local=h(u,v);
     const double valley=std::min({local,h(u,v+dv),h(u,v-dv),h(u+du,v),h(u-du,v)});
     const double mix=smooth01((w-2600.)/5800.);
     const double z=centre+(valley-36.-centre)*mix;
     total+=z;
     const double gx=u*cells,gy=v*cells;
     const int x=std::clamp(int(gx),0,cells-1),y=std::clamp(int(gy),0,cells-1),k=x+pitch*y;
     const double a=gx-x,b=gy-y;
     const double unit=std::max(1.e-7,(r-l)*(s.y1-s.y0)*cells*cells/(nx*ny));
     deposit(k,z,unit*(1.-a)*(1.-b));deposit(k+1,z,unit*a*(1.-b));
     deposit(k+pitch,z,unit*(1.-a)*b);deposit(k+pitch+1,z,unit*a*b);
    }
   }
   rawLevels[i]=total/(nx*ny);lowBank[i]=lower/ny;
  }
  // Extend the observations over a one-knot halo. Use identical raw DEM
  // samples on both sides of tile edges, independent of the resident LOD.
  const int n=int(touched.size());
  for(int i=0;i<n;++i){
   const int k=touched[i],x=k%pitch,y=k/pitch;
   for(int b=std::max(0,y-1);b<=std::min(cells,y+1);++b)for(int a=std::max(0,x-1);a<=std::min(cells,x+1);++a){
    const int q=a+b*pitch;
    if(mass[q]<=0.){
     if(mass[q]==0.)touched.push_back(q);
     sum[q]+=sum[k]/mass[k];mass[q]-=1.;
    }
   }
  }
  for(const int k:touched){
   const int x=k%pitch,y=k/pitch;
   double z=sum[k]/std::abs(mass[k]);
   if(x==0||x==cells||y==0||y==cells){
    const double u=double(x)/cells,v=double(y)/cells,d=.63/cells;
    const double c=h(u,v);
    const double lo=std::min({c,h(u+d,v),h(u-d,v),h(u,v+d),h(u,v-d)});
    z=lo-36.;
   }
   target[k]=knots[k]=z;
  }
  std::vector<double> next=knots;
  const double maxStep=std::max(3.,span/cells*.018);
  for(int pass=0;pass<24;++pass){
   for(const int k:touched){
    const int x=k%pitch,y=k/pitch;
    if(!x||!y||x==cells||y==cells)continue;
    double acc=knots[k]*1.7,wt=1.7;
    double lo=knots[k],hi=lo;
    for(const int q:{k-1,k+1,k-pitch,k+pitch}){
     if(mass[q]==0.)continue;
     const double w=mass[q]>0.?1.:.24;
     lo=std::min(lo,knots[q]);hi=std::max(hi,knots[q]);
     acc+=w*knots[q];wt+=w;
    }
    const double guide=std::clamp(target[k]-acc/wt,-maxStep,maxStep);
    const double z=acc/wt+.055*guide;
    // Soft grade limit. Genuine sustained drops survive the smoothing.
    next[k]=z+.26*(std::min(0.,lo+maxStep-z)+std::max(0.,hi-maxStep-z));
   }
   knots.swap(next);
  }
  for(int i=0;i<count;++i){
   const auto& s=sections[i];
   levels[i]=at((s.l0+s.l1+s.r0+s.r1)*.25,(s.y0+s.y1)*.5);
   bankLevels[i]=std::clamp(lowBank[i],levels[i]+12.,levels[i]+420.);
  }
 }
};
