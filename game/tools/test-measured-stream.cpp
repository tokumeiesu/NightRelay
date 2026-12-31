#include "../Source/NightRelay/NRMeasuredStreamPolicy.h"
#include <cassert>
#include <iostream>
// Reproduce the three leaked Windows aliases, including a second include boundary.
#define GetEnvironmentVariable GetEnvironmentVariableW
#define UpdateResource UpdateResourceW
#define DrawText DrawTextW
#include "../Source/NightRelay/NRWindowsMacroFence.h"
#if defined(GetEnvironmentVariable) || defined(UpdateResource) || defined(DrawText)
#error Windows aliases still active
#endif
#define DrawText DrawTextW
#include "../Source/NightRelay/NRWindowsMacroFence.h"
#ifdef DrawText
#error Fence must be repeatable
#endif
struct UEApiFixture { int GetEnvironmentVariable(){return 1;} void UpdateResource(){} void DrawText(){} };
int main(){
 using namespace NRMeasuredStream;
 UEApiFixture fixture; assert(fixture.GetEnvironmentVariable()==1);fixture.UpdateResource();fixture.DrawText();
 constexpr auto t=For(Role::Terrain),p=For(Role::Primary),f=For(Role::Feature),v=For(Role::VisualOnly);
 static_assert(t.bytes+p.bytes+MaxFeatures*f.bytes==672*MiB);
 static_assert(t.loads+p.loads+MaxFeatures*f.loads==24);
 static_assert(p.sse<f.sse&&p.bytes>t.bytes&&t.bytes>f.bytes);
 static_assert(!f.siblings&&!f.ancestors&&!v.siblings&&!v.ancestors);
 for(int i=-2;i<8;++i)for(int n=0;n<9;++n)for(int flags=0;flags<8;++flags){
 bool ready=flags&1,landing=flags&2,held=flags&4;
 assert(CanStartFeature(ready,landing,held,i,n)==(ready&&!landing&&!held&&i>=0&&i<n&&i<5));
 }
 std::cout<<"PASS repeatable macro fence, cache and request targets, primary priority, 720 feature gate cases\n";
}
