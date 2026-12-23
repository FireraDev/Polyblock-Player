#pragma once
#include "session.h"
#include <dxgi.h>
#include <vector>

enum Action {None,Menu,Chat,Focus,People,Settings,Help,Reset,Leave,Resume,Confirm,Cancel,
             ToggleRoster,Reverse,Slower,Faster,Fullscreen,Places,Yard,Summit,Equip,Audio,ShiftOption,Backpack,UsePrompt,ToolSlot};
struct Hit {float x,y,w,h; Action action;};
struct Interface {
    struct Slot {std::wstring name,tip;float x=0;};
    Slot slots[9];
    int slotCount=0,selected=0;
    float damage=0;
    float health=1;
    struct Stat {std::wstring name,value;};
    std::vector<Stat> stats;
    struct Row {std::wstring name;int color,id;std::vector<std::wstring> cells;};
    std::vector<Row> rows;
    float seatPitch=0,seatRoll=0,seatTop=0;
    bool seated=false,driving=false,speedHud=false,braking=false;
    float carSpeed=0,carLimit=0;
    int axles=0;
    V gripSize{};
    unsigned gripColor=0;
    std::wstring prompt,object;
    int promptKey=0;
    float progress=0;
    bool paused=false,typing=false,chat=true,roster=true,invert=false;
    bool summit=false;
    bool audio=true,fullscreen=false;
    bool allowShift=true,shift=false,firstPerson=false,inventory=false;
    bool mouseLocked()const{return (shift||firstPerson)&&!paused&&!typing&&!inventory;}
    float personal[2]{};
    Action travel=None;
    float sensitivity=1,scale=1;
    int mx=-1,my=-1;
    Action tab=People,confirm=None;
    std::wstring draft;
    std::vector<Hit> controls;
    Action hit(int x,int y)const;
    void attach(IDXGISurface* surface);
    void detach();
    void draw(int width,int height,const Snapshot& state);
};
extern Interface ui;

