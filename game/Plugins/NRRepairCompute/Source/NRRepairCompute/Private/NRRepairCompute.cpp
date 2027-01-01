#include "NRRepairCompute.h"
#include "Modules/ModuleManager.h"
#include "Interfaces/IPluginManager.h"
#include "GlobalShader.h"
#include "ShaderParameterStruct.h"
#include "RenderGraphBuilder.h"
#include "RenderGraphUtils.h"
#include "RHIGPUReadback.h"
#include "RenderingThread.h"
#include "Containers/Ticker.h"
#include "Misc/Paths.h"
#include "RHI.h"
class FNRRoadCS : public FGlobalShader {
 DECLARE_GLOBAL_SHADER(FNRRoadCS);
 SHADER_USE_PARAMETER_STRUCT(FNRRoadCS,FGlobalShader);
 BEGIN_SHADER_PARAMETER_STRUCT(FParameters,)
 SHADER_PARAMETER(uint32,Count)
 SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<float4>,Edges)
 SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<float4>,Meta)
 SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<float4>,Triangles)
 SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<float2>,Result)
 END_SHADER_PARAMETER_STRUCT()
 static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& P){return IsFeatureLevelSupported(P.Platform,ERHIFeatureLevel::SM5);}
};
IMPLEMENT_GLOBAL_SHADER(FNRRoadCS,"/NRRepairCompute/RoadHole.usf","MainCS",SF_Compute);
class FNRRepairComputeModule : public IModuleInterface {
 public: void StartupModule() override {auto P=IPluginManager::Get().FindPlugin(TEXT("NRRepairCompute"));if(P)AddShaderSourceDirectoryMapping(TEXT("/NRRepairCompute"),FPaths::Combine(P->GetBaseDir(),TEXT("Shaders")));}
};
IMPLEMENT_MODULE(FNRRepairComputeModule,NRRepairCompute)
struct FNRReadbackState {
 TUniquePtr<FRHIGPUBufferReadback> Readback; TArray<FVector2f> Out; TAtomic<bool> Ready{false}; int32 Count=0;
};
void NRDispatchRoadHoles(TArray<FVector4f> Edges,TArray<FVector4f> Meta,TArray<FVector4f> Triangles,TFunction<void(TArray<FVector2f>)> Complete){
 check(IsInGameThread());
 if(Edges.Num()==0||Edges.Num()!=Meta.Num()||Edges.Num()>65536||Triangles.Num()!=Edges.Num()*16||GMaxRHIFeatureLevel<ERHIFeatureLevel::SM5){Complete({});return;}
 auto State=MakeShared<FNRReadbackState,ESPMode::ThreadSafe>();State->Count=Edges.Num();
 ENQUEUE_RENDER_COMMAND(NRRepairDispatch)([State,Edges=MoveTemp(Edges),Meta=MoveTemp(Meta),Triangles=MoveTemp(Triangles)](FRHICommandListImmediate& RHICmdList){
  FRDGBuilder Graph(RHICmdList);auto* P=Graph.AllocParameters<FNRRoadCS::FParameters>();P->Count=State->Count;
  auto E=CreateStructuredBuffer(Graph,TEXT("NR.Edges"),sizeof(FVector4f),Edges.Num(),Edges.GetData(),Edges.Num()*sizeof(FVector4f));
  auto M=CreateStructuredBuffer(Graph,TEXT("NR.Meta"),sizeof(FVector4f),Meta.Num(),Meta.GetData(),Meta.Num()*sizeof(FVector4f));
  auto R=Graph.CreateBuffer(FRDGBufferDesc::CreateStructuredDesc(sizeof(FVector2f),State->Count),TEXT("NR.RepairResult"));
  auto T=CreateStructuredBuffer(Graph,TEXT("NR.Triangles"),sizeof(FVector4f),Triangles.Num(),Triangles.GetData(),Triangles.Num()*sizeof(FVector4f));
  P->Triangles=Graph.CreateSRV(T);P->Edges=Graph.CreateSRV(E);P->Meta=Graph.CreateSRV(M);P->Result=Graph.CreateUAV(R);
  TShaderMapRef<FNRRoadCS> Shader(GetGlobalShaderMap(GMaxRHIFeatureLevel));
  FComputeShaderUtils::AddPass(Graph,RDG_EVENT_NAME("NR Road hole candidates"),Shader,P,FIntVector(FMath::DivideAndRoundUp(State->Count,64),1,1));
  State->Readback=MakeUnique<FRHIGPUBufferReadback>(TEXT("NR.RepairReadback"));AddEnqueueCopyPass(Graph,State->Readback.Get(),R,State->Count*sizeof(FVector2f));Graph.Execute();
 });
 // One short render command per tick; no GPU wait on game thread. State owns the readback until ready.
 FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([State,Complete=MoveTemp(Complete)](float) mutable {
  if(State->Ready.Load()){Complete(MoveTemp(State->Out));return false;}
  ENQUEUE_RENDER_COMMAND(NRRepairPoll)([State](FRHICommandListImmediate&){if(State->Ready.Load()||!State->Readback||!State->Readback->IsReady())return;const uint32 Bytes=State->Count*sizeof(FVector2f);const void* Src=State->Readback->Lock(Bytes);if(Src){State->Out.SetNumUninitialized(State->Count);FMemory::Memcpy(State->Out.GetData(),Src,Bytes);State->Readback->Unlock();}State->Readback.Reset();State->Ready.Store(true);});return true;
 }),.02f);
}
