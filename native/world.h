#pragma once
#include <algorithm>
#include <cmath>
#include <vector>
#include <cstdint>
#include <memory>
struct lua_State;
struct V {
    float x=0,y=0,z=0;
    V operator+(V b)const{return {x+b.x,y+b.y,z+b.z};}
    V operator-(V b)const{return {x-b.x,y-b.y,z-b.z};}
    V operator*(float s)const{return {x*s,y*s,z*s};}
    float length()const{return sqrtf(x*x+y*y+z*z);}
};
struct Box {
    V c,h;
    uint32_t color;
    enum Kind {Plain,Stud,Decor,Water,Ferry,Finish,Trigger,Grass} kind;
    int tag=0;
    enum Material {Default=0,Wood=8,Concrete,Brick,Metal,Rock,Planks,Snow,Sand,Leaves,Plate};
    int material=Default;
    bool solid()const{return kind!=Decor && kind!=Water;}
};
struct Input {float right=0,forward=0,yaw=0; bool jump=false,locked=false,dive=false; float pitch=0;};
struct Motion {
    float run=0,air=0,airTime=0,landing=0,lean=0,strafe=0,tool=0;
    float travel=0,impact=0;
    unsigned steps=0;
    bool leaped=false,swimming=false,wet=false;
    float strokes=0,cooldown=0,paddle=0,depth=0,direction=0;
};
struct World {
    Motion motion;
    std::vector<float> land;
    int landSide=0;
    float lake=-200;
    float landHeight(V p)const;
    std::vector<Box> boxes;
    V spawn,feet,velocity;
    int ground=-1, ferry=-1;
    float ferryX=0, time=0, stride=0, facing=0, elapsed=0;
    bool won=false,started=false;
    int checkpoint=0;
    V safe;
    bool spring=false,equipped=false;
    void reset();
    void tick(Input in);
    V camera(V focus,V direction,float distance) const;
    V cameraFocus(float yaw,float distance,bool locked) const;
};
constexpr float dt=1.f/60;
