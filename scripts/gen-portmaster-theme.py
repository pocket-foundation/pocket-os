# SPDX-License-Identifier: AGPL-3.0-only
"""Makes the PocketOS theme for PortMaster's own app (docs/portmaster-integration.md §14): theme.json, key pictures, fonts.
Needs Pillow and fontTools. The result is committed; pocket-portmaster-theme puts it on the card.
    python3 scripts/gen-portmaster-theme.py
"""
import json, os, shutil
from PIL import Image, ImageDraw, ImageFont
from fontTools.ttLib import TTFont
from fontTools.varLib.instancer import instantiateVariableFont
ROOT=os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
R=ROOT+'/frontend/assets/'
O=ROOT+'/os/board/common/rootfs-overlay/usr/share/pocketos/portmaster/theme/pocketos'; shutil.rmtree(O,1); os.makedirs(O)
for n,w in(('Medium',500),('Bold',700)):
    f=TTFont(R+'fonts/SpaceGrotesk.ttf'); instantiateVariableFont(f,{'wght':w},inplace=True); f.save(f'{O}/SpaceGrotesk-{n}.ttf')
shutil.copy(R+'fonts/Inter-Regular.ttf',O)
BG='#050a17'; SURF='#1b1e2c'; SURF2='#3a3e50'; TXT='#f6f6fa'; MUT='#b4b9c9'; PLATE='#f6f6fa'; INK='#1a1e2a'; CORAL='#c4432d'; GREEN='#46a040'; YEL='#e0b400'
def rr(w,h,rad,fill,corners=(1,1,1,1),bg=None):
    s=8; im=Image.new('RGBA',(w*s,h*s),(0,0,0,0)); ImageDraw.Draw(im).rounded_rectangle([0,0,w*s-1,h*s-1],rad*s,fill=fill,corners=corners); return im.resize((w,h),Image.LANCZOS)
rr(200,60,20,PLATE).crop((0,0,22,60)).save(O+'/cap60.png')
rr(200,72,22,PLATE).crop((0,0,24,72)).save(O+'/cap72.png')
rr(200,56,18,PLATE).crop((0,0,20,56)).save(O+'/cap56.png')
rr(80,80,30,SURF).save(O+'/panel.png')
rr(74,38,12,'#2f6238').save(O+'/batt.png')
def key(ch,fill,ink,w=44):
    im=Image.new('RGBA',(w+14,44),(0,0,0,0)); im.paste(rr(w,44,15,fill),(14,0)); d=ImageDraw.Draw(im); f=ImageFont.truetype(O+'/SpaceGrotesk-Bold.ttf',20 if w==44 else 17); d.text((14+w/2,22),ch,font=f,fill=ink,anchor='mm'); return im
res={}
for n,ch,fi,ink,w in(('_A','A',CORAL,'#f4f1ee',44),('_B','B',GREEN,'#111213',44),('_X','X',SURF2,TXT,44),('_Y','Y',SURF2,TXT,44),('_START','START',SURF2,TXT,78),('_SELECT','SELECT',SURF2,TXT,84),('_L','L1',SURF2,TXT,50),('_R','R1',SURF2,TXT,50),('_UP','↑',SURF2,TXT,44),('_DOWN','↓',SURF2,TXT,44),('_LEFT','←',SURF2,TXT,44),('_RIGHT','→',SURF2,TXT,44)):
    key(ch,fi,ink,w).save(f'{O}/key{n}.png'); res[f'key{n}.png']={'name':n}
# check boxes 30 px, legible on the white plate and on the dark page
for n,on in(('_UNCHECKED',0),('_CHECKED',1)):
    s=8; im=Image.new('RGBA',(34*s,34*s),(0,0,0,0)); d=ImageDraw.Draw(im); d.rounded_rectangle([3*s,3*s,31*s,31*s],8*s,fill=CORAL if on else '#6d7389')
    if on: d.line([(10*s,17*s),(15*s,22*s),(24*s,12*s)],fill='#f4f1ee',width=int(3.4*s),joint='curve')
    im.resize((34,34),Image.LANCZOS).save(f'{O}/box{n}.png'); res[f'box{n}.png']={'name':n}
