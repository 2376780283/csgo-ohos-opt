#!/usr/bin/env python3
"""Host regression for the current Panorama touch HUD (not the legacy mobile HUD).
Compiles real native method bodies with engine/input test doubles and runs the
real JS against a minimal panel tree. Does not prove device rendering.
"""
import os
import importlib.util
import re
from pathlib import Path
import subprocess
import tempfile
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[1]
HUD = ROOT / 'src/game/client/cstrike15/panorama/hud'
OVERLAY = ROOT / 'ohos/overlay/csgo/panorama'
layout = ET.parse(OVERLAY / 'layout/hud/touch_controls.xml').getroot()
panels = [node for node in layout if node.tag not in ('scripts', 'styles')]
assert len(panels) == 1 and 'id' not in panels[0].attrib
assert panels[0].find(".//*[@id='TouchControls']") is not None

# Upgrade the old outer-HUD include and ensure repeated installation is stable.
spec = importlib.util.spec_from_file_location('prepare_panorama', ROOT / 'scripts/prepare-android-panorama.py')
installer = importlib.util.module_from_spec(spec)
spec.loader.exec_module(installer)
with tempfile.TemporaryDirectory(prefix='touch-install-') as directory:
    game = Path(directory)
    target = game / 'panorama/layout/hud/hud.xml'
    target.parent.mkdir(parents=True)
    target.write_text('<root><styles></styles><scripts><include src="file://{resources}/scripts/hud/touch_controls.js" /></scripts><CSGOHud></CSGOHud></root>')
    installer.install_touch_hud(game)
    first = {p.relative_to(game): p.read_bytes() for p in game.rglob('*') if p.is_file()}
    assert b'touch_controls.js' not in target.read_bytes()
    assert b'CSGOTouchHud' in target.read_bytes()
    installer.install_touch_hud(game)
    assert first == {p.relative_to(game): p.read_bytes() for p in game.rglob('*') if p.is_file()}

# Visual rectangles and native hit boxes must stay identical.
cpp_controls = re.findall(r'\{ "(\w+)", ([^}]+)\}', (HUD / 'touch_hud_controls.h').read_text())
js_controls = re.findall(r"id: '(\w+)', label: '[^']+', x: ([^,]+), y: ([^,]+), w: ([^,]+), h: ([^ }]+)", (OVERLAY / 'scripts/hud/touch_controls.js').read_text())
assert len(cpp_controls) == len(js_controls) == 28
for (name, values), js in zip(cpp_controls, js_controls):
    assert name == js[0]
    assert [float(v.strip().rstrip('f')) for v in values.split(',')] == [float(v) for v in js[1:]]

source = (HUD / 'csgo_touch_hud.cpp').read_text()
def method(signature):
    start = source.index(signature)
    opening = source.index('{', start)
    depth = 1
    end = opening + 1
    while depth:
        depth += (source[end] == '{') - (source[end] == '}')
        end += 1
    return source[start:end]

