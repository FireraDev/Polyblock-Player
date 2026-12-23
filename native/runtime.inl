#include <lua.h>
#include <lualib.h>
#include <Luau/Compiler.h>
#include <fstream>
#include <chrono>

#include "feedback.h"
static World playWorld;
static float spawnAngle;

// These commands only exchange local input and presentation with the place VM.
static bool heldKeys[256]{},pressKeys[256]{},mouseHeld,mouseTapped,releaseTool,standing,resetting;
static int toolRequest;
static Snapshot playerState;
#include "peers.inl"
static int pointerX=-1,pointerY=-1,clickX,clickY,clickKind,hoverCursor;
extern "C" __declspec(dllexport) float LookSpeed(){
    return ui.sensitivity*(ui.invert?-1:1);
}
// 0 query, 1 pointer, 2 click, 3 virtual key, 4 chat character.
extern "C" __declspec(dllexport) int PlayHud(int kind,int x,int y){
    Action a=None;
    if(kind==5)return hoverCursor;
    if(kind==7)heldKeys[x&255]=false;
    if(kind==8){mouseHeld=false;releaseTool=true;}
    if(kind==9){
        std::fill_n(heldKeys,256,false);std::fill_n(pressKeys,256,false);
        mouseHeld=mouseTapped=false;releaseTool=true;toolRequest=0;
    }
    if(kind==3&&!ui.typing&&!ui.paused){
        if(x>='1'&&x<='9'&&!heldKeys[x])toolRequest=x-'0';
        heldKeys[x&255]=pressKeys[x&255]=true;
    }
    if(kind==1||kind==2||kind==6){
        pointerX=x;pointerY=y;
        ui.mx=int(x/ui.scale);ui.my=int(y/ui.scale);
        if(kind==2)a=ui.hit(ui.mx,ui.my);
        if((kind==2||kind==6)&&a==None&&!ui.paused&&!ui.typing&&!ui.inventory){
            clickX=x;clickY=y;clickKind=kind==2?1:2;
        }
    }
    if(kind==3){
        if(x==VK_ESCAPE){
            if(ui.typing)ui.typing=false;
            else if(ui.inventory)ui.inventory=false;
            else a=ui.confirm!=None?Cancel:ui.paused?Resume:Menu;
        }else if(ui.typing){
            if(x==VK_BACK&&!ui.draft.empty())ui.draft.pop_back();
            if(x==VK_RETURN){
                if(!ui.draft.empty()){
                    appendChat(localId,ui.draft.c_str());
                    ++localFrame.chatSerial;wcscpy_s(localFrame.chat,ui.draft.c_str());
                    ui.draft.clear();
                }
                ui.typing=false;
            }
        }else if(ui.paused){
            if(ui.confirm!=None){if(x==VK_RETURN)a=Confirm;}
            else if(x=='R')a=Reset;
            else if(x=='L')a=Leave;
        }else if(x==VK_TAB)a=ToggleRoster;
        else if(x==VK_OEM_3)a=Backpack;
        else if(x==VK_OEM_2)a=Focus;
        else if(x==VK_SHIFT&&ui.allowShift)ui.shift=!ui.shift;
    }
    if(kind==4&&ui.typing&&x>=32&&ui.draft.size()<80)ui.draft+=wchar_t(x);
    switch(a){
        case UsePrompt:mouseTapped=mouseHeld=true;break;
        case ToolSlot:
            for(int i=0;i<ui.slotCount;i++)if(ui.mx>=ui.slots[i].x&&ui.mx<ui.slots[i].x+64)toolRequest=i+1;
            ui.inventory=false;break;
        case Menu:ui.paused=true;ui.tab=People;ui.typing=ui.inventory=false;break;
        case Backpack:ui.inventory=!ui.inventory;ui.typing=false;break;
        case ShiftOption:ui.allowShift=!ui.allowShift;if(!ui.allowShift)ui.shift=false;break;
        case Chat:ui.chat=!ui.chat;ui.typing=false;break;
        case Focus:ui.chat=ui.typing=true;break;
        case People:case Help:case Settings:ui.tab=a;break;
        case Reset:case Leave:ui.confirm=a;break;
        case Confirm:
            if(ui.confirm==Leave)return 4;
            if(authoritative){++intent.reset;ui.paused=false;ui.confirm=None;break;}
            resetting=true;playWorld.reset();playWorld.facing=spawnAngle;
            [[fallthrough]];
        case Resume:ui.paused=false;ui.confirm=None;break;
        case Cancel:ui.confirm=None;break;
        case ToggleRoster:ui.roster=!ui.roster;break;
        case Reverse:ui.invert=!ui.invert;break;
        case Audio:ui.audio=!ui.audio;if(!ui.audio)stopAudio();break;
        case Slower:case Faster:ui.sensitivity=std::clamp(ui.sensitivity+(a==Slower?-.1f:.1f),.2f,3.f);break;
        default:break;
    }
    return (ui.paused||ui.inventory?1:0)|(ui.typing?2:0)|(ui.mouseLocked()?8:0);
}
static std::vector<ScenePart> liveParts,liveEffects;
#include "net_scene.inl"
static std::unique_ptr<lua_State,decltype(&lua_close)> playVM(nullptr,lua_close);
static std::string messages,playError;
static int spawnPriority;

