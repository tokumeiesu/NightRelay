#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace NRSHA256 {
// Asset integrity, normalized as FIPS 180-4 SHA-256. No platform crypto linkage.
using U=std::uint32_t;
using Digest=std::array<std::uint8_t,32>;
inline U R(U x,int n){return (x>>n)|(x<<(32-n));}
inline void Block(std::array<U,8>& h,const std::uint8_t* p){
 constexpr U K[]={0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
  0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
  0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
  0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
  0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
  0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
  0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
  0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
 U w[64];
 for(int i=0;i<16;++i){const auto* q=p+i*4;w[i]=(U(q[0])<<24)|(U(q[1])<<16)|(U(q[2])<<8)|U(q[3]);}
 for(int i=16;i<64;++i){const U x=w[i-15],y=w[i-2];w[i]=(R(y,17)^R(y,19)^(y>>10))+w[i-7]+(R(x,7)^R(x,18)^(x>>3))+w[i-16];}
 auto a=h[0],b=h[1],c=h[2],d=h[3],e=h[4],f=h[5],g=h[6],j=h[7];
 for(int i=0;i<64;++i){
  const U t1=j+(R(e,6)^R(e,11)^R(e,25))+((e&f)^(~e&g))+K[i]+w[i];
  const U t2=(R(a,2)^R(a,13)^R(a,22))+((a&b)^(a&c)^(b&c));
  j=g;g=f;f=e;e=d+t1;d=c;c=b;b=a;a=t1+t2;
 }
 h[0]+=a;h[1]+=b;h[2]+=c;h[3]+=d;h[4]+=e;h[5]+=f;h[6]+=g;h[7]+=j;
}
inline Digest Hash(const std::uint8_t* data,std::size_t size){
 std::array<U,8> state={0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
 std::size_t at=0;
 for(;size-at>=64;at+=64)Block(state,data+at);
 const auto remaining=size-at;
 std::uint8_t tail[128]{};
 if(remaining)std::memcpy(tail,data+at,remaining);
 tail[remaining]=0x80;
 const int end=remaining<56?64:128;
 const std::uint64_t bitLength=std::uint64_t(size)*8;
 for(int i=0;i<8;++i)tail[end-1-i]=std::uint8_t(bitLength>>(8*i));
 Block(state,tail);if(end==128)Block(state,tail+64);
 Digest out{};
 for(int i=0;i<32;++i)out[i]=std::uint8_t(state[i/4]>>(24-8*(i%4)));
 return out;
}
template<class Char> inline bool Matches(const Digest& digest,const Char* lowerHex,int length){
 constexpr char hex[]="0123456789abcdef";
 if(!lowerHex||length!=64)return false;
 for(int i=0;i<32;++i)if(lowerHex[2*i]!=hex[digest[i]>>4]||lowerHex[2*i+1]!=hex[digest[i]&15])return false;
 return true;
}
}
