import assert from 'node:assert/strict';
import {readFile} from 'node:fs/promises';
const get=p=>readFile(new URL('../'+p,import.meta.url),'utf8');
const [pc,body,game,ini,settings,native,map]=await Promise.all([
 get('Source/NightRelay/NRVehicleController.cpp'),get('Source/NightRelay/NRPlayerRoadPawn.cpp'),
 get('Source/NightRelay/NRGameMode.cpp'),get('Config/DefaultInput.ini'),get('Config/DefaultGame.ini'),
 get('Source/NightRelay/NightRelay.Build.cs'),get('Source/NightRelay/NRMapProjection.h')]);
const spawn=pc.slice(pc.indexOf('void ANRVehicleController::SpawnRoadVehicle(bool Bus)'),pc.indexOf('void ANRVehicleController::InteractVehicle()'));
const interact=pc.slice(pc.indexOf('void ANRVehicleController::InteractVehicle()'),pc.indexOf('void ANRVehicleController::Drive'));
for(const [key,act] of [['V','VehicleSpawn'],['E','VehicleInteract'],['R','VehicleReverse'],['M','WorldMap']]){
 assert(ini.includes('ActionName="'+act+'",Key='+key));
 assert(pc.includes('"'+act+'"'));
}
assert(settings.includes('/Engine/BasicShapes'));
assert.match(native,/PrivateDefinitions\.Add\(\"NR_WITH_CHAOS=/);
assert(!spawn.includes('#if NR_WITH_CHAOS'));
assert.match(spawn,/!SpawnOptionalChaos[\s\S]+ANRPlayerRoadPawn::FindSpawn[\s\S]+SpawnActor<ANRPlayerRoadPawn>/);
assert.match(interact,/Possess\(V\)[\s\S]+if\(GetPawn\(\)!=V\)[\s\S]+SetViewTarget\(V\)/);
assert.match(interact,/CanExit\(\)[\s\S]+OverlapBlockingTestByChannel[\s\S]+Possess\(C\)/);
assert.match(interact,/No clear exit space/);
assert.match(pc,/Road->SetDrivingInput\(Power,CraftRight,bReverse,bHandbrake,Menu\)/);
assert.match(body,/Chassis->MoveComponent\(Next-Before,NextRot.Quaternion\(\),true,&Hit/);
assert.match(body,/!Ground\.supported\|\|!NRRoadCar::Reachable/);
assert.match(body,/OverlapBlockingTestByChannel\(Supported/);
assert.match(game,/Stop and exit the vehicle before warping/);
assert.match(game,/RoadCar->RebaseToRoad/);
assert.match(game,/RoadDrivingStatus/);
assert.match(game,/TryMapPlayerLocation/);
assert.match(map,/validGeo/);
console.log('PASS driving activation via actual V/E/controls, default cooked body, swept pawn and safe region/warp integration (source checks)');
