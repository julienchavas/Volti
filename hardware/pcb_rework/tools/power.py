# Hand power copper (top unless noted). mm, y up.
T=[]; V=[]; F=[]   # F: (polygon pts, layer, net)
def path(net,w,layer,*pts):
    for a,b in zip(pts,pts[1:]): T.append((a[0],a[1],b[0],b[1],w,layer,net))
def via(net,x,y,d=0.6,h=0.3): V.append((x,y,d,h,net))
def fill(net,layer,pts): F.append((pts,layer,net))
TOP,BOT=1,2
# --- input: J_PWR_IN -> F1 -> Q_RP
path('VIN_RAW',1.8,TOP,(3.6,33.4),(7.4,37.2),(14.2,37.2),(15.0,38.0))
path('VIN_FUSE',1.6,TOP,(15.0,35.15),(15.0,33.5))
# --- VIN_PROT band (Q_RP.S <-> Q_AMP.S <-> C_BULK <-> DZ_RP, gate-cluster tops, Q_EN.E, C_IN stack)
fill('VIN_PROT',TOP,[(5.62,22.6),(9.4,22.6),(9.4,22.05),(16.2,22.05),(16.2,23.4),(18.09,23.4),(18.09,21.44),
  (23.25,21.44),(23.25,23.47),(25.04,23.47),(25.04,20.8),(22.9,20.8),(22.9,19.5),(22.2,19.5),(22.2,19.82),
  (20.83,19.82),(20.83,18.95),(19.97,18.95),(19.97,19.82),(19.55,19.82),(19.55,17.35),(18.85,17.35),(18.85,19.82),
  (13.51,19.82),(13.51,17.0),(11.91,17.0),(11.91,19.1),(9.99,19.1),(5.62,19.6)])
path('VIN_PROT',0.8,TOP,(8.9,22.6),(8.9,28.4),(9.65,29.04))        # TVS
path('VIN_PROT',1.2,TOP,(24.29,22.6),(24.29,24.6))                    # C_IN2 -> C_IN1
path('VIN_PROT',0.8,TOP,(24.29,24.6),(23.0,26.5))                     # -> C_IN_HF
path('VIN_PROT',0.6,TOP,(23.0,26.5),(22.96,27.6))                     # -> U4.VIN
# --- amp switch output
path('AMP_VOUT',2.2,TOP,(12.2,12.8),(6.0,15.6),(3.6,15.6))
# --- buck 5V
path('GND',0.6,TOP,(21.6,26.5),(21.7,27.6))                           # C_IN_HF.GND -> PGND
path('GND',1.2,TOP,(21.11,22.6),(21.11,24.6))
path('GND',0.6,TOP,(21.11,25.2),(21.6,26.2))
for y in (22.6,24.0): path('GND',0.6,TOP,(19.7,y),(20.6,y)); via('GND',19.7,y)
for x in (22.8,23.6,24.4):
    for y in (30.7,31.9): via('GND',x,y)
path('BUCK_SW',0.6,TOP,(21.7,34.3),(21.6,36.1))
path('BUCK_SW',1.4,TOP,(21.6,36.1),(20.0,39.5))
path('BUCK_BOOT',0.4,TOP,(22.96,34.3),(23.0,36.1))
path('BUCK_VCC',0.4,TOP,(24.24,34.3),(24.3,36.1))
path('GND',0.4,TOP,(25.7,36.1),(25.7,37.1)); via('GND',25.7,37.1)
fill('5V_BUCK',TOP,[(27.0,40.45),(32.26,40.45),(32.26,41.94),(31.2,41.94),(31.2,42.6),(29.2,42.6),(29.2,41.94),(27.0,41.94)])
path('5V_BUCK',0.3,TOP,(26.9,39.3),(26.9,35.2),(27.5,34.45))
for x in (29.0,31.4): path('GND',0.6,TOP,(x,38.0),(x,36.6)); via('GND',x,36.6)
path('5V_SYS',1.0,TOP,(34.6,43.5),(36.95,43.5))
# --- ground drops for power parts
for (x,y) in ((1.0,23.4),(2.8,23.4),(1.0,20.6),(2.8,20.6)): via('GND',x,y)
path('GND',0.4,TOP,(9.65,34.2),(9.65,35.4)); via('GND',9.65,35.4)
path('GND',0.4,TOP,(10.6,26.6),(11.4,27.5)); via('GND',11.4,27.5)
# --- ESP32 exposed pad drops (outside the cluster)
for (x,y,px) in ((42.3,17.5,43.19),(42.3,20.3,43.19),(46.9,17.5,45.98),(46.9,20.3,45.98)):
    path('GND',0.4,TOP,(x,y),(px,y)); via('GND',x,y)
