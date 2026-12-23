// Offscreen D3D11 bridge. Angles in radians, sizes in studs.
struct ScenePart { V center,size,angles; unsigned color; int mode,shape; };
#include "runtime.inl"
// Row-major terrain heightfield.
static std::vector<Vertex> landMesh;
extern "C" __declspec(dllexport) void SetLand(const float* heights,const unsigned char* materials,int side,float water){
    landMesh.clear();
    playWorld.land.clear();playWorld.landSide=0;
    if(side!=97||!heights||!materials)return;
    playWorld.land.assign(heights,heights+side*side);
    playWorld.landSide=side;playWorld.lake=water;
    std::vector<Vertex> points(side*side);
    auto at=[&](int x,int z){return heights[std::clamp(z,0,side-1)*side+std::clamp(x,0,side-1)];};
    for(int z=0;z<side;z++)for(int x=0;x<side;x++){
        V normal{at(x-1,z)-at(x+1,z),6,at(x,z-1)-at(x,z+1)};
        points[z*side+x]={{float((x-48)*3),at(x,z),float((z-48)*3)},normal*(1/normal.length()),{},0};
    }
    auto triangle=[&](int a,int b,int c){
        for(int k:{a,b,c}){
            int mat=materials[k];
            auto v=points[k];v.mode=18;
            v.tint={float(mat==15),float(mat==12),float(mat==9)};
            landMesh.push_back(v);
        }
    };
    for(int z=0;z<side-1;z++)for(int x=0;x<side-1;x++){
        int a=z*side+x;triangle(a,a+side,a+1);triangle(a+side+1,a+1,a+side);
    }
    if(water> -100){
        Vertex a{{-144,water,-144},{0,1,0},{.13f,.58f,.72f},3},b=a,c=a,d=a;
        b.p.x=c.p.x=c.p.z=d.p.z=144;
        landMesh.insert(landMesh.end(),{a,b,c,a,c,d});
    }
}
extern "C" __declspec(dllexport) int LandState(){
    return playWorld.motion.swimming?2:playWorld.ground>=0?1:0;
}
static void partMesh(const ScenePart& p){
    V h=p.size*.5f;
    if(p.shape==0){
        Box b{p.center,h,p.color,Box::Plain};
        b.material=p.mode;
        cube(b,p.angles.y,p.angles.x,p.angles.z);
        return;
    }
    V color=V{float(p.color>>16),float((p.color>>8)&255),float(p.color&255)}*(1.f/255);
    auto rotate=[&](V v){return turn(v,p.angles.y,p.angles.x,p.angles.z);};
    auto vertex=[&](V a,V n){
        V pos={h.x*a.x,h.y*a.y,h.z*a.z};
        V norm={n.x/h.x,n.y/h.y,n.z/h.z};
        return Vertex{p.center+rotate(pos),rotate(norm*(1.f/norm.length())),color,float(p.mode)};
    };
    bool cyl=p.shape==2;
    int rows=cyl?1:16;
    auto ring=[&](int j,int k){
        float lon=XM_2PI*j/32,lat=XM_PI*(float(k)/rows-.5f);
        float r=cyl?1:cosf(lat);
        V a{r*cosf(lon),sinf(lat),r*sinf(lon)};
        return vertex(a,cyl?V{a.x,0,a.z}:a);
    };
    for(int j=0;j<32;j++){
        for(int k=0;k<rows;k++){
            auto a=ring(j,k),b=ring(j+1,k),c=ring(j,k+1),d=ring(j+1,k+1);
            mesh.insert(mesh.end(),{a,b,c,b,d,c});
        }
        if(cyl)for(float side:{-1.f,1.f}){
            V n{0,side,0};
            mesh.push_back(vertex(n,n));
            for(int i=j;i<=j+1;i++){
                float u=XM_2PI*i/32;
                mesh.push_back(vertex({cosf(u),side,sinf(u)},n));
            }
        }
    }
}
static void effects(const ScenePart* items,int count,float time,float yaw,float pitch){
    lamps.count=sparkVertices=0;
    V right=turn({1,0,0},yaw,pitch),up=turn({0,1,0},yaw,pitch);
    for(int i=0;i<count;i++){
        auto& p=items[i];
        if(p.mode>=0)continue;
        V rgb=V{float(p.color>>16),float((p.color>>8)&255),float(p.color&255)}*(1.f/255);
        if(p.mode==-1||p.mode==-3||p.mode==-4){
            if(lamps.count>=16||p.size.x<=0||p.size.y<=0)continue;
            auto j=5*lamps.count;
            V origin=p.center;
            if(p.mode!=-1){
                // Editor packets reference the original array. Play keeps parts separately.
                if(p.shape<0||p.shape>=(playVM?int(liveParts.size()):count)||p.size.z<=0)continue;
                auto& parent=playVM?liveParts[p.shape]:items[p.shape];
                int face=int(p.angles.x);
                if(face<0||face>5)continue;
                V axes[]={{1,0,0},{0,1,0},{0,0,1}};
                float half[]={parent.size.x*.5f,parent.size.y*.5f,parent.size.z*.5f};
                for(auto& v:axes)v=turn(v,parent.angles.y,parent.angles.x,parent.angles.z);
                int a=face%3;
                V normal=axes[a]*(face<3?1.f:-1.f);
                origin=origin+normal*half[a];
                lamps.values[j+2]={normal.x,normal.y,normal.z,cosf(p.size.z*XM_PI/360)};
                for(int k=1;k<=2;k++){
                    int index=(a+k)%3;V v=axes[index];
                    lamps.values[j+2+k]={v.x,v.y,v.z,half[index]};
                }
            }
            lamps.count++;
            lamps.values[j]={origin.x,origin.y,origin.z,p.size.x};
            rgb=rgb*p.size.y;lamps.values[j+1]={rgb.x,rgb.y,rgb.z,float(-p.mode)};
            continue;
        }
        float rate=p.size.x,life=p.size.y;
        if(p.mode==-5){rate=48;life=.82f;}
        if(p.mode==-6){rate=9;life=3;}
        if(p.mode==-7){rate=24;life=1.1f;}
        if(rate<=0||life<=0||(p.mode==-2&&p.angles.x<=0))continue;
        int newest=int(time*rate);
        for(int k=newest;k>newest-rate*life&&sparkVertices<24576;k--){
            float age=time-k/rate,t=age/life;
            if(t>=1)continue;
            float a=k*2.39996f,r=(.28f+age*p.size.z*.43f)*(.8f+.2f*cosf(k*17.f));
            V pos=p.center+V{cosf(a)*r,age*p.size.z*(.85f+.15f*sinf(k*7.f)),sinf(a)*r};
            float radius=p.angles.x*(1-.6f*t);
            V tint=rgb;
            float alpha=1-t,stretch=1;
            if(p.mode==-5){
                float size=p.size.x;
                float spread=size*(1-t)*.18f;
                pos=p.center+V{spread*cosf(a)+.08f*sinf(time*9+t*4),age*p.size.y*.54f,spread*sinf(a)};
                radius=size*.26f*(1-t);stretch=1.6f;
                V core=V{float(p.shape>>16),float((p.shape>>8)&255),float(p.shape&255)}*(1.f/255);
                float mix=std::min(1.f,t*1.8f);
                tint=core*(1-mix)+rgb*mix;alpha=(1-t)*.65f;
            }else if(p.mode==-6){
                radius=p.size.x*(.27f+.65f*t);
                pos=p.center+V{radius*.45f*sinf(a+t),age*p.size.y,radius*.3f*cosf(a)};
                alpha=p.size.z*(1-t)*std::min(1.f,t*10);
            }else if(p.mode==-7){
                pos=p.center+V{cosf(a)*(p.size.x*.5f+.35f),sinf(a*2.7f)*(p.size.y*.5f+.7f)+t,sinf(a)*(p.size.z*.5f+.35f)};
                alpha=sinf(t*XM_PI);radius=.54f*alpha;
            }
            auto corner=[&](float x,float y){
                return Vertex{pos+(right*x+up*(y*stretch))*radius,{x,y,float(-p.mode)},tint,alpha};
            };
            auto tl=corner(-1,1),tr=corner(1,1),bl=corner(-1,-1),br=corner(1,-1);
            mesh.insert(mesh.end(),{tl,tr,br,tl,br,bl});sparkVertices+=6;
        }
    }
}
extern "C" __declspec(dllexport) const char* DrawPlayer(int w,int h,void* output,int stride,
    float yaw,float pitch,float zoom){
    static Ptr<ID3D11Texture2D> staging;
    static std::string error;
    try{
        if(!device)init(nullptr);
        if(w!=width||h!=height){
            ui.detach();
            back.Reset();target.Reset();depth.Reset();staging.Reset();
            D3D11_TEXTURE2D_DESC d{};
            d.Width=w;d.Height=h;d.ArraySize=d.MipLevels=d.SampleDesc.Count=1;
            d.Format=DXGI_FORMAT_B8G8R8A8_UNORM;d.BindFlags=D3D11_BIND_RENDER_TARGET;
            check(device->CreateTexture2D(&d,nullptr,&back));
            check(device->CreateRenderTargetView(back.Get(),nullptr,&target));
            makeDepth(w,h,depth,false);
            Ptr<IDXGISurface> surface;check(back.As(&surface));ui.attach(surface.Get());
            d.BindFlags=0;d.Usage=D3D11_USAGE_STAGING;d.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
            check(device->CreateTexture2D(&d,nullptr,&staging));
            width=w;height=h;
        }
        mesh.clear();
        mesh.insert(mesh.end(),landMesh.begin(),landMesh.end());

        V f=turn({0,0,1},yaw,pitch);
        if(playVM){
            for(auto& p:liveParts)partMesh(p);
            ui.firstPerson=zoom==0;
            V focus=playWorld.cameraFocus(yaw,zoom,ui.shift);
            if(playWorld.motion.depth>4.85f){
                zoom=std::min(zoom,9.f);
                pitch=std::min(pitch,asinf(std::clamp((playWorld.motion.depth-3.4f)/std::max(1.f,zoom),0.f,1.f)));
                f=turn({0,0,1},yaw,pitch);
                swimmer.w=-1;
            }
            V eye=playWorld.camera(focus,f*-1,zoom);
            pickEye=eye;pickF=f;pickRight=turn({1,0,0},yaw,pitch);pickUp=turn({0,1,0},yaw,pitch);
            renderPeer();
            if((eye-focus).length()>1&&(!authoritative||!mine().dead))figure(playWorld,localId,localFrame.shirt,authoritative?mine().sword:intent.sword!=0,swing(mine()));
            effects(liveEffects.data(),int(liveEffects.size()),playWorld.time,yaw,pitch);
            drawScene(eye,f,focus,playWorld.time);
            playerState.self=playerState.players[0].id=localId;
            playerState.count=peerOnline?2:1;
            if(peerOnline)playerState.players[1]=peerFrame.pose;
            playerState.time=playWorld.time;
            ui.draw(w,h,playerState);
        }
        ctx->CopyResource(staging.Get(),back.Get());
        D3D11_MAPPED_SUBRESOURCE m{};
        check(ctx->Map(staging.Get(),0,D3D11_MAP_READ,0,&m));
        for(int y=0;y<h;y++)memcpy((char*)output+y*stride,(char*)m.pData+y*m.RowPitch,w*4);
        ctx->Unmap(staging.Get(),0);
        return nullptr;
    }catch(std::exception& e){error=e.what();return error.c_str();}
}
