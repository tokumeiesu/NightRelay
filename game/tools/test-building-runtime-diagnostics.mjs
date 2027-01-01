import assert from 'node:assert/strict';
import {readFile} from 'node:fs/promises';
const s=await readFile(new URL('../Source/NightRelay/NRGameMode.cpp',import.meta.url),'utf8');
const diagnostic=s.slice(s.indexOf('const TCHAR* WorkerCode='),s.indexOf('if(TreesOK)P.CanopyRows'));
assert(diagnostic.includes('TryGetStringField(TEXT("workerStatus"),State)')&&diagnostic.includes('WorkerCode=KnownDiagnostic.Code'));
assert(!diagnostic.includes('const auto& Candidate')&&!diagnostic.includes('WorkerCode=*State')&&!diagnostic.includes('stderr')&&!diagnostic.includes('CompositeDir'));
for(const code of ['primary','alternate','cached','no-runtime','runtime-dependency','worker-timeout','worker-error','invalid-result','no-image',
    'rasterRuntimeUnavailable','rasterAnalysisTimedOut','rasterAnalysisFailed','invalidRasterResult','exclusionBudget','candidateAnalysisFailed'])
  assert(diagnostic.includes('TEXT("'+code+'")'),code);
assert(diagnostic.includes('image dependency missing or incompatible; launch from Manager')&&diagnostic.includes('image analysis timed out; retry or copy diagnostics'));
assert(diagnostic.includes('eligib')&&diagnostic.includes('NightRelay building recovery z17/%d/%d worker=%s reason=%s count=%d eligible=%d supplied=%d unresolved=%d'));
assert(diagnostic.indexOf('UE_LOG(LogTemp,Display')<diagnostic.indexOf('!HasPhotoMesh&&!HintsOK&&!HasRecoveryReport'),'logs survive an empty building payload');
assert(diagnostic.includes('P.RecoveryReason=MoveTemp(RecoveryReason)')&&s.includes('Patch->RecoveryReason.IsEmpty()'),'ordinary HUD shows actionable code');
assert(s.includes('partial-z18-aerial-base-tint')&&s.includes('Receipt.Ready(RoofParts->Num(),Checked)&&ExtraReady'),'existing photo proof remains connected');
console.log('PASS ordinary worker result diagnostics: stable code/count logging, empty results, actionable HUD and unchanged roof receipt gate');
