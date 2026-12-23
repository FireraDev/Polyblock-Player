struct Controls {
    float yaw=0,pitch=0;
    unsigned keys=0,attack=0,jump=0,reset=0,sword=0;
};
struct Fighter {
    Actor pose{};
    int hp=100,kills=0,outs=0,dead=0,cooldown=0,shield=0,sword=0;
};
struct Match {Fighter players[2];unsigned tick=0;};
static_assert(sizeof(Controls)<=64&&sizeof(Match)<=1024);
static Controls intent;
static Match match;
static bool authoritative=false;
static Fighter& mine(){return match.players[localId-1];}
static Fighter& rival(){return match.players[2-localId];}
static float swing(const Fighter& p){
    return p.cooldown>10?sinf((28-p.cooldown)*XM_PI/18):0.f;
}
extern "C" __declspec(dllexport) void ArenaInput(void* out){memcpy(out,&intent,sizeof(intent));}
extern "C" __declspec(dllexport) void ArenaSnapshot(const void* data){
    int previous=mine().outs;
    memcpy(&match,data,sizeof(match));
    authoritative=true;
    auto& p=mine();auto& a=p.pose;
    if(previous!=p.outs){resetting=true;intent.sword=0;}
    playWorld.feet=a.feet;playWorld.velocity=a.velocity;playWorld.motion=a.motion;
    playWorld.stride=a.stride;playWorld.facing=a.facing;playWorld.ground=a.ground;
    peerFrame.pose=rival().pose;
    peerFrame.health=float(rival().hp);
}
extern "C" __declspec(dllexport) void ArenaInfo(int* v){
    int i=0;
    for(auto& p:match.players){
        v[i++]=p.hp;v[i++]=p.kills;v[i++]=p.outs;v[i++]=int(p.pose.feet.x*100);
        v[i++]=p.sword;v[i++]=p.cooldown;
    }
    v[i++]=match.tick;
    // Diagnostics read the actual HUD cells after Luau updates the scoreboard.
    for(auto& row:ui.rows){
        if(i>19||row.cells.size()<2)break;
        v[i++]=_wtoi(row.cells[0].c_str());v[i++]=_wtoi(row.cells[1].c_str());
    }
}
