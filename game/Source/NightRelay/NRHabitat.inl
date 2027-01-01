// Only class IDs leave this pass. No RGB values enter a terrain material.
namespace NRBiome {
enum : uint8 { Unknown,Grass,Brush,Wood,Soil,Sand,Gravel,Talus,Rock,Snow,Hard,Concrete,Urban,Water,Dune };
constexpr int Side=512,Count=Side*Side;
static void Classify(FNRDecodedGroundPhoto& Photo,const std::shared_ptr<std::atomic_bool>& Cancel){
    const int N=Photo.Width;
    if(N<128||N>4096||N!=Photo.Height||Photo.Pixels.Num()!=int64(N)*N*4)return;
    struct FWindow {uint8 Green=0,Pale=0,Neutral=0,Water=0,Luma=0;};
    TArray<FWindow> Cell;Cell.SetNumZeroed(Count);
    const int Taps=N>=2048?4:N>=1024?2:1;
    const int Stride=2*Side*Taps;
    for(int Y=0;Y<Side;Y++){
        if(Cancel->load())return;
        for(int X=0;X<Side;X++){
            int Valid=0,Growth=0,Clay=0,Gray=0,Wet=0,L=0;
            for(int J=0;J<Taps;J++)for(int I=0;I<Taps;I++){
                const int U=((X*Taps+I)*2+1)*N/Stride,V=((Y*Taps+J)*2+1)*N/Stride;
                const uint8* P=Photo.Pixels.GetData()+(V*N+U)*4;
                const int R=P[2],G=P[1],B=P[0],Sum=R+G+G+B;
                if(P[3]<235||Sum<62||Sum>984)continue;
                ++Valid;L+=Sum/4;
                Growth+=(G>=32&&G>B+8&&G-R>=3&&G*2-R-B>FMath::Max(14,Sum/24))?1:0;
                Clay+=(R>147&&R-G>4&&R-G<50&&G-B>15&&B>61)?1:0;
                Gray+=(Sum>258&&Sum<899&&FMath::Max3(R,G,B)-FMath::Min3(R,G,B)<19)?1:0;
                Wet+=(B>R+12&&G>R+5&&B+13>G&&R<125)?1:0;
            }
            if(Valid==0)continue;
            Cell[Y*Side+X]={uint8(Growth*16/Valid),uint8(Clay*16/Valid),uint8(Gray*16/Valid),
                             uint8(Wet*16/Valid),uint8(L/Valid)};
        }
    }
    Photo.Habitat.SetNumZeroed(Count);
    for(int Y=0;Y<Side;Y++){
        if(Cancel->load()){Photo.Habitat.Reset();return;}
        for(int X=0;X<Side;X++){
            const int Id=Y*Side+X;const auto& C=Cell[Id];
            int Growth=0,Pale=0,Paved=0,High=0,Low=255;
            const int Step=N<=256?2:1;
            for(int J=-1;J<=1;J++)for(int I=-1;I<=1;I++){
                const auto& Q=Cell[FMath::Clamp(Y+J*Step,0,Side-1)*Side+FMath::Clamp(X+I*Step,0,Side-1)];
                Growth+=Q.Green;Pale+=Q.Pale;Paved+=Q.Neutral;
                High=FMath::Max(High,int(Q.Luma));Low=FMath::Min(Low,int(Q.Luma));
            }
            // Single isolated roof or car pixels are not a plant or a beach.
            uint8 Code=Soil;
            if(C.Water>=12&&Growth<31)Code=Water;
            else if(C.Green>=6&&Growth>=46){
                if(Growth>=101&&C.Luma<112&&(High-Low>13||C.Luma<83))Code=Wood;
                else Code=Growth>=76&&C.Luma<120&&High-Low>18?Brush:Grass;
            }else if(C.Pale>=8&&Pale>94)Code=Sand;
            else if(Paved>73||(Paved>46&&High-Low>43&&C.Neutral>4))Code=Concrete;
            Photo.Habitat[Id]=Code;
        }
    }
}
struct FResult {TArray<uint8> Codes;TArray64<uint8> Pixels;uint32 Version=0;};
using FRaster=TSharedPtr<TArray<uint8>,ESPMode::ThreadSafe>;
static FResult Bake(const FRaster& Map,const FRaster& Observation,uint32 Version){
    FResult R;R.Version=Version;
    R.Codes.SetNumUninitialized(Count);R.Pixels.SetNumZeroed(Count*4);
    const uint8* A=Map&&Map->Num()==Count?Map->GetData():nullptr;
    const uint8* B=Observation&&Observation->Num()==Count?Observation->GetData():nullptr;
    for(int K=0;K<Count;K++){
        uint8 Key=A?A[K]:Unknown,Hint=B?B[K]:Unknown;
        if(Key==Unknown)Key=Hint;
        else if(Key==Urban)Key=Hint>=Grass&&Hint<=Wood?Hint:Concrete;
        else if(Key==Grass&&(Hint==Wood||Hint==Brush))Key=Hint;
        if(Key>Dune)Key=Unknown;
        R.Codes[K]=Key;
        uint8* P=R.Pixels.GetData()+K*4;
        P[0]=Key==Sand||Key==Dune?255:0;
        P[1]=Key==Grass?255:Key==Brush?186:Key==Wood?137:0;
        // Texture is sRGB. 153 becomes .319 in linear space.
        P[2]=Key==Snow?255:Key==Concrete||Key==Hard?153:0;
        P[3]=Key==Gravel?255:Key==Talus?211:Key==Rock?238:0;
    }
    return R;
}
}
