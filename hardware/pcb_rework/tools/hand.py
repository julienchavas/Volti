# Hand-routed copper (analog zone + codec fanout). Units mm, y up.
T=[]; V=[]
def path(net,w,layer,*pts):
    for a,b in zip(pts,pts[1:]): T.append((a[0],a[1],b[0],b[1],w,layer,net))
def via(net,x,y,d=0.6,h=0.3): V.append((x,y,d,h,net))
TOP,BOT=1,2
S=0.2   # digital escape width
A=0.25  # analog signal width
# ---------- codec west face (digital, GND side) ----------
# removed (engine routes): path('I2S_MCLK',S,TOP,(68.469,22.748),(67.85,22.748),(67.85,25.9),(66.9,25.9))
path('CODEC_DVDD',0.25,TOP,(68.469,22.299),(67.1,22.299))
path('CODEC_DVDD',0.25,TOP,(68.469,21.849),(67.3,21.849),(67.1,22.05))
path('CODEC_DVDD',0.3,TOP,(67.1,22.15),(67.1,24.9))
path('GND',0.2,TOP,(68.469,21.4),(66.0,21.4),(65.7,21.7),(65.7,23.6))
path('GND',0.3,TOP,(65.7,22.9),(64.85,22.9)); via('GND',64.85,22.9)
# removed (engine routes): path('I2S_BCK',S,TOP,(68.469,20.948),(66.6,20.948))
# removed (engine routes): path('I2S_DOUT',S,TOP,(68.469,20.498),(66.6,20.498))
# removed (engine routes): path('I2S_WS',S,TOP,(68.469,20.048),(66.6,20.048))
# removed (engine routes): path('I2S_DIN',S,TOP,(69.048,19.469),(66.6,19.469))
# north face digital
# removed (engine routes): path('I2C_SCL',S,TOP,(69.048,23.333),(69.048,23.9),(68.4,24.55),(68.4,26.4),(66.9,26.4))
# removed (engine routes): path('I2C_SDA',S,TOP,(69.498,23.333),(69.498,24.3),(68.9,24.9),(68.9,26.9),(66.9,26.9))
path('CODEC_CE',S,TOP,(69.947,23.333),(69.95,25.05))
path('GND',0.3,TOP,(69.95,26.55),(69.95,27.6)); via('GND',69.95,27.6)
# GND tie (R_GND_TIE straddles the split)
path('GND',0.3,TOP,(66.85,18.3),(66.0,18.3)); via('GND',66.0,18.3)
path('AGND',0.3,TOP,(68.35,18.3),(68.4,16.9)); via('AGND',68.4,16.9)
path('AGND',0.3,TOP,(69.6,16.6),(68.4,16.9))
# ---------- codec analog ----------
# EP + AGND pins
for (x,y) in ((69.8,20.8),(71.0,20.8),(69.8,22.0),(71.0,22.0)): via('AGND',x,y)
path('AGND',0.2,TOP,(71.299,19.469),(71.299,20.4))
path('AGND',0.2,TOP,(72.333,21.4),(71.4,21.4))
# VREF
path('CODEC_VREF',A,TOP,(69.947,19.469),(69.947,18.3))
# outputs
path('CODEC_LOUT1',A,TOP,(70.849,19.469),(70.849,18.0),(72.9,18.0))
path('CODEC_ROUT1',A,TOP,(70.4,19.469),(70.4,16.5),(72.2,16.5))
path('OUT_L',A,TOP,(74.3,18.0),(84.0,18.0),(86.05,20.05),(86.4,20.05))
path('OUT_R',A,TOP,(73.6,16.5),(85.3,16.5),(86.35,17.55))
path('OUT_R',A,TOP,(73.6,16.5),(73.6,5.0),(74.06,4.5),(74.06,3.65))
path('OUT_L',A,BOT,(86.4,20.05),(84.2,17.85),(84.2,8.0),(79.9,3.7),(79.14,3.65))
path('AGND',0.3,TOP,(81.0,19.5),(81.0,20.4)); via('AGND',81.0,20.4)
path('AGND',0.3,TOP,(81.0,15.0),(81.0,14.1)); via('AGND',81.0,14.1)
# east face refs
path('CODEC_VMID',S,TOP,(72.333,22.299),(72.9,22.299),(73.45,22.85),(73.45,23.3))
path('CODEC_VMID',0.3,TOP,(73.45,23.3),(73.45,24.6))
path('AGND',0.3,TOP,(74.85,23.3),(74.85,24.6)); path('AGND',0.3,TOP,(74.85,23.95),(75.75,23.95)); via('AGND',75.75,23.95)
path('CODEC_ADCVREF',S,TOP,(72.333,21.849),(73.9,21.849))
path('AGND',0.3,TOP,(75.3,21.85),(76.2,22.3)); via('AGND',76.2,22.3)
path('CODEC_AVDD',0.25,TOP,(72.333,20.948),(73.4,20.948))
path('CODEC_AVDD',0.25,TOP,(72.333,20.498),(73.4,20.498))
path('CODEC_AVDD',0.3,TOP,(73.4,20.7),(76.3,20.7))
path('AGND',0.3,TOP,(73.4,19.3),(74.8,19.3),(75.8,19.3)); via('AGND',75.8,19.3)
# A3V3 to ferrite: top -> via V2 -> bottom -> J_AUDIO_IN.1 (TH)
path('A3V3',0.3,TOP,(77.7,20.7),(78.6,21.6),(84.6,21.6)); via('A3V3',84.6,21.6)
path('A3V3',0.4,BOT,(84.6,21.6),(84.6,28.25),(86.4,30.05))
# inputs
path('CODEC_LIN1',A,TOP,(70.849,23.333),(70.849,27.3),(76.3,27.3))
path('CODEC_RIN1',A,TOP,(71.299,23.333),(71.299,25.9),(76.3,25.9))
path('IN_L',A,TOP,(77.7,27.3),(82.5,27.3),(84.75,25.05),(86.4,25.05))
path('IN_R',A,TOP,(77.7,25.9),(81.5,25.9),(84.85,22.55),(86.4,22.55))
# ---------- A3V3 LDO ----------
path('5V_SYS',0.4,TOP,(66.0,33.6),(75.3,33.6),(76.6,32.3))
path('5V_SYS',0.4,TOP,(76.6,32.3),(78.4,32.35))
path('5V_SYS',0.25,TOP,(78.4,32.35),(77.5,32.35),(77.5,30.45),(78.4,30.45))
path('AGND',0.3,TOP,(78.4,31.4),(79.5,31.4)); via('AGND',79.5,31.4)
path('AGND',0.3,TOP,(76.6,30.9),(76.6,29.9)); via('AGND',76.6,29.9)
path('A3V3',0.4,TOP,(80.6,32.35),(81.8,32.3),(83.15,32.3),(84.3,32.3),(86.4,30.2),(86.4,30.05))
path('AGND',0.3,TOP,(81.8,30.9),(83.15,30.9)); path('AGND',0.3,TOP,(82.475,30.9),(82.475,30.0)); via('AGND',82.475,30.0)
