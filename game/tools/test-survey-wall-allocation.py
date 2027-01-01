from nagasaki_lidar import fair_wall_budget
groups=[list(range(10000)),list(range(10000,10200)),[],list(range(10200,10500))]
assert [len(x) for x in fair_wall_budget(groups,7)]==[3,2,0,2]
assert [x[0] if x else None for x in fair_wall_budget(groups,3)]==[0,10000,None,10200]
assert sum(map(len,fair_wall_budget(groups)))==380
assert fair_wall_budget(groups,0)==[[],[],[],[]]
assert fair_wall_budget([[1],[2,3,4],[5,6,7]],5)==[[1],[2,3],[5,6]]
print('PASS bounded measured faces are shared across buildings, not first-catalog entries only')
