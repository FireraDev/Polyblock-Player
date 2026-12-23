cbuffer Frame:register(b0){
    row_major float4x4 vp;
    row_major float4x4 light;
    float4 eyeTime;
    float4 forwardAspect;
    float4 lamps[80]; // origin, radiance, direction/cone and two surface axes
    uint lampCount;
    float4 swimmer;
};
struct Vert {float3 pos:POSITION;float3 n:NORMAL;float4 tint:COLOR;};
struct Pixel {float4 pos:SV_POSITION;float3 p:POSITION;float3 n:NORMAL;nointerpolation float4 tint:COLOR;float3 blend:TEXCOORD0;};
float4 shadowVS(Vert v):SV_POSITION{return mul(float4(v.pos,1),light);}
Pixel sceneVS(Vert v){
    Pixel o;
    o.pos=mul(float4(v.pos,1),vp);
    o.p=v.pos;o.n=v.n;o.tint=v.tint;o.blend=v.tint.xyz;
    return o;
}
struct Sky {float4 pos:SV_POSITION;float2 xy:TEXCOORD;};
Sky skyVS(uint id:SV_VertexID){
    Sky o;
    o.xy=float2((id<<1)&2,id&2)*2-1;
    o.pos=float4(o.xy,1,1);
    return o;
}
static const float3 haze=float3(.76,.89,1);
float hash2(float2 v){
    float3 q=frac(v.xyx*float3(.1031,.1030,.0973));
    q+=dot(q,q.yzx+33.33);
    return frac((q.x+q.y)*q.z);
}
float cloudNoise(float2 p){
    float2 i=floor(p),u=frac(p);
    u=u*u*(3-2*u);
    return lerp(lerp(hash2(i),hash2(i+float2(1,0)),u.x),
                lerp(hash2(i+float2(0,1)),hash2(i+1),u.x),u.y);
}
float4 skyPS(Sky s):SV_TARGET{
    float3 f=forwardAspect.xyz;
    float3 r=normalize(cross(float3(0,1,0),f));
    float3 ray=normalize(f+.7002*(r*s.xy.x*forwardAspect.w+cross(f,r)*s.xy.y));
    float3 sky=lerp(haze,float3(.28,.753,.826),saturate(pow(max(ray.y,0),.6)*1.5));
    float2 p=ray.xz*1.32/max(.085,ray.y+.085)+float2(1.8+eyeTime.w*.007,14);
    float density=0,weight=.53;
    [unroll]for(int octave=0;octave<5;octave++){
        density+=cloudNoise(p)*weight;
        p=float2(p.x*1.7+p.y,p.y*1.7-p.x)+11.2;
        weight*=.5;
    }
    float clouds=smoothstep(.397,.72,density)*smoothstep(.005,.135,ray.y);
    return float4(lerp(sky,float3(1,1,1),clouds*.96),1);
}
Texture2D<float> depthMap:register(t0);
SamplerComparisonState compareDepth:register(s0);
Texture2D surfaceMap:register(t2);
Texture2D grassMap:register(t1);
SamplerState grassSampler:register(s1);
float4 sparkPS(Pixel v):SV_TARGET{
    float glow=saturate(1-dot(v.n.xy,v.n.xy));
    float opacity=glow*glow*v.tint.w;
    int effect=int(round(v.n.z));
    if(effect==6) return float4(v.tint.rgb,1)*opacity;
    if(effect==5){
        float flame=glow*glow*v.tint.w;
        return float4(v.tint.rgb*flame*1.22,flame*.88);
    }
    if(effect==7){
        float2 uv=abs(v.n.xy);
        opacity=v.tint.w*(pow(glow,14)+pow(saturate(1-min(uv.x,uv.y)*9),3)*glow);
    }
    return float4(v.tint.rgb*opacity,0);
}
float4 scenePS(Pixel v):SV_TARGET{
    float3 n=normalize(v.n);
    bool terrain=v.tint.w>17.5;
    float3 rgb=terrain?float3(1,1,1):v.tint.rgb;
    float dist=length(v.p-eyeTime.xyz);
    if(v.tint.w==7||terrain){
        float2 plane=abs(n.y)>.5?v.p.xz:(abs(n.x)>.5?v.p.zy:v.p.xy);
        // Rotate the seamless tile away from the grid of the course.
        float2 coord=float2(.8*plane.x-.6*plane.y,.6*plane.x+.8*plane.y)/5.35;
        float variation=cloudNoise(plane*.32)*.09+cloudNoise(plane*.097)*.09;
        float3 turf=grassMap.Sample(grassSampler,coord).rgb;
        float3 soft=grassMap.SampleLevel(grassSampler,coord,1).rgb;
        float nearWeight=1-smoothstep(6,12,dist);
        turf=lerp(turf,soft,.19*nearWeight);
        turf=(turf-float3(.18,.35,.18))*.64+float3(.213,.348,.218);
        turf+=.033*(surfaceMap.Sample(grassSampler,plane/4).g-.5);
        rgb*=turf*(.91+variation);
    }
    if(v.tint.w==1 && n.y>.95){
        float2 uv=frac(v.p.xz)-.5;
        float d=max(abs(uv.x),abs(uv.y));
        float w=max(fwidth(d),.012);
        float rim=saturate(1-abs(d-.29)/w)*saturate(1-dist/50);
        rgb*=1+.22*rim*clamp((uv.x-uv.y)*4,-1,1)+.04*saturate((.29-d)/w);
    }
    float mat=v.tint.w;
    float3 eyeDir=normalize(eyeTime.xyz-v.p);
    float3 l=normalize(float3(-.56,1,-.42));
    float3 halfDir=normalize(l+eyeDir);
    float gloss=.036;
    float power=32;
    if(mat>=8&&!terrain){
        float2 p=abs(n.y)>.5?v.p.xz:(abs(n.x)>.5?v.p.zy:v.p.xy);
        float4 noise=surfaceMap.Sample(grassSampler,p/12)-.5;
        float detail=noise.z*.18+noise.w*.21;
        float textureValue=1;
        gloss=.005;
        if(mat==8 || mat==13){
            float2 wood=mat==8?p.yx:p;
            float seam=abs(frac(wood.y)-.5);
            float bend=cloudNoise(wood*float2(.42,.75));
            float4 grain=surfaceMap.Sample(grassSampler,float2(wood.x,wood.y*13+bend*.65)/14)-.5;
            textureValue=.936+grain.r*.135+grain.g*.185+grain.b*.155+detail*.28;
            if(mat==13){
                textureValue+=.13*(hash2(float2(floor(wood.y),1))-.5);
                textureValue*=1-.27*smoothstep(.46,.498,seam);
            }
        }else if(mat==9){
            textureValue=.99+.12*noise.y+detail+.035*noise.x;
        }else if(mat==10){
            float2 brick=p/float2(2,1);
            brick.x+=.5*(floor(brick.y)-2*floor(brick.y*.5));
            float2 edge=(.5-abs(frac(brick)-.5))*float2(2,1);
            float mortar=1-smoothstep(.012,.055,min(edge.x,edge.y)+noise.z*.018);
            textureValue=1+.15*(hash2(floor(brick))-.5)+detail*.67;
            rgb=lerp(rgb,rgb*.5+.11,mortar);
            textureValue+=.085*mortar*sign(frac(brick.y)-.5);
        }else if(mat==11 || mat==17){
            gloss=.38;power=20;
            textureValue=.91+detail*.55+.17*noise.x+.15*abs(eyeDir.y);
            if(mat==17){
                float2 a=float2(p.x+p.y,p.x-p.y)*2;
                float2 f=abs(frac(a)-.5);
                float rib=min(f.x*3+f.y,f.y*3+f.x);
                textureValue+=.23*(1-smoothstep(.21,.38,rib));
            }
        }else if(mat==12){
            float4 strata=surfaceMap.Sample(grassSampler,p*float2(.057,.13))-.5;
            float crag=abs(strata.x+.45*strata.y+.23*noise.z);
            textureValue=.91+crag*.38+detail+.13*strata.y-.07*(1-smoothstep(0,.09,crag));
        }else if(mat==14){
            textureValue=.97+noise.x*.06+detail*.45;
            gloss=.05;
        }else if(mat==15){
            textureValue=.97+noise.y*.07+detail+.032*sin(p.x*9+noise.x*6);
        }else if(mat==16){
            textureValue=.92+.08*noise.x+.09*noise.y+detail*.49;
            rgb*=float3(.89,.91,1.04);
            rgb+=float3(.028,.018,0)*smoothstep(-.1,.32,noise.y);
        }
        rgb*=lerp(textureValue,1,smoothstep(50,115,dist));
    }
    if(terrain){
        float2 plane=v.p.xz;
        float4 grain=surfaceMap.Sample(grassSampler,plane/11)-.5;
        float3 weights=smoothstep(.15,.85,v.blend+grain.g*.19);
        float grit=grain.z*.19+grain.w*.18;
        float3 bed=float3(.84,.72,.52)*(.96+grit+grain.x*.07);
        float3 stone=float3(.48,.446,.395)*(.91+grit+.33*abs(grain.r+.44*grain.g));
        float3 concrete=float3(.58,.61,.63)*(1+grit+grain.y*.15);
        float sum=dot(weights,float3(1,1,1));
        rgb=rgb*saturate(1-sum)+(bed*weights.x+stone*weights.y+concrete*weights.z)/max(1,sum);
        gloss=.004;
    }
    if(mat==3){
        float t=eyeTime.w;
        float2 p=v.p.xz;
        float2 a=surfaceMap.Sample(grassSampler,p/26+t*float2(.013,-.018)).rg;
        float2 b=surfaceMap.Sample(grassSampler,p.yx/15+t*float2(-.021,.009)).gr;
        n=normalize(n+float3(a.x+b.x-1,0,a.y+b.y-1)*.23);
        float2 offset=p-swimmer.xy;
        float radius=length(offset);
        float wake=max(0,swimmer.w)*smoothstep(0,1.2,radius)*(1-smoothstep(1.4,4.8,radius))*saturate(n.y)*saturate(6-abs(v.p.y-swimmer.z));
        float wave=sin(radius*6.2-t*8+2*a.y);
        n=normalize(n+float3(offset.x,0,offset.y)*wave*wake*.073);
        rgb+=float3(.32,.38,.38)*wake*smoothstep(.68,.98,wave);
        float facing=saturate(dot(n,eyeDir));
        float3 skyTint=lerp(haze,float3(.24,.63,.94),1-facing);
        rgb=lerp(rgb*(.86+.16*a.x+.12*b.y),skyTint,.09+.34*pow(1-facing,3));
        gloss=.72;power=100;
    }
    float4 q=mul(float4(v.p+n*.036,1),light);
    float2 uv=q.xy*float2(.5,-.5)+.5;
    float lit=0;
    // Soft visibility with a gradual transition out of the local shadow map.
    [unroll]for(int i=-2;i<=2;i++)[unroll]for(int j=-2;j<=2;j++){
        float weight=(3-abs(i))*(3-abs(j))/81.;
        lit+=weight*depthMap.SampleCmpLevelZero(compareDepth,uv+float2(i,j)*1.48/2048,q.z-.00031);
    }
    lit=lerp(lit,1,smoothstep(.4,.49,max(abs(uv.x-.5),abs(uv.y-.5))));
    float diffuse=saturate(dot(n,l));
    float3 ambient=lerp(float3(.39,.37,.37),float3(.647,.689,.755),n.y*.5+.5);
    float3 shade=ambient+float3(.454,.403,.325)*diffuse*(.09+.91*lit);
    float spec=gloss*pow(saturate(dot(n,halfDir)),power)*lit*diffuse;
    if(mat==5)shade=1.16;
    if(mat==7||terrain)shade*=float3(.987,.99,1.038);
    [loop] for(uint i=0;i<lampCount;i++){
        uint j=i*5;
        float3 delta=lamps[j].xyz-v.p;
        float4 axis=lamps[j+2];
        if(lamps[j+1].w==4){
            float4 u=lamps[j+3],b=lamps[j+4];
            delta-=u.xyz*clamp(dot(delta,u.xyz),-u.w,u.w)+b.xyz*clamp(dot(delta,b.xyz),-b.w,b.w);
        }
        float d=max(length(delta),.001);
        float falloff=saturate(1-d/lamps[j].w);
        if(lamps[j+1].w!=1){
            float cosine=dot(axis.xyz,-delta)/d;
            falloff*=smoothstep(axis.w,axis.w+max(.00001,(1-axis.w)*.28),cosine);
        }
        // Wrap a little around edges so lights inside thin parts remain visible.
        shade+=lamps[j+1].rgb*falloff*falloff*saturate(.24+.76*dot(n,delta)/d);
    }
    float3 result=rgb*shade+spec;
    // Compress overbright faces so the white studs retain detail.
    float3 excess=max(result-.86,0);
    result=min(result,.86)+excess/(1+excess*6);
    return float4(lerp(result,haze,smoothstep(64,254,dist)),1);
}