native = r'''
#include <cassert>
#include <cstring>
#include <deque>
#include <algorithm>
#include <string>
#include <vector>
#include <cstdio>
#include <cmath>
#include "inputsystem/mobileinput.h"
enum ButtonCode_t { KEY_B,KEY_ESCAPE,KEY_LCONTROL,KEY_C,KEY_Q,KEY_U,KEY_TAB,KEY_T,KEY_L,KEY_M,KEY_1,KEY_2,KEY_3,KEY_4,KEY_5,KEY_6,KEY_7,KEY_8 };
#include "touch_hud_controls.h"
#define V_snprintf snprintf
#define V_strncpy(d,s,n) snprintf(d,n,"%s",s)
inline void V_strncat(char* d,const char* s,size_t n){strncat(d,s,n-strlen(d)-1);}
#define FCVAR_ARCHIVE 0
#define FCVAR_NONE 0
struct ConVar {std::string v; ConVar(const char*,const char* s,int,const char*):v(s){} const char* GetString(){return v.c_str();} void SetValue(const char* s){v=s;} void SetValue(int n){v=std::to_string(n);} };
#define ARRAYSIZE(a) (sizeof(a)/sizeof(a[0]))
template<class T> T Clamp(T x,T low,T high) { return std::max(low,std::min(x,high)); }
template<class T> T Max(T a,T b){return std::max(a,b);}
enum { IN_ATTACK=1, IN_ATTACK2=2, IN_JUMP=4, IN_USE=8, IN_RELOAD=16, IN_DUCK=32 };
enum { k_EGameInputUIEnableMouseCursor=1, k_EGameInputDenyGameMouseMovement=16 };
enum { CSGO_GAME_UI_STATE_INGAME, MENU };
struct Engine { bool inGame=true, background=false; bool IsInGame(){return inGame;}
 std::vector<std::string> commands; const char* Key_BindingForKey(ButtonCode_t){return "";}
 bool IsLevelMainMenuBackground(){return background;} void GetScreenSize(int &w,int &h){w=1000;h=500;} void ClientCmd_Unrestricted(const char* s){commands.push_back(s);} } engineObject, *engine=&engineObject;
struct UI { int state=CSGO_GAME_UI_STATE_INGAME; int GetGameUIState(){return state;} } ui;
UI& GameUI(){return ui;}
struct UIInput { int flags=0; bool PanoramaDeniesInputToGame(int f){return (flags&f)==f;} } captures, *gameuifuncs=&captures;
struct Input : IMobileInputSource {
 MobileTouchMode mode=MOBILE_TOUCH_DISABLED; std::deque<MobileTouchEvent> events;
 void SetTouchMode(MobileTouchMode m) override {mode=m;}
 int ReadTouches(MobileTouchEvent* out,int capacity) override {
 int n=0;while(n<capacity&&!events.empty()){out[n++]=events.front();events.pop_front();}return n;}
 MobileViewport GetTouchViewport() override{return {};}
 bool ReadGyro(float&,float&) override{return false;}
};
class CCSGO_TouchHud {
public:
 enum Control { CONTROL_LOOK=-1, CONTROL_NONE=-2, CONTROL_MOVE=0, CONTROL_FIRE, CONTROL_AIM, CONTROL_JUMP, CONTROL_USE, CONTROL_RELOAD, CONTROL_BUY, CONTROL_ESC, CONTROL_CTRL, CONTROL_C, CONTROL_Q, CONTROL_U, CONTROL_TAB, CONTROL_T, CONTROL_L, CONTROL_M, CONTROL_EDIT, CONTROL_SAVE, CONTROL_RESET, CONTROL_1, CONTROL_2, CONTROL_3, CONTROL_4, CONTROL_5, CONTROL_6, CONTROL_7, CONTROL_8, CONTROL_MOUSE1, CONTROL_MOUSE2, CONTROL_COUNT };
 struct FingerState {bool active;int64_t id;int control;float x,y;};
 IMobileInputSource* m_input; FingerState m_fingers[10]={};unsigned int m_buttons=0;
 char m_releaseCommands[CONTROL_COUNT][256]={};
 unsigned char m_buttonRefs[6]={};float m_moveX=0,m_moveY=0,m_lookX=0,m_lookY=0;
 bool m_enabled=false,m_layoutLoaded=true,visible=false,m_editing=false,m_skipModeReset=false;
 struct EditSelection {int64_t moveFinger,resizeFinger;int control;float x,y,w,h;} m_editSelection={-1,-1,-2,0,0,0,0};
 void SetVisible(bool v){visible=v;} void ClearTouches();void SetGameMode(bool);
 int HitControl(float,float) const;void UpdateAxes();void Frame();void ActivateControl(int);void ReleaseControl(int);
};
'''
native += source[source.index('ConVar cl_touch_layout'):source.index('CCSGO_TouchHud *s_touchHud')] + '\n'
native += method('unsigned int ButtonForControl(') + '\n'
native += method('void CCSGO_TouchHud::ActivateControl(') + '\n'
native += method('void CCSGO_TouchHud::ReleaseControl(') + '\n'
for signature in ('void CCSGO_TouchHud::ClearTouches()',
                  'void CCSGO_TouchHud::SetGameMode(',
                  'int CCSGO_TouchHud::HitControl(',
                  'void CCSGO_TouchHud::UpdateAxes()',
                  'void CCSGO_TouchHud::Frame()'):
    native += method(signature) + '\n'
