struct PlayerFrame {
    Actor pose{};
    int shirt=-1;
    float time=0,health=100,maxHealth=100;
    char team[101]{},names[4][101]{},values[4][32]{};
    unsigned chatSerial=0;
    wchar_t chat[81]{};
};
static_assert(sizeof(PlayerFrame)<=2048);
static PlayerFrame localFrame,peerFrame;
static unsigned localId=1,receivedChat=0;
static bool paired=false,peerOnline=false;
#include "actors.inl"
static void appendChat(unsigned id,const wchar_t* body){
    auto& lines=playerState.messages;
    for(int i=1;i<5;i++)lines[i-1]=lines[i];
    lines[4]={id,playWorld.time};wcscpy_s(lines[4].body,body);
}
extern "C" __declspec(dllexport) void RoomIdentity(int id){
    paired=id==1||id==2;
    localId=id==2?2:1;
}
static void renderPeer(){
    if(!peerOnline||(authoritative&&rival().dead))return;
    const auto& a=peerFrame.pose;
    World remote;
    remote.feet=a.feet;remote.stride=a.stride;remote.motion=a.motion;
    remote.facing=a.facing;remote.time=peerFrame.time;
    auto water=swimmer;
    bool seated=ui.seated;int slot=ui.selected;
    ui.seated=false;ui.selected=0;
    figure(remote,a.id,peerFrame.shirt,authoritative&&rival().sword,swing(rival()));
    ui.seated=seated;ui.selected=slot;swimmer=water;
}
