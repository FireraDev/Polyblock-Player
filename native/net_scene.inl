// PB1: explicit scalar fields only. No native pointers, objects or VM bytecode.
static bool netReplica=false;
static int netActive=0;
static std::vector<float> replicated;
static constexpr int partWidth=18, headerWidth=64;
static void setPeer(const PlayerFrame& identity){
    peerFrame=identity;
    auto& p=rival();
    peerFrame.pose=p.pose;peerFrame.health=float(p.hp);
    for(int i=0;i<4;i++){
        if(!strcmp(peerFrame.names[i],"KOs"))sprintf_s(peerFrame.values[i],"%d",p.kills);
        if(!strcmp(peerFrame.names[i],"WOs"))sprintf_s(peerFrame.values[i],"%d",p.outs);
    }
}
extern "C" __declspec(dllexport) void NetMode(int mode){
    netReplica=mode==2;
}
static void decodeActor(const float* d,Fighter& p,int id){
    auto& a=p.pose;auto& m=a.motion;
    a.id=id;a.feet={d[0],d[1],d[2]};a.velocity={d[3],d[4],d[5]};
    a.facing=d[6];a.stride=d[7];a.ground=int(d[8]);m.run=d[9];m.air=d[10];m.airTime=d[11];
    m.landing=d[12];m.lean=d[13];m.strafe=d[14];m.paddle=d[15];m.strokes=d[16];m.depth=d[17];
    m.direction=d[18];m.swimming=d[19]!=0;m.leaped=d[20]!=0;m.steps=unsigned(std::max(0.f,d[21]));
    p.hp=int(d[22]);p.kills=int(d[23]);p.outs=int(d[24]);p.dead=int(d[25]);
    p.cooldown=int(d[26]);p.shield=int(d[27]);p.sword=int(d[28]);
}
extern "C" __declspec(dllexport) int NetReceive(const float* data,int size,const unsigned char* other){
    if(size<headerWidth||size>headerWidth+2000*partWidth||(size-headerWidth)%partWidth)return 0;
    for(int i=0;i<size;i++)if(!std::isfinite(data[i])||fabsf(data[i])>16777216.f)return 0;
    Match next{};
    next.tick=unsigned(data[0]);netActive=int(data[1]);
    for(int i=0;i<2;i++)decodeActor(data+2+29*i,next.players[i],i+1);
    peerOnline=(netActive&(1<<(2-localId)))!=0;
    ArenaSnapshot(&next);
    auto identity=localFrame;
    memcpy(identity.team,other,101);identity.team[100]=0;
    memcpy(&identity.shirt,other+101,4);
    setPeer(identity);
    replicated.assign(data+headerWidth,data+size);
    return 1;
}