native += r'''
int main(){
 Input input;CCSGO_TouchHud hud;hud.m_input=&input;
 hud.Frame();assert(input.mode==MOBILE_TOUCH_GAME&&hud.visible);
 input.events.push_back({MOBILE_TOUCH_DOWN,1,.18f,.75f});
 input.events.push_back({MOBILE_TOUCH_MOVE,1,.28f,.65f});
 input.events.push_back({MOBILE_TOUCH_DOWN,2,.74f,.55f});
 hud.Frame();assert(hud.m_moveX>.49f&&hud.m_moveY>.49f&&hud.m_buttons==IN_ATTACK);
 assert(hud.HitControl(.84f,.55f)!=hud.CONTROL_FIRE);
 // Team select / buy / scoreboard capture the mouse without leaving the map.
 captures.flags=k_EGameInputUIEnableMouseCursor;hud.Frame();
 assert(input.mode==MOBILE_TOUCH_UI&&!hud.visible&&!hud.m_buttons&&!hud.m_moveX&&!hud.m_lookX);
 captures.flags=0;hud.Frame();assert(input.mode==MOBILE_TOUCH_GAME&&hud.visible);
 // External OnGameUIHidden must not leave the input source disabled.
 input.SetTouchMode(MOBILE_TOUCH_DISABLED);hud.Frame();assert(input.mode==MOBILE_TOUCH_GAME);
 ui.state=MENU;hud.Frame();assert(input.mode==MOBILE_TOUCH_UI&&!hud.visible);
 ui.state=CSGO_GAME_UI_STATE_INGAME;hud.Frame();assert(input.mode==MOBILE_TOUCH_GAME);
 input.events.push_back({MOBILE_TOUCH_DOWN,3,.28f,.65f});hud.Frame();assert(hud.m_moveX>.49f);
 input.events.push_back({MOBILE_TOUCH_UP,3,.28f,.65f});hud.Frame();assert(!hud.m_moveX&&!hud.m_moveY);
 input.events.push_back({MOBILE_TOUCH_DOWN,4,.28f,.65f});hud.Frame();
 input.events.push_back({MOBILE_TOUCH_RESET,0,0,0});hud.Frame();assert(!hud.m_moveX&&!hud.m_buttons);
 // Appended number keys preserve all existing saved position indices.
 for(int i=0;i<8;++i){
   hud.ActivateControl(hud.CONTROL_1+i);
   assert(engine->commands.back()==std::string("slot")+std::to_string(i+1));
   hud.ReleaseControl(hud.CONTROL_1+i);
 }
 float nx,ny;GetControlPosition(hud.CONTROL_8,nx,ny);
 assert(hud.HitControl(nx+.02f,ny+.02f)==hud.CONTROL_8);
 // Escape must open the game UI, not just run cancelselect.
 hud.ActivateControl(hud.CONTROL_ESC);assert(engine->commands.back()=="gameui_activate");
 // Aliases share reference counts: releasing FIRE must not release held LMB.
 hud.ActivateControl(hud.CONTROL_FIRE);hud.ActivateControl(hud.CONTROL_MOUSE1);
 hud.ReleaseControl(hud.CONTROL_FIRE);assert(hud.m_buttons&IN_ATTACK);
 hud.ReleaseControl(hud.CONTROL_MOUSE1);assert(!(hud.m_buttons&IN_ATTACK));
 hud.ActivateControl(hud.CONTROL_AIM);hud.ActivateControl(hud.CONTROL_MOUSE2);
 hud.ReleaseControl(hud.CONTROL_MOUSE2);assert(hud.m_buttons&IN_ATTACK2);
 hud.ReleaseControl(hud.CONTROL_AIM);assert(!(hud.m_buttons&IN_ATTACK2));
 // Editor tools win hit testing over any dragged gameplay key.
 hud.m_editing=true;SetControlPosition(hud.CONTROL_MOUSE1,.71f,.01f);
 assert(hud.HitControl(.75f,.04f)==hud.CONTROL_SAVE);
 hud.m_editing=false;cl_touch_layout.SetValue("");
 // Reference touch.cpp editor semantics: select with one finger, drag;
 // a second finger on the selected rectangle resizes from its lower-right.
 hud.m_editing=true;hud.m_enabled=true;input.mode=MOBILE_TOUCH_GAME;input.events.clear();SetControlPosition(hud.CONTROL_MOVE,.04f,.57f);
 input.events.push_back({MOBILE_TOUCH_DOWN,30,.18f,.70f});
 input.events.push_back({MOBILE_TOUCH_MOVE,30,.22f,.74f});hud.Frame();
 assert(hud.m_editSelection.moveFinger==30&&hud.m_editSelection.control==hud.CONTROL_MOVE);
 input.events.push_back({MOBILE_TOUCH_MOVE,30,.30f,.80f});hud.Frame();
 float ex,ey;GetControlPosition(hud.CONTROL_MOVE,ex,ey);assert(ex>.04f&&ey>.57f);
 input.events.push_back({MOBILE_TOUCH_DOWN,31,.95f,.95f});
 input.events.push_back({MOBILE_TOUCH_MOVE,31,.99f,.99f});hud.Frame();
 assert(hud.m_editSelection.resizeFinger==31);
 assert(hud.m_editSelection.control==hud.CONTROL_MOVE);
 float ew,eh;GetControlSize(hud.CONTROL_MOVE,ew,eh);assert(ew>.28f&&eh>=.36f);
 float cx,cy;GetControlPosition(hud.CONTROL_MOVE,cx,cy);
 input.events.push_back({MOBILE_TOUCH_UP,31,.99f,.99f});hud.Frame();
 assert(hud.m_editSelection.resizeFinger==-1);
 input.events.push_back({MOBILE_TOUCH_DOWN,32,cx+.05f,cy+.05f});
 input.events.push_back({MOBILE_TOUCH_MOVE,32,cx+.08f,cy+.08f});hud.Frame();
 assert(hud.m_editSelection.resizeFinger==32);
 input.events.push_back({MOBILE_TOUCH_UP,32,cx+.08f,cy+.08f});hud.Frame();
 GetControlSize(hud.CONTROL_MOVE,ew,eh);assert(ew>=.04f&&eh>=.04f);
 input.events.push_back({MOBILE_TOUCH_UP,30,.30f,.80f});hud.Frame();
 assert(hud.m_editSelection.control==hud.CONTROL_NONE);
 assert(cl_touch_sizes.GetString()[0]);
 hud.m_editing=false;cl_touch_layout.SetValue("");cl_touch_sizes.SetValue("");
 // New keys: crouch hold and mapped/default key commands.
 hud.ActivateControl(hud.CONTROL_CTRL);assert(hud.m_buttons&IN_DUCK);
 hud.ReleaseControl(hud.CONTROL_CTRL);assert(!(hud.m_buttons&IN_DUCK));
 hud.ActivateControl(hud.CONTROL_Q);assert(engine->commands.back()=="lastinv");
 input.events.push_back({MOBILE_TOUCH_DOWN,8,.23f,.06f});hud.Frame();
 assert(engine->commands.back()=="+showscores");
 captures.flags=1;hud.Frame();assert(engine->commands.back()=="+showscores");
 input.events.push_back({MOBILE_TOUCH_UP,8,.23f,.06f});hud.Frame();assert(engine->commands.back()=="-showscores");
 captures.flags=0;hud.Frame();
 // Edit, drag, cancel; then edit and save. Gameplay must stay suppressed.
 input.events.push_back({MOBILE_TOUCH_DOWN,9,.95f,.04f});hud.Frame();assert(hud.m_editing);input.events.clear();
 input.events.push_back({MOBILE_TOUCH_DOWN,10,.18f,.70f});
 input.events.push_back({MOBILE_TOUCH_MOVE,10,.28f,.60f});hud.Frame();
 float x,y;GetControlPosition(0,x,y);assert(x>.13f&&y<.48f&&!hud.m_moveX&&!hud.m_buttons);
 input.events.push_back({MOBILE_TOUCH_UP,10,.28f,.60f});hud.Frame();
 input.events.push_back({MOBILE_TOUCH_DOWN,11,.95f,.04f});hud.Frame();assert(!hud.m_editing);
 GetControlPosition(0,x,y);assert(x<.05f&&y>.56f);input.events.clear();
 input.events.push_back({MOBILE_TOUCH_DOWN,12,.95f,.04f});hud.Frame();input.events.clear();
 input.events.push_back({MOBILE_TOUCH_DOWN,13,.18f,.70f});
 input.events.push_back({MOBILE_TOUCH_MOVE,13,.28f,.60f});hud.Frame();
 input.events.push_back({MOBILE_TOUCH_UP,13,.28f,.60f});hud.Frame();
 input.events.push_back({MOBILE_TOUCH_UP,12,.95f,.04f});hud.Frame();
 input.events.push_back({MOBILE_TOUCH_DOWN,14,.75f,.04f});hud.Frame();
 assert(!hud.m_editing&&engine->commands.back()=="host_writeconfig");
 GetControlPosition(0,x,y);assert(x>=0.f&&x<=1.f&&y>=0.f&&y<=1.f);
 hud.m_layoutLoaded=false;hud.Frame();assert(input.mode==MOBILE_TOUCH_UI&&!hud.visible);
 hud.m_layoutLoaded=true;engine->background=true;hud.Frame();assert(input.mode==MOBILE_TOUCH_UI);
 engine->background=false;engine->inGame=false;hud.Frame();assert(input.mode==MOBILE_TOUCH_UI);
}
'''
with tempfile.TemporaryDirectory(prefix='panorama-touch-') as directory:
    directory = Path(directory)
    cpp = directory / 'touch.cpp'
    cpp.write_text(native)
    executable = directory / 'touch'
    subprocess.run([os.environ.get('CXX', 'clang++'), '-std=c++11', '-Wall', '-Wextra', '-Wno-sign-compare',
                    '-I', str(ROOT / 'src/public'), '-I', str(HUD), str(cpp), '-o', str(executable)], check=True)
    subprocess.run([str(executable)], check=True)