Texture2D<float4> sceneColor:register(t3);
Texture2D<float> sceneDepth:register(t4);
float linearZ(int2 at){
    return .08/(1-sceneDepth.Load(int3(at,0))*(1-.08/400.));
}
float3 viewPoint(int2 at,float2 size){
    float z=linearZ(at);
    return float3((at+.5-size*.5)*(1.400415/size.y),1)*z;
}
float3 shortSide(float3 a,float3 b){
    return abs(a.z)<abs(b.z)?a:b;
}
float luma(float3 c){return dot(c,float3(.299,.587,.114));}
float4 finishPS(Sky s):SV_TARGET{
    uint w,h;
    sceneDepth.GetDimensions(w,h);
    int2 at=int2(s.pos.xy),last=int2(w,h)-1;
    float3 color=sceneColor.Load(int3(at,0)).rgb;
    if(any(at<=0)||any(at>=last))return float4(color,1);
    float2 size=float2(w,h);
    int2 dx=int2(1,0),dy=int2(0,1);
    float3 p=viewPoint(at,size);
    // Shorter depth gradients keep normals on the same face at silhouettes.
    if(p.z<95){
        float3 right=shortSide(viewPoint(at+dx,size)-p,p-viewPoint(at-dx,size));
        float3 down=shortSide(viewPoint(at+dy,size)-p,p-viewPoint(at-dy,size));
        float3 n=normalize(cross(down,right));
        float pixels=clamp(size.y*1.6/(1.400415*p.z),3,78);
        float2 axis=float2(.940,.342);
        float occ=0;
        [unroll]for(int k=0;k<12;k++){
            float radius=(k+.5)/12;
            int2 offset=round(axis*(1+pixels*radius*radius));
            float3 d=viewPoint(clamp(at+offset,int2(0,0),last),size)-p;
            float d2=dot(d,d);
            occ+=saturate((dot(n,d)-.012)*rsqrt(d2+.0001)-.042)*saturate(1-d2*.32);
            axis=float2(-.73737*axis.x-.67549*axis.y,.67549*axis.x-.73737*axis.y);
        }
        color*=1-min(.38,occ*.104)*(1-smoothstep(48,95,p.z));
    }
    // Blend only along high-contrast contours. Fine texture and the HUD bypass this.
    float3 a=sceneColor.Load(int3(at-dx,0)).rgb,b=sceneColor.Load(int3(at+dx,0)).rgb;
    float3 c=sceneColor.Load(int3(at-dy,0)).rgb,d=sceneColor.Load(int3(at+dy,0)).rgb;
    float x=abs(luma(a-b)),y=abs(luma(c-d));
    float edge=smoothstep(.12,.43,max(x,y));
    float3 along=x>y?(c+d)*.5:(a+b)*.5;
    color=lerp(color,along,.31*edge);
    if(swimmer.w<0){
        color=lerp(color*float3(.55,.91,1.03),float3(.055,.39,.49),1-exp(-.042*p.z));
    }
    return float4(color,1);
}

