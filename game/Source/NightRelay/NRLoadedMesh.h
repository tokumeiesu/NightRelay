#pragma once
// Local snapshot only; never keep Cesium pointers across a tile unload.
#if NR_WITH_CESIUM && __has_include("CesiumLoadedTile.h") && __has_include(<CesiumGltf/AccessorView.h>)
#include "CesiumLoadedTile.h"
#include <CesiumGltf/AccessorView.h>
#include <CesiumGltf/Model.h>
#include <CesiumGltf/MeshPrimitive.h>
#include <glm/vec3.hpp>
#include <glm/vec2.hpp>
#include "Engine/HitResult.h"
#include "Components/StaticMeshComponent.h"
#if __has_include(<CesiumImage/ImageAsset.h>)
#include <CesiumImage/ImageAsset.h>
#include "HAL/PlatformMisc.h"
#define NR_HAS_IMAGE_ASSET 1
#else
#define NR_HAS_IMAGE_ASSET 0
#endif
#include "NRWindowsMacroFence.h"
#define NR_HAS_LOADED_MESH 1
namespace NRLoadedMesh {
// UV snapshot is paired with the exact three vertices of the verified contact.
// Material is only an index in this loaded tile, not a persistent texture identity.
struct FContactUV {TArray<FVector2D> Coordinates; int32 Material=-1; int32 Width=0,Height=0; TArray<uint8> RGB;};
// Validate the transformed triangle against the known physics contact; no invented surface.
inline bool ContactTriangle(const FHitResult& Hit,TArray<FVector>& Out,bool bNeighborhood=true,FContactUV* UVSnapshot=nullptr,bool bCopyImage=false){
    if(UVSnapshot){UVSnapshot->Coordinates.Reset();UVSnapshot->Material=-1;UVSnapshot->RGB.Reset();UVSnapshot->Width=UVSnapshot->Height=0;}
    auto* Primitive=Cast<ICesiumLoadedTilePrimitive>(Hit.GetComponent());if(!Primitive)return false;
    auto& Tile=Primitive->GetLoadedTile();const auto* Model=Tile.GetGltfModel();const auto* P=Primitive->GetMeshPrimitive();if(!Model||!P||P->mode!=4)return false;
    auto Pos=P->attributes.find("POSITION");if(Pos==P->attributes.end())return false;
    CesiumGltf::AccessorView<glm::vec3> V(*Model,Pos->second);if(V.status()!=CesiumGltf::AccessorViewStatus::Valid||V.size()<3||V.size()>300000)return false;
    const FVector Scale=Tile.GetGltfToUnrealLocalVertexPositionScaleFactor();const FTransform Transform=Primitive->GetMeshComponent().GetComponentTransform();
    TArray<FVector> Neighbors;
    auto Test=[&](int64 A,int64 B,int64 C){if(A<0||B<0||C<0||A>=V.size()||B>=V.size()||C>=V.size())return;auto Point=[&](int64 I){const auto& Q=V[I];return Transform.TransformPosition(FVector(Q.x,Q.y,Q.z)*Scale);};FVector X=Point(A),Y=Point(B),Z=Point(C);if(X.ContainsNaN()||Y.ContainsNaN()||Z.ContainsNaN())return;const FVector N=FVector::CrossProduct(Y-X,Z-X).GetSafeNormal();if(FMath::Abs(N.Z)<.82||FMath::Abs(FVector::DotProduct(N,Hit.ImpactNormal))<.95)return;if(FMath::Max3(FVector::Dist(X,Hit.ImpactPoint),FVector::Dist(Y,Hit.ImpactPoint),FVector::Dist(Z,Hit.ImpactPoint))>1200)return;const FVector Near=FMath::ClosestPointOnTriangleToPoint(Hit.ImpactPoint,X,Y,Z);if(N.Z<0){Swap(Y,Z);Swap(B,C);}
        if(FVector::DistSquared(Near,Hit.ImpactPoint)<=4){if(Out.Num()==0){Out.Append({X,Y,Z});if(UVSnapshot){auto U=P->attributes.find("TEXCOORD_0");if(U!=P->attributes.end()){CesiumGltf::AccessorView<glm::vec2> UV(*Model,U->second);if(UV.status()==CesiumGltf::AccessorViewStatus::Valid&&UV.size()==V.size()){TArray<FVector2D> Points;for(int64 I:{A,B,C}){const auto& Q=UV[I];if(!FMath::IsFinite(Q.x)||!FMath::IsFinite(Q.y)||Q.x<0||Q.y<0||Q.x>=1||Q.y>=1){Points.Reset();break;}Points.Add(FVector2D(Q.x,Q.y));}if(Points.Num()==3){UVSnapshot->Coordinates=MoveTemp(Points);UVSnapshot->Material=P->material;
#if NR_HAS_IMAGE_ASSET
                    // Optional bounded copy. Never retain glTF image pointers beyond this call.
                    if(bCopyImage&&FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_CESIUM_SNAPSHOT"))==TEXT("1")&&P->material>=0&&size_t(P->material)<Model->materials.size()){
                        const auto& Mat=Model->materials[P->material];if(Mat.pbrMetallicRoughness&&Mat.pbrMetallicRoughness->baseColorTexture){const auto& Tex=*Mat.pbrMetallicRoughness->baseColorTexture;if(Tex.texCoord==0&&Tex.extensions.empty()&&Tex.index>=0&&size_t(Tex.index)<Model->textures.size()){const auto& Texture=Model->textures[Tex.index];if(Texture.extensions.empty()&&Texture.source>=0&&size_t(Texture.source)<Model->images.size()){const auto& Asset=Model->images[Texture.source].pAsset;if(Asset&&Asset->compressedPixelFormat==CesiumImage::GpuCompressedPixelFormat::NONE&&Asset->mipPositions.empty()&&Asset->width>0&&Asset->height>0&&Asset->width<=1024&&Asset->height<=1024&&Asset->bytesPerChannel==1&&(Asset->channels==3||Asset->channels==4)&&Asset->pixelData.size()==size_t(Asset->width)*Asset->height*Asset->channels){UVSnapshot->Width=Asset->width;UVSnapshot->Height=Asset->height;const int32 Count=Asset->width*Asset->height;UVSnapshot->RGB.SetNumUninitialized(Count*3);for(int32 I=0;I<Count;++I)for(int32 Channel=0;Channel<3;++Channel)UVSnapshot->RGB[I*3+Channel]=static_cast<uint8>(Asset->pixelData[I*Asset->channels+Channel]);}}}}
                    }
#endif
}}}}}return;}
        // Retain nearby observed triangles only near the contact plane, not roofs/walls.
        if(bNeighborhood&&Neighbors.Num()<6144&&FMath::Max3(FMath::Abs(X.Z-Hit.ImpactPoint.Z),FMath::Abs(Y.Z-Hit.ImpactPoint.Z),FMath::Abs(Z.Z-Hit.ImpactPoint.Z))<=35)Neighbors.Append({X,Y,Z});};
    auto Scan=[&](const auto& I){if(I.status()!=CesiumGltf::AccessorViewStatus::Valid||I.size()>900000||I.size()%3)return;const int64 Face=int64(Hit.FaceIndex)*3;if(Face>=0&&Face+2<I.size())Test(I[Face],I[Face+1],I[Face+2]);if(I.size()<=(bNeighborhood?90000:6000))for(int64 K=0;K<I.size()&&(bNeighborhood?Neighbors.Num()<6144:Out.Num()==0);K+=3)Test(I[K],I[K+1],I[K+2]);};
    // Physics face indices are not assumed to equal glTF triangle indices.
    if(P->indices<0){const int64 Face=int64(Hit.FaceIndex)*3;if(Face>=0&&Face+2<V.size())Test(Face,Face+1,Face+2);if(V.size()<=(bNeighborhood?90000:6000))for(int64 K=0;K+2<V.size()&&(bNeighborhood?Neighbors.Num()<6144:Out.Num()==0);K+=3)Test(K,K+1,K+2);}
    else if(size_t(P->indices)<Model->accessors.size()){switch(Model->accessors[P->indices].componentType){case 5121:Scan(CesiumGltf::AccessorView<uint8_t>(*Model,P->indices));break;case 5123:Scan(CesiumGltf::AccessorView<uint16_t>(*Model,P->indices));break;case 5125:Scan(CesiumGltf::AccessorView<uint32_t>(*Model,P->indices));break;}}
    if(Out.Num()!=3){Out.Reset();return false;}Out.Append(Neighbors);return true;
}
}
#else
#define NR_HAS_LOADED_MESH 0
#endif
