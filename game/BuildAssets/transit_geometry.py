"""Original schematic dynamic vehicle models. Not real-world map assets or liveries.
Coordinates are centimetres, X forward, Z up. OBJ export remaps to Y-up.
"""
import math,pathlib
class Model:
    def __init__(self):self.v=[];self.f=[]
    def box(self,x,y,z,l,w,h):
        i=len(self.v)+1;self.v.extend((x+a*l/2,y+b*w/2,z+c*h/2) for a,b,c in [(-1,-1,-1),(1,-1,-1),(1,1,-1),(-1,1,-1),(-1,-1,1),(1,-1,1),(1,1,1),(-1,1,1)])
        self.f.extend(tuple(i+j for j in f) for f in [(0,3,2,1),(4,5,6,7),(0,1,5,4),(1,2,6,5),(2,3,7,6),(3,0,4,7)])
    def wheel(self,x,y,z,r,w):
        i=len(self.v)+1;n=16
        for s in (-1,1):self.v.extend((x+r*math.cos(j*2*math.pi/n),y+s*w/2,z+r*math.sin(j*2*math.pi/n)) for j in range(n))
        self.f.extend([tuple(i+j for j in range(n)),tuple(i+n+j for j in reversed(range(n)))])
        self.f.extend((i+j,i+n+j,i+n+(j+1)%n,i+(j+1)%n) for j in range(n))
    def write(self,path):
        # OBJ importer requires a valid UV index for every face corner. Use a
        # separate planar chart per polygon and explicit flat normals; fan
        # triangulation is safe for these convex boxes and wheel faces.
        vertices=[(x,z,-y) for x,y,z in self.v]
        with open(path,'w',encoding='ascii') as f:
            f.write('# Night Relay original schematic vehicle, no third-party data\n')
            for v in vertices:f.write('v %.5f %.5f %.5f\n'%v)
            uv_index=0
            for normal_index,face in enumerate(self.f,1):
                points=[vertices[i-1] for i in face]
                a,b,c=points[:3]
                u=[b[i]-a[i] for i in range(3)];v=[c[i]-a[i] for i in range(3)]
                n=(u[1]*v[2]-u[2]*v[1],u[2]*v[0]-u[0]*v[2],u[0]*v[1]-u[1]*v[0])
                length=math.sqrt(sum(q*q for q in n))
                if length<=1e-8:raise ValueError('Degenerate vehicle polygon')
                n=tuple(q/length for q in n)
                axes=[i for i in range(3) if i!=max(range(3),key=lambda j:abs(n[j]))]
                # One metre per UV unit preserves proportions and nonzero area.
                for pt in points:f.write('vt %.8f %.8f\n'%(pt[axes[0]]/100,pt[axes[1]]/100))
                f.write('vn %.8f %.8f %.8f\n'%n)
                for j in range(1,len(face)-1):
                    f.write('f '+' '.join(f'{face[k]}/{uv_index+k+1}/{normal_index}' for k in (0,j,j+1))+'\n')
                uv_index+=len(face)

def models():
    def cabin(m,length,width,height,door):
        m.box(0,0,65,length,width,20);m.box(0,0,height,length,width,20)
        for x in (-length/2+8,length/2-8):m.box(x,0,(height+65)/2,16,width,height-65)
        # Side panels leave one door opening on each side; separate runtime door mesh.
        for y in (-width/2+5,width/2-5):
            for left,right in [(-length/2,door-65),(door+65,length/2)]:
                m.box((left+right)/2,y,112,right-left,10,74)
                m.box((left+right)/2,y,height-30,right-left,10,40)
            for x in range(int(-length/2+45),int(length/2-20),125):
                if abs(x-door)>80:m.box(x,y,(height+65)/2,12,10,height-65)
            for x in range(int(-length/2+100),int(length/2-80),100):
                if abs(x-door)>115:
                    m.box(x,y*.62,108,48,45,10);m.box(x-21,y*.62,136,8,45,60)
    bus=Model();cabin(bus,1100,250,295,350)
    for x in (-350,350):
        for y in (-113,113):bus.wheel(x,y,48,48,30)
    rail=Model();cabin(rail,1800,280,325,0)
    for x in (-600,-420,420,600):
        for y in (-105,105):rail.wheel(x,y,42,42,25)
    plane=Model();plane.box(0,0,175,850,115,115);plane.box(310,0,175,150,95,100);plane.box(0,0,145,215,1050,24);plane.box(-345,0,195,140,340,20);plane.box(-345,0,252,130,22,135)
    for x,y in [(220,0),(-45,-90),(-45,90)]:plane.wheel(x,y,32,30,18)
    boat=Model();boat.box(0,0,0,660,190,95);boat.box(-70,0,75,280,170,65);boat.box(-200,0,140,110,160,65)
    foliage=landscape_models()
    return {**{'SM_TransitBus':bus,'SM_TransitRail':rail,'SM_TransitAircraft':plane,'SM_TransitBoat':boat},**foliage}

def landscape_models():
    import random
    rng=random.Random(251)
    shed=Model()
    for x in [-500.,500.]:
        for i in range(9):
            arch=math.pi*i/8;shed.v.append((x,300*math.cos(arch),225*math.sin(arch)+90))
    for i in range(8):
        j=i+1;shed.f.extend([(j,j+1,j+10),(j,j+10,j+9),(j+10,j+1,j),(j+9,j+10,j)])
    shed.box(0,-297,45,1000,6,90);shed.box(0,297,45,1000,6,90)
    return {'SM_NRTunnelGreenhouse':shed}

def export(directory):
    directory=pathlib.Path(directory);directory.mkdir(parents=True,exist_ok=True)
    assets=models()
    for name,model in assets.items():
        if name.startswith('SM_NR'):
            # Interchange's OBJ pipeline preserves file Z-up for these static
            # meshes. Cancel the existing transit exporter remap only here.
            model.v=[(x,-z,y) for x,y,z in model.v]
        model.write(directory/(name+'.obj'))
    return [directory/(name+'.obj') for name in assets]
