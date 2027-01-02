#pragma once
#include <cmath>
namespace NRReality {
enum class Source { Terrain, Plateau, Luxembourg, Switzerland, Netherlands, Helsinki, Clermont, Aurillac, Issoire };
// These rectangles are selection hints, NOT surveyed coverage polygons.
// Luxembourg is deliberately restricted to an interior area for the first trial.
// Keep in sync with jp-photo-region.mjs. This is a source hint, not a border.
inline bool JapanRegion(double Lat,double Lon){
 constexpr double Regions[][4]={
  {41.1,45.7,139.08,146.1},
  {38.05,41.68,138.05,142.3},
  {36.2,38.6,136.35,141.6},
  {35.21,36.66,132.05,141.32},
  {34,35.3,130.7,140.99},
  {33.28,34.14,129.44,136.46},
  {30,33.86,128.37,132.45},
  {33.95,34.8,128.94,129.53},
  {27,30.18,128.24,130.38},
  {26,27.18,126.45,129.02},
  {25.7,26.05,127.2,128.4},
  {23.91,25.12,122.83,125.75},
  {25.72,26.18,131.05,131.49},
  {30,34.9,139,140.12},
  {24.1,28.08,140.7,142.42},
  {20.3,20.53,136,136.2},
  {24.18,24.4,153.85,154.15}
 };
 for(const auto& Box:Regions)
  if(Lat>=Box[0]&&Lat<=Box[1]&&Lon>=Box[2]&&Lon<=Box[3])return true;
 return false;
}
inline Source Select(double lat,double lon) {
 if(!std::isfinite(lat)||!std::isfinite(lon)) return Source::Terrain;
 if(lat>=49.57&&lat<=49.65&&lon>=6.07&&lon<=6.20) return Source::Luxembourg;
 if(lat>=45.75&&lat<=47.84&&lon>=5.96&&lon<=10.5) return Source::Switzerland;
 if(lat>=50.75&&lat<=53.55&&lon>=3.35&&lon<=7.25) return Source::Netherlands;
 if(lat>=60.14&&lat<=60.28&&lon>=24.85&&lon<=25.15) return Source::Helsinki;
 if(lat>=45.73&&lat<=45.84&&lon>=3.05&&lon<=3.20) return Source::Clermont;
 // Inner bounding rectangles derived from the providers' root region, not guaranteed coverage.
 constexpr double Rad=0.017453292519943295;
 if(lat*Rad>=0.78371&&lat*Rad<=0.78439&&lon*Rad>=0.04216&&lon*Rad<=0.04287) return Source::Aurillac;
 if(lat*Rad>=0.79458&&lat*Rad<=0.79529&&lon*Rad>=0.05636&&lon*Rad<=0.05708) return Source::Issoire;
 if(JapanRegion(lat,lon)) return Source::Plateau;
 return Source::Terrain;
}
inline constexpr const char* AurillacURL="https://3d.craig.fr/datasets/Aurillac/3dtiles/tileset.json";
inline constexpr const char* IssoireURL="https://3d.craig.fr/datasets/Issoire/3dtiles/tileset.json";
inline constexpr const char* ClermontURL="https://3d.craig.fr/datasets/Clermont/3dtiles/tileset.json";
inline constexpr const char* HelsinkiURL="https://kartta.hel.fi/3d/mesh/Helsinki_2024/tileset.json";
inline constexpr const char* LuxembourgURL="https://acts3.geoportail.lu/3d-data/3d-tiles/mesh3D/mesh3D_2020_v2/Cesium/tileset.json";
inline constexpr const char* SwissURL="https://3d.geo.admin.ch/ch.swisstopo.swissbuildings3d.3d/v1/tileset.json";
inline constexpr const char* NetherlandsURL="https://3dbag.fsn1.your-objectstorage.com/v20250903/cesium3dtiles/lod22/tileset.json";
inline constexpr const char* PlateauTerrainURL="https://tile.plateauview.mlit.go.jp/terrain/layer.json";
inline constexpr const char* ReferenceTerrainURL="https://terrain.reearth.land/cesium-mesh/ellipsoid/layer.json";
inline bool ValidLocation(double lat,double lon) {return std::isfinite(lat)&&std::isfinite(lon)&&std::abs(lat)<=84.99&&lon>=-180&&lon<180;}
inline bool InBounds(double lat,double lon,double south,double west,double north,double east) {
 return ValidLocation(lat,lon)&&ValidLocation(south,west)&&ValidLocation(north,east)&&south<north&&west<east&&lat>=south&&lat<=north&&lon>=west&&lon<=east;
}
// The service chooses a separate maximum for each municipality and feature type.
inline constexpr const char* PlateauLayerURLs[]={
 "https://api.plateauview.mlit.go.jp/datacatalog/3dtiles/all-tran-maxlod4-latest/tileset.json",
 "https://api.plateauview.mlit.go.jp/datacatalog/3dtiles/all-brid-maxlod4-latest/tileset.json",
 "https://api.plateauview.mlit.go.jp/datacatalog/3dtiles/all-rwy-maxlod4-latest/tileset.json",
 "https://api.plateauview.mlit.go.jp/datacatalog/3dtiles/all-frn-maxlod4-latest/tileset.json",
 "https://api.plateauview.mlit.go.jp/datacatalog/3dtiles/all-cons-maxlod4-latest/tileset.json"
};
inline constexpr const char* PlateauURL="https://api.plateauview.mlit.go.jp/datacatalog/3dtiles/all-bldg-maxlod4-latest/tileset.json";
// Nearby landing search on a full-scene mesh. Distances in metres; never infer
// geometry from these offsets. Every candidate still needs live terrain and
// photomesh traces plus a capsule clearance check. Radius <= 16 metres.
struct LandingOffset { double north,east; };
inline LandingOffset NearbyLanding(int index) {
 constexpr LandingOffset offsets[]={{0,0},{4,0},{0,4},{-4,0},{0,-4},{3,3},{-3,3},{-3,-3},{3,-3},
 {8,0},{0,8},{-8,0},{0,-8},{5,5},{-5,5},{-5,-5},{5,-5},
 {16,0},{0,16},{-16,0},{0,-16},{11,11},{-11,11},{-11,-11},{11,-11}};
 constexpr int count=sizeof(offsets)/sizeof(offsets[0]);
 return offsets[index<0?0:index%count];
}
// Only validate potential ground contact. This does not classify a mesh as a road.
inline bool GroundCandidate(double deltaMeters,double upDot) {
 return std::isfinite(deltaMeters)&&std::isfinite(upDot)&&std::abs(deltaMeters)<=2.0&&upDot>=0.82&&upDot<=1.001;
}
inline bool NeighborCandidate(double center,double neighbor,double spacingMeters) {
 return std::isfinite(center)&&std::isfinite(neighbor)&&std::isfinite(spacingMeters)&&spacingMeters>0&&std::abs(neighbor-center)<=spacingMeters*.35;
}
}
