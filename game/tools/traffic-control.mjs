// Certified traffic-control metadata from a separate source, not inferred from geometry.
// No signal timing is fabricated; unknown phase, lane or junction means hold.
export class JunctionControl {
 constructor(){this.reservations=new Map();}
 tryEnter(now,vehicle,move,evidence){
  if(!Number.isFinite(now)||typeof vehicle!=='string'||!move?.junction||!move?.incomingLane||!move?.outgoingLane||evidence?.verified!==true||evidence?.junction!==move.junction||evidence?.incomingLane!==move.incomingLane||evidence?.outgoingLane!==move.outgoingLane||evidence?.allowed!==true||!Number.isFinite(evidence.validUntil)||!Number.isFinite(evidence.validFrom)||now<evidence.validFrom||now>=evidence.validUntil||evidence.phase!=='green')return false;
  const holder=this.reservations.get(move.junction);if(holder&&holder!==vehicle)return false;
  this.reservations.set(move.junction,vehicle);return true;
 }
 leave(junction,vehicle,cleared){if(cleared!==true||this.reservations.get(junction)!==vehicle)return false;this.reservations.delete(junction);return true;}
}
// Hysteresis and ownership transfer: failed promotion keeps Mass state; physical agent
// owns the record until confirmed demotion. This reference ledger has no UE actor side effects.
export class TrafficLOD {
 constructor(){this.agents=new Map();}
 add(id,state){if(this.agents.has(id)||!Number.isFinite(state.s)||!Number.isFinite(state.speed))throw Error('invalid agent');this.agents.set(id,{...state,owner:'mass'});}
 update(id,distance,spawn,retire){const a=this.agents.get(id);if(!a||!Number.isFinite(distance)||distance<0)return false;
  if(a.owner==='mass'&&distance<=80){const handle=spawn({...a});if(!handle)return false;a.owner='chaos';a.handle=handle;return true;}
  if(a.owner==='chaos'&&distance>120){const state=retire(a.handle);if(!state||!Number.isFinite(state.s)||!Number.isFinite(state.speed)||state.s<0||state.speed<0)return false;a.s=state.s;a.speed=state.speed;a.owner='mass';delete a.handle;return true;}return false;
 }
}
