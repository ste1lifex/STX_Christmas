"""Generate 16:9 hardware plates. Requires matplotlib and a CJK font."""
from pathlib import Path
import os, matplotlib as mpl
mpl.use('Agg')
from matplotlib import pyplot as plt, patches as patch, font_manager as fm
mpl.rcParams.update({'svg.fonttype':'path','svg.hashsalt':'stx','axes.unicode_minus':False})
os.chdir(Path(__file__).resolve().parent)
ink='#172520';paper='#eeede5';g='#34624f';mute='#607369';copper='#9e542e';yellow='#e6f49f';blue='#1a62ab';red='#c84334'
def start(name,small):
 global ax,fig
 fig=plt.figure(figsize=(19.2,10.8),dpi=100,facecolor=paper)
 ax=fig.add_axes([0,0,1,1]);ax.set(xlim=(0,1920),ylim=(1080,0));ax.axis('off')
 txt(100,80,'STX CHRISTMAS    /    STELLIFEX',26,g);txt(1820,80,small,27,g,'right')
 line([(100,120),(1820,120)],'#acb8ad',2)
 txt(97,199,name,54,ink,b=True)
def save(n):
 for ext in ['svg','png']:fig.savefig(n+'.'+ext,metadata={'Date':None} if ext=='svg' else None)
 plt.close(fig)
def txt(x,y,s,n=32,col=ink,align='left',b=False):
 p=Path('C:/Windows/Fonts/HarmonyOS_Sans_SC_'+('Bold' if b else 'Regular')+'.ttf')
 font=fm.FontProperties(fname=str(p)) if p.exists() else fm.FontProperties(family='Noto Sans CJK SC',weight='bold' if b else 'normal')
 ax.text(x,y,s,fontsize=n*.72,color=col,ha=align,va='center',fontproperties=font,zorder=10)
def line(pts,col=ink,w=5):
 ax.plot(*zip(*pts),lw=w*.72,color=col,solid_capstyle='round',solid_joinstyle='round',zorder=4)
def box(x,y,w,h,col,r=0,edge=None,z=3):
 ax.add_patch(patch.FancyBboxPatch((x,y),w,h,boxstyle='round,pad=0,rounding_size='+str(r),fc=col,ec=edge or col,lw=2,zorder=z))
def dot(x,y,r,col=ink,z=5):ax.add_patch(patch.Circle((x,y),r,fc=col,ec='none',zorder=z))
def res(x,y,v=False):
 box(x-(18 if v else 70),y-(70 if v else 18),36 if v else 140,140 if v else 36,paper,1,ink,6)
def ground(x,y):
 for j in range(3):line([(x-36+j*12,y+j*13),(x+36-j*12,y+j*13)],ink,4)
def sch():
 start('拿三极管当开关','灯串驱动    /    S8050')
 line([(125,580),(706,580)],blue,6);dot(125,580,10,blue)
 txt(120,520,'D7  /  GPIO13',32,blue,b=True)
 res(350,580);txt(350,640,'R1   470 Ω',31,ink,'center')
 line([(521,580),(521,850),(839,850),(839,704),(706,623)])
 dot(521,580,10,blue);res(521,727,True);txt(472,727,'R2   10 kΩ',31,ink,'right')
 line([(706,497),(706,662)],ink,12)
 line([(706,538),(839,454),(839,421)],g,6)
 ax.add_patch(patch.Polygon([(833,700),(781,691),(800,659)],fc=ink,zorder=6))
 txt(655,537,'B',32);txt(858,464,'C',32,g);txt(862,703,'E',32)
 txt(845,581,'S8050',42,ink,b=True);txt(847,631,'NPN',27,mute)
 line([(839,323),(839,266),(613,266)],red,6);dot(613,266,9,red);txt(576,266,'5 V',36,red,'right',True)
 box(700,323,278,98,ink,10);txt(839,371,'灯串（含限流）',32,paper,'center')
 dot(839,850,9);ground(839,850);txt(900,854,'GND',32)
 line([(1100,270),(1100,885)],'#acb8ad',2)
 txt(1190,300,'PWM   /   1 kHz',43,g,b=True)
 txt(1190,376,'一个周期 1 毫秒',32,mute)
 for i,d in enumerate([.25,.75]):
  y=558+i*225
  txt(1190,y-83,f'{int(d*100)}%',38,ink,b=True);txt(1190,y-18,['较暗','较亮'][i],30,g)
  for k in range(3):
   x=1330+k*160;box(x,y-100,160*d,100,'#c9dfbb')
   line([(x,y),(x,y-100),(x+160*d,y-100),(x+160*d,y),(x+160,y)],g,5)
 txt(1190,867,'浅色区域是每次接通的时间。',31,mute)
 save('S8050原理图')