# round ends for a bar: page-coloured corners over a square bar (no SDL2_gfx on the handheld)
m=Image.new('RGBA',(40*8,16*8),BG); ImageDraw.Draw(m).rounded_rectangle([0,0,40*8-1,16*8-1],8*8,fill=(0,0,0,0)); m.resize((40,16),Image.LANCZOS).save(O+'/barmask.png')
no=Image.new('RGBA',(560,420),SURF); ImageDraw.Draw(no).text((280,210),'No picture',font=ImageFont.truetype(O+'/SpaceGrotesk-Medium.ttf',24),fill=MUT,anchor='mm'); no.save(O+'/no-image.png')
Image.open(R+'system-icons/ports.png').convert('RGBA').resize((192,192),Image.LANCZOS).save(O+'/portmaster.png')
mk=Image.new('RGBA',(560*4,420*4),BG); ImageDraw.Draw(mk).rounded_rectangle([0,0,560*4-1,420*4-1],20*4,fill=(0,0,0,0)); mk.resize((560,420),Image.LANCZOS).save(O+'/shotmask.png')
mk=Image.new('RGBA',(400*4,300*4),BG); ImageDraw.Draw(mk).rounded_rectangle([0,0,400*4-1,300*4-1],20*4,fill=(0,0,0,0)); mk.resize((400,300),Image.LANCZOS).save(O+'/shotmask_s.png')
for n in('cap60','cap72','cap56','panel','batt','barmask','portmaster','shotmask','shotmask_s'): res[n+'.png']={}
res['no-image.png']={'name':'NO_IMAGE'}
A=lambda x,y,x2,y2:[round(x/1024,5)+0.0,round(y/768,5)+0.0,round(x2/1024,5)+0.0,round(y2/768,5)+0.0]
px=lambda p:max(13,round(p/1.6))
B='SpaceGrotesk-Bold.ttf'
def T(x,y,x2,y2,text,size,color='text',align='midleft',**k): return dict({'area':A(x,y,x2,y2),'text':text,'font-size':px(size),'font-color':color,'align':align,'text-clip':True},**{a.replace('_','-'):v for a,v in k.items()})
def L(x,y,x2,y2,row,gap,size,**k): return dict({'area':A(x,y,x2,y2),'font-size':px(size),'font-color':'text','align':'midleft','text-clip':True,'text-wrap':False,'item-size':row,'item-spacer':gap,'select-fill':'plate','select-color':'plate_ink','no-select-color':'muted','inactive-select-color':'plate_ink','pointer':f'cap{row}.png','pointer-fit':'row','pointer-attach':'list','pointer-align':['midleft','midright'],'pointer-mirror':True,'pointer-mirror-x':True,'autoscroll':'slide','scroll-speed':30,'scroll-delay-start':900,'scroll-delay-end':900},**k)
IN=['install','install-rtr','uninstall','featured-ports']
def inports(s): return ''.join('{if:menu.selected:%s}%s{endif}'%(i,s) for i in IN)
page={'#element:bg':{},'#element:brand':{},'#element:clock':{},'#element:battery':{},'#element:button_bar':{}}
page2=dict(page,**{'#element:crumb':{}})
count=T(792,700,992,768,'{ports_list.position} / {ports_list.filter_ports}',18,'muted','midright')
READY='{if:port_info.ready_to_run:Ready to Run}Ready to play{endif}{if:port_info.ready_to_run:Requires Files}Needs your own game files{endif}'
SIZE='{if:port_info.install_size}{port_info.install_size}{else}{port_info.download_size}{endif}'
status=lambda x,y,x2,y2,s:{'st_ok':T(x,y,x2,y2,'{if:port_info.ready_to_run:Ready to Run}Ready to play{endif}',s,'ok'),'st_no':T(x,y,x2,y2,'{if:port_info.ready_to_run:Requires Files}Needs your own game files{endif}',s,'warn')}
t={'#info':{'version':1,'name':'PocketOS','creator':'PocketOS','description':'PortMaster in the look of PocketOS.'},
'#base':{'font':'SpaceGrotesk-Medium.ttf','font-scale':'auto','font-override[ja_JP]':'NotoSansJP-Regular.ttf','font-override[zh_TW]':'NotoSansTC-Regular.ttf','font-override[zh_CN]':'NotoSansSC-Regular.ttf','font-override[zh_HK]':'NotoSansHK-Regular.ttf','font-override[ko_KR]':'NotoSansKR-Regular.ttf','font-override[ru_RU|uk_UA]':'Inter-Regular.ttf','line-height-scale[ja_JP|zh_TW|zh_CN|zh_HK|ko_KR]':0.8},
'#pallet':{'bg':BG,'text':TXT,'muted':MUT,'plate':PLATE,'plate_ink':INK,'accent':CORAL,'surface':SURF,'track':'#2a2e40','ok':'#7ccf74','warn':'#f0c93a'},
'#resources':res,
'#elements':{'bg':{'area':[0.0,0.0,1.0,1.0],'fill':'bg'},
 'brand':T(32,0,222,76,'PortMaster',32,font=B),
 'crumb':T(224,4,760,76,'/ {scene.title}',22),
 'clock':T(700,0,894,76,'{system.time_24hr}',22,'text','midright',font=B),
 'battery':dict(T(908,19,982,57,'{if:!system.battery_level:N/A}{system.battery_level}{endif}',20,'text','center',font=B),image='{if:!system.battery_level:N/A}batt.png{endif}'),
 'button_bar':{'area':A(18,710,790,754),'font-size':px(22),'font-color':'text','align':'midleft','bar':['_A','Accept','_B','Back'],'bar-space':10}},
'main_menu':dict(page,option_list=dict(L(32,100,560,690,72,8,28),list=[],options=[]),
  icon={'area':A(680,170,872,362),'image':'portmaster.png'},
  tip=dict(T(600,386,952,480,'{scene.tooltip}',22,'muted','midtop',text_wrap=True)),
  free=T(792,700,992,768,'{system.free_space} free',18,'muted','midright')),
'option_menu':dict(page2,option_list=dict(L(32,96,592,692,60,4,24),list=[],options=[]),tip=T(632,108,992,400,'{scene.tooltip}',22,'muted','topleft',text_wrap=True),
  ver=T(632,700,992,768,'PortMaster {system.portmaster_version}',18,'muted','midright')),
'ports_list':dict(page2,ports_list=L(32,96,400,692,60,4,24),
  shot={'area':A(432,96,992,516),'image':'{if:!port_info.name:NOTHING}{port_info.image}{endif}','image-mode':'fit'},shotm={'area':A(432,96,992,516),'image':'{if:!port_info.name:NOTHING}shotmask.png{endif}'},
  none=T(432,280,992,320,'{if:port_info.name:NOTHING}Nothing to show{endif}',28,'text','center',font=B),none1=T(472,330,952,420,'{if:ports_list.total_ports:0}Connect to Wi-Fi, then open PortMaster again{endif}',22,'muted','midtop',text_wrap=True),
  title=T(432,526,992,566,'{if:!port_info.name:NOTHING}{port_info.title}{endif}',28,font=B,autoscroll='marquee'),
  **dict(status(432,568,680,598,20),st_no=T(432,568,680,598,'{if:port_info.ready_to_run:Requires Files}Needs game files{endif}',20,'warn')),facts=T(660,568,992,598,'{if:port_info.genres}'+'{port_info.download_size}  ·  {port_info.genres}{endif}',20,'muted','midright'),
  desc=T(432,604,992,682,'{if:!port_info.name:NOTHING}{port_info.description}{endif}',20,'muted','topleft',text_wrap=True,autoscroll='marquee',scroll_speed=60,scroll_delay_start=2500,scroll_delay_end=2500),count=count),
'port_info':dict(page2,
  shot={'area':A(32,96,592,516),'image':'{port_info.image}','image-mode':'fit'},shotm={'area':A(32,96,592,516),'image':'shotmask.png'},
  title=T(624,96,992,140,'{port_info.title}',32,'text','midleft',font=B,autoscroll='marquee'),
  by=T(624,142,992,172,'{if:port_info.porter}by {port_info.porter}{endif}',20,'muted'),
  **status(624,200,992,234,22),
  size=T(624,242,992,272,SIZE+'  ·  {port_info.genres}',20,'muted',autoscroll='marquee'),
  free=T(624,276,992,306,'{system.free_space} free on the card',20,'muted'),
  run=T(624,310,992,340,'{if:port_info.runtime}Uses {port_info.runtime}{endif}',20,'muted',autoscroll='marquee'),
  how=T(624,366,992,516,'{if:port_info.ready_to_run:Requires Files}{port_info.instructions}{endif}',20,'text','topleft',text_wrap=True),
  desc=T(32,536,992,690,'{port_info.description}',22,'text','topleft',text_wrap=True,autoscroll='marquee')),
'port_instructions':dict(page2,title=T(32,96,992,140,'{port_info.title}',28,font=B),port_instructions=T(32,156,900,690,'{port_instructions.text}',22,'text','topleft',text_wrap=True,scrollable=True)),
'filter_list':dict(page,filter_list=dict(L(192,96,832,692,56,4,22),**{'list':[],'inactive-select-color':'text'}),crumb=T(224,4,760,76,'/ Filters',22)),
'featured_ports_list':dict(page2,option_list=dict(L(32,100,560,690,72,8,28),list=[]),pic={'area':A(600,110,992,404),'image':'{featured_ports.image}','image-mode':'fit'},tip=T(600,420,992,560,'{featured_ports.description}',22,'muted','topleft',text_wrap=True)),
'message_window':dict(page,
  icon={'area':A(416,196,608,388),'image':'{if:!menu.selected}portmaster.png{endif}{if:menu.selected:update-ports}portmaster.png{endif}','image-mode':'fit'},
  shot={'area':A(312,108,712,408),'image':inports('{port_info.image}'),'image-mode':'fit'},shotm={'area':A(312,108,712,408),'image':inports('shotmask_s.png')},
  title=T(112,424,912,470,inports('{port_info.title}')+'{if:!menu.selected}Getting ready{endif}{if:menu.selected:update-ports}Getting the newest list{endif}',30,'text','center',font=B),
  progress_bar={'area':A(232,500,792,516),'fill':'track','progress-fill':'plate'},mask={'area':A(232,500,792,516),'image':'barmask.png','patch':[9,0,9,0]},
  amount=T(232,528,792,560,'{system.progress_amount}',20,'text','center'),
  message_text=T(132,592,892,620,'',18,'muted','midbottom',text_wrap=True)),
'message_box':dict(page,panel={'area':A(172,224,852,524),'image':'panel.png','patch':[34,34,34,34]},message_text=T(212,254,812,494,'',26,'text','center',text_wrap=True)),
'blank':{'#element:bg':{}}}
json.dump(t,open(O+'/theme.json','w'),indent=1,ensure_ascii=False)
