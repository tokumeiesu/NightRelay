import datetime as dt
from transit_transfer import plan_transfer,identity
now=dt.datetime(2026,12,15,0,0,10,tzinfo=dt.timezone.utc)
doc={'timezone':'UTC','stops':{x:{'position':[0,0]} for x in ['a','b','c']},'routes':{'r':{'mode':'bus'},'s':{'mode':'rail'}},'trips':{'one':{'route':'r','service':'yes','times':[[1,'a',0,30],[2,'b',200,220]],'stopRules':{'1':[True,True],'2':[True,True]}},'two':{'route':'s','service':'yes','times':[[1,'b',330,360],[2,'c',550,580]],'stopRules':{'1':[True,True],'2':[True,True]}}}}
v={'trip':'one','serviceDate':'2026-12-15','motion':[{'stop':'a','pickup':True},{'stop':'a','pickup':True}]}
p=plan_transfer(doc,[v],'feed',now,lambda *x:True,lambda *x:0,[0,0]);assert p['first']==identity('feed','one','2026-12-15') and p['transfer']=='b' and p['destination']=='c'
doc['trips']['two']['times'][0][3]=310;assert plan_transfer(doc,[v],'feed',now,lambda *x:True,lambda *x:0,[0,0]) is None
print('PASS exact-stop two-leg NPC transfer plan, minimum transfer time')
