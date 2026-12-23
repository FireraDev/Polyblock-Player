// Website slot order: hats, hair, face, shirt, pants, body, gear.
struct Look {bool on=false;int hat=0,hair=0,face=0,shirt=0,pants=0,body=0,gear=0;};
static Look styles[2];
constexpr unsigned skinPalette[]={0xffbf42,0xe9bc84,0xab673f,0x694536,0xffcfad,0xb6bdca,0x75dcad,0x78afe6};
constexpr unsigned pantsPalette[]={0x344d75,0x627052,0x363641,0xe0e2e7,0x9f392b};
constexpr unsigned shirtPalette[]={0x215caa,0x303343,0xe3e9ea,0x256f53,0xda3726,0x20212b};
extern "C" __declspec(dllexport) void NetLooks(const unsigned char* data){
    for(int i=0;i<2;i++,data+=28){
        auto& name=displayNames[i];name.clear();styles[i]={};
        for(int j=0;j<20&&data[j];j++)if(data[j]<128&&(std::isalnum(data[j])||data[j]=='_'))name+=wchar_t(data[j]);
        if(name.empty())continue;
        auto slot=[&](int j,int top,int low=0){return std::clamp(int(data[21+j])-1,low,top);};
        styles[i]={true,slot(0,9,-1),slot(1,4,-1),slot(2,4),slot(3,5),slot(4,4),slot(5,7),slot(6,4,-1)};
    }
}
template<class Draw> void wear(const Look& l,V head,V chest,Draw draw){
    constexpr unsigned ink=0x202433,white=0xf4f6f8,red=0xd73c32,gold=0xf9b531;
    auto h=[&](float x,float y,float z,float w,float a,float d,unsigned c,float roll=0){
        draw(head+V{x,y,z},{w,a,d},c,0,roll);
    };
    auto t=[&](float x,float y,float z,float w,float a,float d,unsigned c){
        draw(chest+V{x,y,z},{w,a,d},c);
    };
    if(l.hair>=0){
        unsigned hair[]={0x6d3926,0x211e27,0xffbc45,0x993a54,0x277bb3};
        unsigned c=hair[l.hair];
        h(0,.44f,-.08f,1.54f,.38f,1.49f,c);
        for(int j=-3;j<=3;j++)h(.2f*j,.4f+.05f*cosf(float(j)),.63f,.28f,l.hair==1?.69f:.34f,.23f,c,.25f);
        for(float s:{-1.f,1.f})h(.7f*s,.15f,-.1f,.16f,l.hair==3?1.33f:.54f,.87f,c);
    }
    int i=l.hat;
    if(i==0||i==6||i==9){
        unsigned c=i==0?red:i==6?white:0xe78a25;
        h(0,.61f,0,1.69f,.44f,1.62f,c);h(0,.43f,.84f,1.58f,.11f,.68f,i==6?ink:c);
        h(0,.63f,.82f,.32f,.28f,.04f,white);
    }else if(i==1){
        h(0,.65f,0,1.74f,.38f,1.74f,ink);h(0,.51f,0,1.83f,.11f,1.83f,gold);
        for(int j=0;j<8;j++)h(.84f*sinf(j*XM_PIDIV4),.99f,.84f*cosf(j*XM_PIDIV4),.2f,.46f,.2f,gold);
    }else if(i==2){
        h(0,.76f,0,1.85f,.13f,.19f,ink);
        for(float s:{-1.f,1.f}){h(s*.86f,.25f,0,.26f,1,.2f,ink);h(s*.94f,0,0,.24f,.68f,.64f,0x25b9df);}
    }else if(i==3||i==7||i==5){
        unsigned c=i==3?0x6695d9:i==7?0x238062:0x778499;
        h(0,.66f,0,1.8f,.62f,1.8f,c);
        if(i==3)h(0,1.08f,0,.36f,.36f,.36f,white);
        for(float s:{-1.f,1.f}){
            if(i==7)h(s*.82f,0,-.2f,.25f,1.35f,1.16f,c);
            if(i==5)for(int k=0;k<3;k++)h(s*(1+.14f*k),.72f+.15f*k,0,.7f,.14f,.34f,white,s*.54f);
        }
    }
    if(i==4||i==8)h(0,.1f,0,1.63f,.29f,1.6f,ink);
    if(i==8)h(0,.1f,.82f,1.35f,.14f,.04f,0x00d4fe);
    for(float s:{-1.f,1.f}){
        if(i==4){h(.32f*s,.1f,.84f,.57f,.44f,.15f,0xc37e42);h(.32f*s,.1f,.93f,.41f,.32f,.06f,0x398da8);}
        else if(l.face==1)for(int k=0;k<3;k++)h(s*(.25f+k*.07f),-.07f+.045f*(k%2),.68f,.04f,.04f,.04f,0x9d4b2d);
        else if(l.face==2||l.face==3)h(.3f*s,.1f,.73f,.55f,l.face==2?.32f:.23f,.08f,l.face==2?ink:0x547685);
    }
    if(l.shirt==2||l.shirt==3)for(int k=0;k<5;k++){
        t(0,k*.33f-.58f,.515f,2,.08f,.04f,ink);
        if(l.shirt==3)t(k*.38f-.76f,0,.52f,.08f,1.9f,.04f,ink);
    }else{
        t(0,0,.52f,l.shirt==5?.68f:.06f,1.6f,.04f,white);
        if(l.shirt==5)t(0,.16f,.56f,.22f,1.36f,.06f,red);
        else t(-.54f,.44f,.55f,.32f,.34f,.05f,l.shirt==4?white:gold);
    }
    if(l.gear==0||l.gear==4)for(float s:{-1.f,1.f}){
        t(s*.45f,.14f,-.89f,.86f,1.75f,.79f,l.gear==0?0x976234:ink);
        if(l.gear==4)t(s*1.01f,.07f,-1,.36f,2.24f,.52f,0x9caec1);
    }
    if(l.gear==1){t(0,.95f,0,1.86f,.35f,1.5f,red);t(.48f,.32f,.68f,.44f,1.23f,.16f,red);}
    if(l.gear==2)for(int j=-5;j<=5;j++)t(.13f*j,.22f+.026f*j*j,.61f,.14f,.14f,.1f,gold);
    if(l.gear==3){t(.55f,.35f,.63f,.54f,.72f,.07f,white);t(.55f,.43f,.68f,.39f,.28f,.06f,0x108ac9);}
}