extern "C" __declspec(dllexport) float SpawnYaw(){return spawnAngle;}
static int curved;
static size_t allocated;
static ULONGLONG deadline;
static void* budget(void*,void* p,size_t previous,size_t next){
    if(!p)previous=0;
    if(!next){free(p);allocated-=previous;return nullptr;}
    if(allocated-previous+next>96*1024*1024)return nullptr;
    auto q=realloc(p,next);
    if(q)allocated=allocated-previous+next;
    return q;
}
static int logMessage(lua_State* L){
    for(int i=1;i<=lua_gettop(L)&&messages.size()<16000;i++){
        if(i>1)messages+=' ';
        const char* s=lua_tostring(L,i);
        if(!s)s=lua_isboolean(L,i)?(lua_toboolean(L,i)?"true":"false"):luaL_typename(L,i);
        messages.append(s,std::min<size_t>(strlen(s),2048));
    }
    if(messages.size()<16000)messages+='\n';
    return 0;
}
static int emitLive(lua_State* L){
    auto vec3=[&](int i){
        V v{float(luaL_checknumber(L,i)),float(luaL_checknumber(L,i+1)),float(luaL_checknumber(L,i+2))};
        if(!(v.length()<=9000))luaL_error(L,"Invalid transform");
        return v;
    };
    ScenePart p{vec3(1),vec3(4),vec3(7)*(XM_PI/180),unsigned(luaL_checkinteger(L,10)),luaL_checkinteger(L,11),luaL_checkinteger(L,12)};
    if(p.mode<0){
        if(liveEffects.size()>=128)luaL_error(L,"Too many effects");
        p.angles=vec3(7); // emitter size in studs, not degrees
        liveEffects.push_back(p);return 0;
    }
    if(liveParts.size()>=2000||(p.shape&&++curved>350))luaL_error(L,"Player part limit reached");
    if(std::min({p.size.x,p.size.y,p.size.z})<.04999f)luaL_error(L,"Invalid part dimensions");
    liveParts.push_back(p);
    // Conservative bounds for the existing axis-aligned character controller.
    auto extent=[&](V v){
        auto a=turn(v,p.angles.y,p.angles.x,p.angles.z);
        return V{fabsf(a.x),fabsf(a.y),fabsf(a.z)};
    };
    auto h=(extent({p.size.x,0,0})+extent({0,p.size.y,0})+extent({0,0,p.size.z}))*.5f;
    bool solid=lua_toboolean(L,14)&&p.mode!=3;
    playWorld.boxes.push_back({p.center,h,p.color,p.mode==3?Box::Water:solid?Box::Plain:Box::Decor});
    if(lua_toboolean(L,13)){
        int priority=lua_tointeger(L,15);
        if(priority>spawnPriority){
            spawnPriority=priority;
            spawnAngle=p.angles.y;
            playWorld.spawn=p.center+V{localId==2?std::min(2.4f,h.x*.8f):0.f,h.y,0};
        }
    }
    return 0;
}
static void checkedCall(lua_State* L,int args,int results){
    deadline=GetTickCount64()+300;
    if(lua_pcall(L,args,results,0)){
        auto msg=lua_tostring(L,-1);
        throw std::runtime_error(msg?msg:"Luau error");
    }
}
static void compileLive(lua_State* L,const char* name,const std::string& source){
    // Properties below these globals change every simulation step.
    const char* mutableNames[]={"workspace","game",nullptr};
    Luau::CompileOptions options;
    options.mutableGlobals=mutableNames;
    auto code=Luau::compile(source,options);
    if(luau_load(L,name,code.data(),code.size(),0))throw std::runtime_error(lua_tostring(L,-1));
}
static V pickEye,pickF,pickRight,pickUp;
static int pickPlay(int x,int y,float& distance,bool ignoreHud=false){
    if(x<0||y<0||x>=width||y>=height||ui.paused||ui.typing||ui.inventory||
       (!ignoreHud&&ui.hit(int(x/ui.scale),int(y/ui.scale))!=None))return 0;
    float scale=2*tanf(XMConvertToRadians(35))/height;
    V ray=pickF+pickRight*((x-width*.5f)*scale)+pickUp*((height*.5f-y)*scale);
    float closest=400;
    int hit=0;
    auto dot=[](V a,V b){return a.x*b.x+a.y*b.y+a.z*b.z;};
    for(size_t i=0;i<liveParts.size();i++){
        auto& p=liveParts[i];
        V axis[]={{1,0,0},{0,1,0},{0,0,1}};
        float size[]={p.size.x,p.size.y,p.size.z},o[3],d[3];
        float nearZ=.08f,farZ=closest,A=0,B=0,C=-1;
        for(int j=0;j<3;j++){
            V v=turn(axis[j],p.angles.y,p.angles.x,p.angles.z)*(2/size[j]);
            o[j]=dot(pickEye-p.center,v);d[j]=dot(ray,v);
            if(p.shape==1||(p.shape==2&&j!=1)){
                A+=d[j]*d[j];B+=o[j]*d[j];C+=o[j]*o[j];
            }else if(fabsf(d[j])<1e-8f){
                if(fabsf(o[j])>1)farZ=-1;
            }else{
                float a=(-1-o[j])/d[j],b=(1-o[j])/d[j];
                nearZ=std::max(nearZ,std::min(a,b));farZ=std::min(farZ,std::max(a,b));
            }
        }
        if(p.shape){
            float disc=B*B-A*C;
            if(disc<0||(A==0&&C>0))continue;
            if(A>0){
                nearZ=std::max(nearZ,(-B-sqrtf(disc))/A);
                farZ=std::min(farZ,(-B+sqrtf(disc))/A);
            }
        }
        if(nearZ<=farZ&&nearZ<closest){closest=nearZ;hit=int(i)+1;}
    }
    distance=(pickEye+ray*closest-(playWorld.feet+V{0,2,0})).length();
    return hit;
}
static std::wstring label(lua_State* L,int index){
    size_t bytes=0;auto p=luaL_checklstring(L,index,&bytes);
    wchar_t out[256]{};
    return std::wstring(out,MultiByteToWideChar(CP_UTF8,0,p,int(std::min<size_t>(bytes,240)),out,256));
}
static int driveKeys;
extern "C" __declspec(dllexport) int VehicleState(float* heading,float* speed){
    *heading=playWorld.facing;*speed=ui.carSpeed;
    return ui.driving?1+(ui.speedHud?2:0)+4*ui.axles:0;
}
// Private frame buffer shared with the client physics callback. No script pointers.
struct PhysicsRow { float values[33]; };
static std::vector<PhysicsRow> physicsRows;
using PhysicsCallback=int(*)(PhysicsRow*,int,float);
static PhysicsCallback solvePhysics;
extern "C" __declspec(dllexport) void BindPhysics(PhysicsCallback callback){
    solvePhysics=callback;
    physicsRows.clear();
}
static int interact(lua_State* L){
    int cmd=luaL_checkinteger(L,1);
    switch(cmd){
    case 17:
        lua_pushboolean(L,false);lua_pushboolean(L,netReplica);
        lua_pushinteger(L,netActive);lua_pushinteger(L,rival().pose.ground+1);
        lua_pushnumber(L,playWorld.feet.x);lua_pushnumber(L,playWorld.feet.y);lua_pushnumber(L,playWorld.feet.z);
        return 7;
    case 18:{
        int index=luaL_checkinteger(L,2);
        if(index<1||index>int(replicated.size()/partWidth))return 0;
        for(int i=0;i<partWidth;i++)lua_pushnumber(L,replicated[(index-1)*partWidth+i]);
        return partWidth;
    }
    case 15:
        if(!authoritative)return 0;
        lua_pushinteger(L,mine().hp);lua_pushinteger(L,mine().kills);lua_pushinteger(L,mine().outs);
        lua_pushinteger(L,rival().kills);lua_pushinteger(L,rival().outs);
        return 5;
    case 16:
        ++intent.attack;return 0;
    case 11:
        lua_pushinteger(L,localId);lua_pushboolean(L,paired);return 2;
    case 12:{
        if(!peerOnline)return 0;
        lua_pushstring(L,peerFrame.team);
        lua_pushnumber(L,peerFrame.health);lua_pushnumber(L,peerFrame.maxHealth);
        V p=peerFrame.pose.feet;
        lua_pushnumber(L,p.x);lua_pushnumber(L,p.y);lua_pushnumber(L,p.z);
        int count=6;
        for(int i=0;i<4&&peerFrame.names[i][0];i++){
            lua_pushstring(L,peerFrame.names[i]);lua_pushstring(L,peerFrame.values[i]);count+=2;
        }
        return count;
    }
    case 13:
        localFrame.shirt=luaL_checkinteger(L,5);
        strcpy_s(localFrame.team,luaL_checkstring(L,2));
        localFrame.health=float(lua_tonumber(L,3));localFrame.maxHealth=float(lua_tonumber(L,4));
        ui.rows.clear();return 0;
    case 14:{
        if(ui.rows.size()>=16)return 0;
        Interface::Row row{label(L,2),lua_tointeger(L,3),lua_tointeger(L,4)};
        for(int i=5;i<=lua_gettop(L)&&i<=8;i++)row.cells.push_back(label(L,i));
        ui.rows.push_back(std::move(row));return 0;
    }
    case 10:
        ui.health=std::clamp(float(luaL_checknumber(L,2)),0.f,1.f);
        ui.stats.clear();
        for(auto& name:localFrame.names)name[0]=0;
        for(int i=3;i<lua_gettop(L)&&i<=9;i+=2){
            strcpy_s(localFrame.names[(i-3)/2],luaL_checkstring(L,i));
            strcpy_s(localFrame.values[(i-3)/2],luaL_checkstring(L,i+1));
        }
        for(int i=3;i<lua_gettop(L)&&ui.stats.size()<4;i+=2)
            ui.stats.push_back({label(L,i),label(L,i+1)});
        if(!authoritative&&ui.health<=0&&!resetting){playWorld.reset();playWorld.facing=spawnAngle;resetting=true;}
        return 0;
    case 0:
        lua_pushinteger(L,toolRequest);toolRequest=0;
        lua_pushboolean(L,releaseTool);releaseTool=false;
        lua_pushboolean(L,standing);lua_pushboolean(L,resetting);resetting=false;
        return 4;
    case 1:{
        // A seat follows the part even during a scripted move.
        ui.seated=lua_toboolean(L,2);
        if(!ui.seated)ui.driving=false;
        if(ui.seated){
            playWorld.feet={float(lua_tonumber(L,3)),float(lua_tonumber(L,4)),float(lua_tonumber(L,5))};
            playWorld.facing=float(lua_tonumber(L,6))*XM_PI/180;
            ui.seatPitch=float(lua_tonumber(L,8))*XM_PI/180;
            ui.seatRoll=float(lua_tonumber(L,9))*XM_PI/180;
            ui.seatTop=float(lua_tonumber(L,10));
            playWorld.velocity={};playWorld.motion={};
            playWorld.ground=lua_tointeger(L,7)-1;
        }
        return 0;
    }
    case 2:{
        int slot=lua_tointeger(L,2);
        if(slot<1||slot>9)return 0;
        ui.slotCount=slot;
        ui.slots[slot-1].name=label(L,3);ui.slots[slot-1].tip=label(L,4);
        if(lua_toboolean(L,5)){
            ui.selected=slot;
            if(lua_toboolean(L,10))intent.sword=slot;
            ui.gripSize={float(lua_tonumber(L,6)),float(lua_tonumber(L,7)),float(lua_tonumber(L,8))};
            ui.gripColor=lua_tointeger(L,9);
        }
        return 0;
    }
    case 3:{
        int index=lua_tointeger(L,2)-1;
        if(index<0||index>=int(liveParts.size())||ui.paused||ui.typing||ui.inventory)return 0;
        V p=liveParts[index].center;
        float d=(p-playWorld.feet-V{0,2,0}).length();
        if(d>lua_tonumber(L,3))return 0;
        if(lua_toboolean(L,4)){
            V v=p-pickEye;
            auto dot=[&](V a){return a.x*v.x+a.y*v.y+a.z*v.z;};
            float z=dot(pickF);
            if(z<=0||!height)return 0;
            float k=height/(2*z*tanf(XMConvertToRadians(35)));
            float ignored;
            if(pickPlay(int(width/2+dot(pickRight)*k),int(height/2-dot(pickUp)*k),ignored,true)!=index+1)return 0;
        }
        lua_pushnumber(L,d);return 1;
    }
    case 7:{
        if(physicsRows.size()>=2512)luaL_error(L,"Player part limit reached");
        PhysicsRow row{};
        for(int i=0;i<33;i++)row.values[i]=float(luaL_checknumber(L,i+2));
        physicsRows.push_back(row);
        return 0;
    }
    case 8:{
        if(!solvePhysics||!solvePhysics(physicsRows.data(),int(physicsRows.size()),float(luaL_checknumber(L,2))))
            luaL_error(L,"Physics step failed");
        return 0;
    }
    case 9:{
        int index=luaL_checkinteger(L,2)-1;
        if(index<0||index>=int(physicsRows.size()))luaL_error(L,"Bad physics index");
        auto& row=physicsRows[index];
        for(int i=0;i<6;i++)lua_pushnumber(L,row.values[i]);
        lua_pushnumber(L,row.values[17]);
        for(int i=23;i<29;i++)lua_pushnumber(L,row.values[i]);
        lua_pushnumber(L,row.values[32]);
        return 14;
    }
    case 5:
        lua_pushinteger(L,int(bool(driveKeys&1))-int(bool(driveKeys&2)));
        lua_pushinteger(L,int(bool(driveKeys&8))-int(bool(driveKeys&4)));
        return 2;
    case 6:
        ui.driving=true;
        ui.speedHud=lua_toboolean(L,2);
        ui.carSpeed=float(lua_tonumber(L,3));
        ui.carLimit=float(lua_tonumber(L,4));
        ui.axles=lua_tointeger(L,5);
        ui.braking=lua_toboolean(L,6);
        ui.damage=float(lua_tonumber(L,7));
        return 0;
    case 4:{
        int key=lua_tointeger(L,2)&255;
        ui.promptKey=key;ui.object=label(L,3);ui.prompt=label(L,4);
        ui.progress=float(lua_tonumber(L,5));
        lua_pushboolean(L,heldKeys[key]||pressKeys[key]||mouseHeld||mouseTapped);
        return 1;
    }
    }
    return 0;
}
float playerSound(int,int,int,float,float,bool);
static int soundCommand(lua_State* L){
    float duration=playerSound(luaL_checkinteger(L,1),luaL_checkinteger(L,2),luaL_checkinteger(L,3),
        float(luaL_checknumber(L,4)),float(luaL_checknumber(L,5)),lua_toboolean(L,6));
    lua_pushnumber(L,duration);return 1;
}
static void refreshWorld(float delta){
    physicsRows.clear();
    float dist=0,clickedDist=0;
    int hover=pickPlay(pointerX,pointerY,dist);
    int clicked=clickKind?pickPlay(clickX,clickY,clickedDist):0;
    auto L=playVM.get();
    liveParts.clear();liveEffects.clear();curved=0;spawnPriority=0;spawnAngle=0;
    playWorld.spawn={localId==2?2.4f:0.f,5,0};
    playWorld.boxes.clear();
    lua_pushvalue(L,1);lua_pushnumber(L,delta);lua_pushinteger(L,playWorld.ground+1);
    lua_pushinteger(L,hover);lua_pushnumber(L,dist);
    lua_pushinteger(L,clicked);lua_pushnumber(L,clickedDist);lua_pushinteger(L,clickKind);
    ui.driving=false;ui.carSpeed=0;
    intent.sword=0;
    clickKind=0;ui.slotCount=ui.selected=ui.promptKey=0;
    checkedCall(L,7,1);hoverCursor=lua_tointeger(L,-1);lua_pop(L,1);
    std::fill_n(pressKeys,256,false);mouseTapped=false;
    if(playWorld.ground>=int(playWorld.boxes.size())+(playWorld.landSide?1:0))playWorld.ground=-1;
}
extern "C" __declspec(dllexport) const char* StartPlay(const char* setup){
    try{
        playVM.reset();allocated=0;messages.clear();playWorld=World{};
        PlayHud(9,0,0);standing=resetting=ui.seated=false;
        clickKind=hoverCursor=0;pointerX=pointerY=-1;liveParts.clear();stopAudio();
        playWorld.spawn={localId==2?2.4f:0.f,5,0};
        playVM.reset(lua_newstate(budget,nullptr));
        auto L=playVM.get();
        if(!L)throw std::runtime_error("Could not start Luau");
        luaL_openlibs(L);
        lua_pushcfunction(L,logMessage,"print");lua_setglobal(L,"print");
        lua_pushcfunction(L,logMessage,"warn");lua_setglobal(L,"warn");
        luaL_sandbox(L);luaL_sandboxthread(L);
        lua_callbacks(L)->interrupt=[](lua_State* vm,int gc){
            if(gc<0&&GetTickCount64()>deadline)luaL_error(vm,"Script timed out. Use task.wait() in loops.");
        };
        std::ifstream file("datamodel.luau");
        if(!file)throw std::runtime_error("Missing datamodel.luau");
        compileLive(L,"=DataModel",std::string(std::istreambuf_iterator<char>(file),{}));
        lua_pushcfunction(L,emitLive,"emit");lua_pushboolean(L,true);lua_pushcfunction(L,soundCommand,"audio");
        lua_pushcfunction(L,interact,"interact");checkedCall(L,4,1);
        compileLive(L,"=Place",setup);checkedCall(L,0,1);
        return nullptr;
    }catch(std::exception& e){playError=e.what();return playError.c_str();}
}
extern "C" __declspec(dllexport) const char* RunScript(const char* name,const char* code,int index){
    auto L=playVM.get();
    try{
        lua_pushvalue(L,2);
        compileLive(L,name,std::string("local script=...; ")+code);
        lua_pushinteger(L,index);checkedCall(L,2,0);return nullptr;
    }catch(std::exception& e){lua_settop(L,2);playError=e.what();return playError.c_str();}
}
extern "C" __declspec(dllexport) const char* StepPlay(float yaw,int keys,int ticks,V* feet,float pitch){
    try{
        driveKeys=0;
        if(ticks==0){refreshWorld(0);playWorld.reset();playWorld.facing=spawnAngle;}
        if(ui.paused||ui.typing||ui.inventory)keys=0;
        intent.yaw=yaw;intent.pitch=pitch;intent.keys=keys;
        if(keys&16)++intent.jump;
        if(authoritative&&(keys&64))++intent.reset;
        if(!authoritative&&(keys&64)){resetting=true;playWorld.reset();playWorld.facing=spawnAngle;}
        World previous;
        for(int i=0;i<ticks;i++){
            previous.motion=playWorld.motion;previous.velocity=playWorld.velocity;previous.ground=playWorld.ground;
            standing=bool(keys&16);
            driveKeys=standing?0:keys;
            if(authoritative||(ui.seated&&!standing))playWorld.time+=dt;
            else playWorld.tick({float(!!(keys&8)-!!(keys&4)),float(!!(keys&1)-!!(keys&2)),yaw,bool(keys&16),bool(keys&32),bool(keys&128),pitch});
            updateFeedback(previous,playWorld);
            refreshWorld(dt);
        }
        *feet=playWorld.feet;return nullptr;
    }catch(std::exception& e){playError=e.what();return playError.c_str();}
}
extern "C" __declspec(dllexport) unsigned NetChat(wchar_t* output,const wchar_t* input,unsigned serial){
    if(input&&serial!=receivedChat&&peerOnline){
        receivedChat=serial;
        if(input[0])appendChat(3-localId,input);
    }
    std::copy_n(localFrame.chat,81,output);return localFrame.chatSerial;
}
extern "C" __declspec(dllexport) void EndPreview(){
    playVM.reset();liveParts.clear();liveEffects.clear();
    ui.seated=ui.driving=false;ui.selected=0;stopAudio();
}
extern "C" __declspec(dllexport) const char* PlayOutput(){
    static std::string result;result.swap(messages);messages.clear();return result.c_str();
}