def board():
 start('元件面','40 × 60 mm    /    2.54 mm 孔距')
 for side,ox in enumerate([139,752]):
  def pos(key):return (ox+((int(key[1:])-1) if side else (14-int(key[1:])))*29,315+(84-ord(key[0]))*29)
  box(ox-32,271,440,640,'#155c49',18)
  txt(ox-32,199,'焊接面',54,ink,'left',True) if side else None;txt(ox+156,205,'左右翻转',30,g,'left',True) if side else None
  for i in range(1,15):
   x,y=pos('T'+str(i));txt(x,289,str(i),17,'#e0e9dc','center')
   for j in range(20):
    y=315+j*29;dot(x,y,8,'#73a890',3);dot(x,y,4.6,'#103d33',3)
    if i==1:txt(ox-17,y,chr(84-j),16,paper,'center')
  def wire(keys,color,w=8):
   pts=[pos(k) if isinstance(k,str) else k for k in keys]
   line(pts,color,w)
   for k,p in zip(keys,pts):
    if isinstance(k,str):dot(*p,10,paper);dot(*p,7,color,6)
  if not side:
   for a,b,r in [('Q5','K5','R1'),('K4','F4','R2')]:
    wire([a,b],paper,4);x,y=pos(a);h=pos(b)[1]-y
    box(x-13,y+h/2-45,26,90,'#99d3eb',8,z=6);txt(x,y+h/2,r,17,ink,'center',True)
   for i,k in enumerate(['L7','K7','J7']):
    x,y=pos(k);line([(x,y),(x-64,y+(1-i)*14)],paper,5);txt(x+24,y,'CBE'[i],20,paper,'center',True)
   box(x-112,y-70,71,83,ink,7,z=7);txt(x-78,y-29,'8050',21,paper,'center',True)
   for k,s,col in [('Q11','灯 +','#ffa08b'),('Q6','灯 −',yellow)]:
    x,y=pos(k);dot(x,y,10,col);txt(x,y-37,s,22,paper,'center',True)
  else:
   wire(['T6',(ox+280,315),'Q11',(ox+360,436),(ox+360,837),'B1'],'#fc7157')
   wire(['Q6',(ox+247,452),(ox+247,529),'L7'],'#61edbd')
   wire(['K4','K5','K7'],yellow)
   wire(['J7',(ox+200,677),'F4','F1'],'#11191c')
   wire(['Q5',(ox-23,402)],'#66bbff')
   for k,s in [('T6','5 V'),('Q5','D7'),('J7','GND')]:
    x,y=pos(k);txt(x-19,y+(-27 if k=='Q5' else 25),s,21,paper,'right',True)
 txt(1290,296,'引脚与孔位',33,g,b=True);txt(1810,296,'5 V   T6 / Q11 / B1',26,red,'right',True)
 for j,(k,v) in enumerate([('R1   470 Ω','Q5 — K5'),('R2   10 kΩ','K4 — F4'),('S8050','L7  /  K7  /  J7'),('','C       B       E')]):
  y=365+j*60;txt(1290,y,k,29,ink);txt(1810,y,v,29,ink,'right')
 line([(1290,604),(1815,604)],'#acb8ad',2)
 for j,(k,v,c) in enumerate([('蓝线   D7','Q5',blue),('灯串正极   +','Q11',red),('灯串负极   −','Q6',g),('公共地   GND','J7  /  F4  /  F1',ink)]):
  y=668+j*66;txt(1290,y,k,30,c,b=True);txt(1810,y,v,29,ink,'right')
 save('洞洞板焊接图')
if __name__=='__main__':sch();board()



