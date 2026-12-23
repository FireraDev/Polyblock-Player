#include "world.h"
#include "footfalls.h"
#include <fstream>
#include <stdexcept>
#include <memory>
void World::reset(){
    motion={};
    feet=spawn;velocity={};ground=-1;facing=stride=elapsed=0;won=started=false;
    checkpoint=0;spring=equipped=false;
    for(int i=0;i<int(boxes.size());++i){
        auto& b=boxes[i];
        if(b.solid()&&fabsf(feet.y-b.c.y-b.h.y)<.001f &&
           fabsf(feet.x-b.c.x)<b.h.x && fabsf(feet.z-b.c.z)<b.h.z)ground=i;
    }
}
static bool overlaps(V p,const Box& b){
    constexpr float eps=.0001f;
    return fabsf(p.x-b.c.x)<b.h.x+.84f-eps && fabsf(p.z-b.c.z)<b.h.z+.84f-eps &&
           p.y<b.c.y+b.h.y-eps && p.y+4.9f>b.c.y-b.h.y+eps;
}
float World::landHeight(V p)const{
    if(!landSide)return -1e6f;
    float x=p.x/3+landSide/2,z=p.z/3+landSide/2;
    if(x<0||z<0||x>=landSide-1||z>=landSide-1)return -1e6f;
    int i=int(z)*landSide+int(x);
    float u=x-int(x),v=z-int(z);
    if(u+v<=1)return land[i]*(1-u-v)+land[i+1]*u+land[i+landSide]*v;
    return land[i+landSide+1]*(u+v-1)+land[i+1]*(1-v)+land[i+landSide]*(1-u);
}
void World::tick(Input in){
    int previous=ground;
    const bool takeoff=in.jump&&previous>=0;
    time+=dt;
    if(ferry>=0){
        auto& b=boxes[ferry]; float old=b.c.x;
        b.c.x=ferryX+5*sinf(time*1.35f);
        if(ground==ferry)feet.x+=b.c.x-old;
    }
    V d{in.right*cosf(in.yaw)+in.forward*sinf(in.yaw),0,
        in.forward*cosf(in.yaw)-in.right*sinf(in.yaw)};
    if(d.length()>1)d=d*(1/d.length());
    bool moving=d.length()>.01f;
    if(moving)started=true;
    if(in.locked)facing=in.yaw;
    else if(moving){
        float delta=remainderf(atan2f(d.x,d.z)-facing,6.2831853f);
        facing+=std::clamp(delta,-.47f,.47f);
    }
    if(started&&!won)elapsed+=dt;
    // Treat overlapping water boxes as a single surface. Shallow crossings stay walkable.
    float surface=-1e6f;
    float bottom=1e6f;
    for(const auto& b:boxes)if(b.kind==Box::Water&&b.h.y>=1.6f&&
        fabsf(feet.x-b.c.x)<b.h.x&&fabsf(feet.z-b.c.z)<b.h.z&&
        feet.y+4.9f>b.c.y-b.h.y&&feet.y<b.c.y+b.h.y){
        surface=std::max(surface,b.c.y+b.h.y);
        bottom=std::min(bottom,b.c.y-b.h.y);
    }
    auto& swim=motion;
    const float bed=landHeight(feet);
    if(lake> -100&&bed> -1e5f&&lake-bed>1.95f){
        surface=std::max(surface,lake);
        bottom=std::min(bottom,bed);
    }
    const float immersion=surface-feet.y;
    swim.wet=immersion>.08f;
    swim.cooldown=std::max(0.f,swim.cooldown-dt);
    swim.swimming=immersion>(swim.swimming?1.35f:1.95f)&&swim.cooldown==0;
    swim.depth=swim.swimming?immersion:0;
    // The resting third-person view looks slightly down. Ease into a dive past it.
    float vertical=in.dive?1.f:in.jump?-1.f:0.f;
    if(swim.swimming && !in.jump && !in.dive && in.forward!=0){
        float angle=std::max(0.f,fabsf(in.pitch)-(in.pitch>0?.26f:.05f));
        angle*=1.57f/(1.57f-(in.pitch>0?.26f:.05f));
        float forward=in.forward/std::max(1.f,hypotf(in.right,in.forward));
        vertical=forward*copysignf(sinf(angle),in.pitch);
        float loss=forward*(1-cosf(angle));
        d.x-=loss*sinf(in.yaw); d.z-=loss*cosf(in.yaw);
    }
    swim.direction+=.14f*((swim.swimming?vertical:0)-swim.direction);
    if(in.jump&&!in.dive&&swim.swimming&&immersion<=3.6f){
        velocity.y=47;ground=-1;swim.swimming=false;swim.cooldown=.32f;
    }else if(swim.swimming){
        // Damped return to shoulder height, with a little bob while treading water.
        float goal=surface-3.12f+.085f*sinf(time*3.6f);
        if(vertical!=0){
            float target=vertical*(vertical>0?-10.f:-12.f);
            if(vertical<0&&!in.jump)target=std::min(target,6.f*(goal-feet.y));
            velocity.y+=std::clamp(target-velocity.y,-1.75f,1.75f);
        }else if(immersion>3.8f){
            velocity.y+=std::clamp(1.8f-velocity.y,-1.8f,1.8f);
        }else velocity.y=std::clamp(velocity.y+(74*(goal-feet.y)-15*velocity.y)*dt,-10.f,13.f);
        velocity.y=std::max(velocity.y,std::min(10.f,(bottom+.12f-feet.y)/dt));
        ground=-1;
        if(moving||vertical!=0)swim.strokes+=dt*1.85f;
    }else if(in.jump&&ground>=0){velocity.y=equipped?68.f:50.f;ground=-1;started=true;}
    // Accelerate in the ground plane independently of vertical velocity.
    float pace=swim.swimming?12.f:16.f;
    V change{pace*d.x-velocity.x,0,pace*d.z-velocity.z};
    float limit=swim.swimming?1.2f:ground>=0?6.f:(moving?3.8f:2.35f);
    if(change.length()>limit)change=change*(limit/change.length());
    velocity=velocity+change;
    float oldY=velocity.y;
    float approachY=oldY;
    if(!swim.swimming)velocity.y=std::max(-90.f,velocity.y-196.2f*dt);
    // Sweep in substeps shorter than the character radius. Resolve each axis separately.
    int steps=1+int(velocity.length()*dt/.45f);
    for(int s=0;s<steps;s++){
        for(auto axis:{&V::x,&V::z}){
            V to=feet;to.*axis+=velocity.*axis*dt/steps;
            for(auto& b:boxes)if(b.solid()&&overlaps(to,b)){
                float rise=b.c.y+b.h.y-feet.y;
                if(rise>0&&((ground>=0&&rise<=1.05f)||(swim.swimming&&rise<=4.2f&&feet.y+rise<=surface+.9f))){
                    V up=to;up.y+=rise;
                    if(std::none_of(boxes.begin(),boxes.end(),[&](auto& k){return k.solid()&&overlaps(up,k);})){
                        to=up;continue;
                    }
                }
                to.*axis=b.c.*axis+(velocity.*axis>0?-1:1)*(b.h.*axis+.84f);
                velocity.*axis=0;
            }
            feet=to;
        }
        bool onSlope=landSide&&ground==int(boxes.size());
        ground=-1;
        float dy=(oldY+velocity.y)*.5f*dt/steps;
        feet.y+=dy;
        for(int i=0;i<int(boxes.size());i++){
            auto& b=boxes[i];if(!b.solid())continue;
            if(overlaps(feet,b)){
                feet.y=dy>0?b.c.y-b.h.y-4.9f:b.c.y+b.h.y;
                velocity.y=oldY=0;
            }
            if(dy<=0&&fabsf(feet.y-b.c.y-b.h.y)<.0002f && overlaps(feet-V{0,.001f,0},b)){
                ground=i;
            }
        }
        if(landSide){
            float floor=landHeight(feet);
            if(feet.y<floor||(dy<=0&&onSlope&&floor>=feet.y-.6f&&ground<0)){
                feet.y=floor;velocity.y=oldY=0;
                ground=int(boxes.size());
            }
        }
    }
    auto& m=motion;
    float speed=sqrtf(velocity.x*velocity.x+velocity.z*velocity.z);
    bool walking=ground>=0&&speed>.5f&&!m.swimming;
    auto blend=[](float& value,float target,float seconds){
        value+=std::clamp(target-value,-dt/seconds,dt/seconds);
    };
    blend(m.run,walking?std::min(speed/16,1.f):0,.10f);
    blend(m.tool,equipped?1.f:0.f,.10f);
    blend(m.paddle,m.swimming?((moving||vertical!=0)?1.f:.32f):0,.18f);
    blend(m.air,ground<0&&!m.swimming?1.f:0.f,ground<0?.10f:.12f);
    m.lean+=.23f*((velocity.x*sinf(facing)+velocity.z*cosf(facing))/16-m.lean);
    m.strafe+=.23f*((velocity.x*cosf(facing)-velocity.z*sinf(facing))/16-m.strafe);
    m.landing=std::max(0.f,m.landing-dt/.14f);
    if(ground<0){
        if(previous>=0){m.leaped=takeoff||velocity.y>20;m.airTime=0;}
        m.airTime+=dt;
    }else if(previous<0){
        m.impact=std::max(0.f,-approachY);
        m.landing=std::clamp((m.impact-14)/42,0.f,1.f);
    }
    const float gap=footfalls::gap(m.steps-1u);
    if(walking){
        // Advance through the source rhythm by distance, excluding platform carry.
        float distance=speed*dt;
        m.travel+=distance;
        if(m.travel>=gap){m.travel-=gap;++m.steps;}
        stride=(float(m.steps%2)+m.travel/footfalls::gap(m.steps-1u)-.5f)*3.14159265f;
    }else if(m.run==0&&ground>=0){
        stride=0;m.travel=gap*.5f;
    }
    if(feet.y<(landSide?-100:-6)&&!m.wet&&m.cooldown==0&&ground<0){
        if(!checkpoint||won)reset();
        else{feet=safe;velocity={};ground=-1;stride=0;motion={};}
    }
}
V World::cameraFocus(float yaw,float distance,bool locked)const{
    V head=feet+V{0,4.5f-1.65f*std::clamp((motion.depth-3.6f)/1.5f,0.f,1.f),0};
    if(!locked||distance<=1)return head;
    return camera(head,{cosf(yaw),0,-sinf(yaw)},1.75f*std::min(1.f,(distance-1)/2));
}
V World::camera(V focus,V dir,float distance)const{
    for(auto& b:boxes)if(b.solid()){
        float lo=0,hi=distance;
        for(auto a:{&V::x,&V::y,&V::z}){
            float v=dir.*a, delta=b.c.*a-focus.*a, h=b.h.*a+.32f;
            if(fabsf(v)<1e-6f){if(fabsf(delta)>h)hi=-1;continue;}
            float x=(delta-h)/v,y=(delta+h)/v;
            lo=std::max(lo,std::min(x,y));hi=std::min(hi,std::max(x,y));
        }
        if(lo<=hi)distance=std::max(0.f,lo-.02f);
    }
    if(landSide)for(float t=.2f;t<distance;t+=.2f){
        V p=focus+dir*t;
        if(p.y<landHeight(p)+.3f){distance=std::max(0.f,t-.2f);break;}
    }
    return focus+dir*distance;
}