subprocess.run(['node', '-e', r'''
const assert=require('assert'),fs=require('fs'),vm=require('vm');
const nodes=[];
let scheduled, editing='0', layout='', sizes='', reset='0';
function panel(id){return {id,style:{},AddClass(){},IsValid:()=>true};}
const root=panel('TouchControls');
const $={GetContextPanel:()=>({FindChildTraverse:id=>id==='TouchControls'?root:null}),
 Schedule(delay,callback){scheduled=callback;}, CreatePanel:(type,parent,id)=>{const p=panel(id);nodes.push(p);return p;}};
// Match the native interface: there is deliberately no GetSettingInt method.
vm.runInNewContext(fs.readFileSync(process.argv[1],'utf8'),{$,GameInterfaceAPI:{
 GetSettingString:key=>key==='cl_touch_edit_mode'?editing:key==='cl_touch_sizes'?sizes:key==='cl_touch_reset'?reset:layout
}});
assert.strictEqual(nodes.filter(p=>p.id.startsWith('Touch')).length,28);
assert.strictEqual(nodes.some(p=>p.id==='TouchFire'),false);
for(const p of nodes.filter(p=>p.id.startsWith('Touch'))) {
 assert(p.style.width&&p.style.height&&p.style.position);
 assert.strictEqual(p.hittest,false);
}
const find=id=>nodes.find(p=>p.id===id);
assert.strictEqual(find('TouchSave').visible,false);
assert.strictEqual(find('TouchNum8').visible,true);
assert.strictEqual(typeof scheduled,'function');
editing='1';scheduled();
assert.strictEqual(find('TouchSave').visible,true);
assert.strictEqual(find('TouchReset').visible,true);
layout='0.2 0.3 ';scheduled();
assert.strictEqual(find('TouchMove').style.position,'20% 30% 0px');
sizes='0.4 0.5 ';scheduled();
assert.strictEqual(find('TouchMove').style.width,'40%');
assert.strictEqual(find('TouchMove').style.height,'50%');
sizes='';scheduled();
assert.strictEqual(find('TouchMove').style.width,'28.000000000000004%');
reset='1';scheduled();
assert.strictEqual(find('TouchMove').style.width,'28.000000000000004%');
assert.strictEqual(find('TouchMove').style.position,'4% 56.99999999999999% 0px');
reset='0';scheduled();
editing='0';scheduled();
assert.strictEqual(find('TouchSave').visible,false);
''', str(OVERLAY / 'scripts/hud/touch_controls.js')], check=True)
print('Panorama touch layout, JS controls, native mode transitions and stick: PASS')
