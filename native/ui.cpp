#include "ui.h"
#include <d2d1.h>
#include <dwrite_3.h>
#include <filesystem>
#include <wrl/client.h>
#include <map>
#include <stdexcept>
#include <cstdio>
using Microsoft::WRL::ComPtr;
Interface ui;
namespace {
ComPtr<ID2D1Factory> factory;
ComPtr<ID2D1RenderTarget> canvas;
ComPtr<ID2D1SolidColorBrush> brush;
ComPtr<IDWriteFactory> fonts;
ComPtr<IDWriteFontCollection1> family;
ComPtr<IDWriteTextFormat> chatFont;
std::map<int,ComPtr<IDWriteTextFormat>> formats;
constexpr UINT white=0xffffff,cyan=0x00b4ff;
void ok(HRESULT result){if(FAILED(result))throw std::runtime_error("UI rendering failed");}
void loadTypeface(){
    ComPtr<IDWriteFactory5> f;
    ok(fonts.As(&f));
    ComPtr<IDWriteFontSetBuilder1> builder;
    ok(f->CreateFontSetBuilder(&builder));
    for(auto file:{L"SourceSansPro-Regular.ttf",L"SourceSansPro-Bold.ttf"}){
        ComPtr<IDWriteFontFile> font;
        ok(f->CreateFontFileReference(std::filesystem::absolute(file).c_str(),nullptr,&font));
        ok(builder->AddFontFile(font.Get()));
    }
    ComPtr<IDWriteFontSet> set;
    ok(builder->CreateFontSet(&set));
    ok(f->CreateFontCollectionFromFontSet(set.Get(),&family));
    UINT index;BOOL found;
    ok(family->FindFamilyName(L"Source Sans Pro",&index,&found));
    if(!found)throw std::runtime_error("Source Sans Pro is missing");
    ok(fonts->CreateTextFormat(L"Source Sans Pro",family.Get(),DWRITE_FONT_WEIGHT_BOLD,
        DWRITE_FONT_STYLE_NORMAL,DWRITE_FONT_STRETCH_NORMAL,18,L"en-US",&chatFont));
    chatFont->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_UNIFORM,20,16);
}
void ink(UINT color,float opacity=1){
    brush->SetColor(D2D1::ColorF(color,opacity));
}
void rect(float x,float y,float w,float h,UINT color,float opacity=1){
    ink(color,opacity);
    canvas->FillRectangle({x,y,x+w,y+h},brush.Get());
}
void text(const std::wstring& s,float x,float y,float w,float h,int size=15,
          UINT color=white,bool center=false,bool bold=false){
    int key=size*4+int(center)+int(bold)*2;
    auto& format=formats[key];
    if(!format){
        ok(fonts->CreateTextFormat(L"Source Sans Pro",family.Get(),bold?DWRITE_FONT_WEIGHT_BOLD:DWRITE_FONT_WEIGHT_NORMAL,
            DWRITE_FONT_STYLE_NORMAL,DWRITE_FONT_STRETCH_NORMAL,float(size),L"en-US",&format));
        format->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        if(center)format->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
        format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    }
    ink(color);
    canvas->DrawText(s.data(),UINT(s.size()),format.Get(),{x,y,x+w,y+h},brush.Get(),D2D1_DRAW_TEXT_OPTIONS_CLIP);
}
bool hover(float x,float y,float w,float h){
    if(ui.mouseLocked())return false;
    return ui.mx>=x&&ui.mx<x+w&&ui.my>=y&&ui.my<y+h;
}
void button(Action id,const std::wstring& label,float x,float y,float w,float h,
            const std::wstring& shortcut=L""){
    ui.controls.push_back({x,y,w,h,id});
    rect(x,y+2,w,h,0,.24f);
    rect(x,y,w,h,hover(x,y,w,h)?0x029ad6:0x4e5563);
    if(shortcut.size()){
        ink(white);
        canvas->DrawRectangle({x+10,y+6,x+48,y+h-6},brush.Get(),2);
        text(shortcut,x+10,y+6,38,h-12,19,white,true,true);
        text(label,x+49,y,w-52,h,20,white,true,true);
    }else text(label,x,y,w,h,19,white,true,true);
}
void line(float x,float y,float a,float b,float weight=2){
    canvas->DrawLine({x,y},{a,b},brush.Get(),weight);
}
void ring(float x,float y,float r,float stroke=2){
    canvas->DrawEllipse({{x,y},r,r},brush.Get(),stroke);
}
void arrow(float x,float y,float direction,bool hot){
    ink(hot?cyan:white);
    line(x-direction*5,y-10,x+direction*5,y,4);
    line(x+direction*5,y,x-direction*5,y+10,4);
}
void settingRow(Action action,const wchar_t* label,bool on,float x,float y,float span){
    float right=x+span-12,left=right-270;
    if(hover(x,y,span,50))rect(x,y,span,50,white,.12f);
    text(label,x+14,y,span-305,50,20,white,false,true);
    ui.controls.push_back({left,y,270,50,action});
    bool hot=hover(left,y,270,50);
    arrow(left+18,y+25,-1,hot);
    arrow(right-18,y+25,1,hot);
    text(on?L"On":L"Off",left,y,270,50,20,white,true,true);
}
void tabIcon(Action t,float x,float y,unsigned c){
    ink(c);
    if(t==People){
        ring(x-3,y-6,6);line(x-14,y+11,x+8,y+11);
        line(x-13,y+11,x-10,y+3);line(x+7,y+11,x+4,y+3);
        line(x-10,y+3,x+4,y+3);
        line(x+6,y-10,x+10,y-6);line(x+10,y-6,x+7,y-1);
        line(x+8,y+2,x+13,y+8);line(x+13,y+8,x+10,y+8);
    }else if(t==Settings){
        ring(x,y,9);ring(x,y,4);
        for(int i=0;i<8;i++){
            float dx=cosf(i*.785398f),dy=sinf(i*.785398f);
            line(x+9*dx,y+9*dy,x+13*dx,y+13*dy,4);
        }
    }else if(t==Places){
        for(int i:{-1,1})for(int j:{-1,1})
            canvas->DrawRectangle({x+i*7-5,y+j*7-5,x+i*7+5,y+j*7+5},brush.Get(),2);
    }else{
        ring(x,y,12);text(L"?",x-10,y-14,20,26,21,c,true,true);
    }
}
void miniAvatar(float x,float y,unsigned id){
    constexpr unsigned shirts[]={0x8857b7,0x197ad2,0xc53a34,0x139779,0xf48c25};
    rect(x+7,y+4,12,10,0xffc532);rect(x+6,y+1,14,5,0xe04532);
    rect(x+9,y+8,2,2,0x402418);rect(x+15,y+8,2,2,0x402418);
    rect(x,y+15,26,8,shirts[id%5]);rect(x+6,y+20,14,8,shirts[id%5]);
    for(float offset:{0.f,20.f}){
        rect(x+offset,y+23,6,6,0xffc532);
        rect(x+6+offset*.4f,y+28,6,12,0x233e64);
    }
}
std::wstring seconds(float f){
    if(!f)return L"-";
    wchar_t out[32];swprintf_s(out,L"%.2f s",f);return out;
}
unsigned color(unsigned id){
    constexpr unsigned palette[]={0xffc051,0x56c0ff,0x81de61,0xf992b2,0xf5b063};
    return palette[id%5];
}
// Measure the whole message so names and wrapped text share a baseline.
void drawMessages(const Snapshot& state,float width,float height,float lastHover){
    struct Row{
        ComPtr<IDWriteTextLayout> layout;
        unsigned length,id;
        float alpha,h;
    };
    std::vector<Row> rows;
    float total=0;
    for(const auto& msg:state.messages)if(msg.from){
        float alpha=std::clamp((30.8f-state.time+std::max(lastHover,msg.sent))/.8f,0.f,1.f);
        if(alpha==0)continue;
        auto name=L"["+playerName(msg.from)+L"]:";
        auto body=name+L" "+msg.body;
        Row row{};row.length=UINT(name.size());row.alpha=alpha;row.id=msg.from;
        ok(fonts->CreateTextLayout(body.data(),UINT(body.size()),chatFont.Get(),width-12,2000,&row.layout));
        DWRITE_TEXT_METRICS metrics{};row.layout->GetMetrics(&metrics);
        row.h=metrics.height;total+=row.h;
        rows.push_back(row);
    }
    canvas->PushAxisAlignedClip({0,36,width,36+height},D2D1_ANTIALIAS_MODE_ALIASED);
    float y=39+std::min(0.f,height-6-total);
    for(auto& row:rows){
        ink(0,.85f*row.alpha);
        for(float dx:{-1.f,1.f})for(float dy:{-1.f,1.f})
            canvas->DrawTextLayout({6+dx,y+dy},row.layout.Get(),brush.Get());
        ComPtr<ID2D1SolidColorBrush> nameBrush;
        ok(canvas->CreateSolidColorBrush(D2D1::ColorF(color(row.id),row.alpha),&nameBrush));
        row.layout->SetDrawingEffect(nameBrush.Get(),{0,row.length});
        ink(white,row.alpha);
        canvas->DrawTextLayout({6,y},row.layout.Get(),brush.Get());y+=row.h;
    }
    canvas->PopAxisAlignedClip();
}
}
Action Interface::hit(int x,int y)const{
    for(auto& b:controls)if(x>=b.x&&y>=b.y&&x<b.x+b.w&&y<b.y+b.h)return b.action;
    return None;
}
void Interface::detach(){brush.Reset();canvas.Reset();}
void Interface::attach(IDXGISurface* surface){
    if(!factory)ok(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,factory.GetAddressOf()));
    if(!fonts)ok(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory),
                reinterpret_cast<IUnknown**>(fonts.GetAddressOf())));
    if(!family)loadTypeface();
    auto props=D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_IGNORE),96,96);
    ok(factory->CreateDxgiSurfaceRenderTarget(surface,&props,&canvas));
    ok(canvas->CreateSolidColorBrush(D2D1::ColorF(white),&brush));
}
void Interface::draw(int width,int height,const Snapshot& state){
    controls.clear();
    canvas->BeginDraw();
    float W=float(width),H=float(height);
    scale=std::min({1.f,W/710,H/510});
    W/=scale;H/=scale;
    canvas->SetTransform(D2D1::Matrix3x2F::Scale(scale,scale));
    rect(0,0,W,36,0,.5f);
    for(int i=0;i<3;i++)rect(12,9+i*8,26,3,white);
    ink(chat?cyan:white);
    canvas->DrawRectangle({61,8,83,24},brush.Get(),2);
    canvas->DrawLine({67,24},{67,30},brush.Get(),2);
    canvas->DrawLine({67,30},{74,24},brush.Get(),2);
    for(int i=0;i<3;i++)rect(65+6*i,15,2,2,chat?cyan:white);
    ink(inventory?cyan:white);
    canvas->DrawRectangle({111,11,129,29},brush.Get(),2);
    canvas->DrawRectangle({116,6,124,11},brush.Get(),2);
    line(111,18,129,18);line(120,18,120,22,3);
    float boardWidth=176+76.f*stats.size(),left=W-boardWidth;
    text(playerName(state.self),left+10,1,158,19,14,white,false,true);
    rect(left+10,24,156,3,0x292929,.68f);
    rect(left+10,24,156*health,3,health>.55f?0x18df78:health>.25f?0xffcf32:0xec3636);
    for(size_t i=0;i<stats.size();i++){
        float x=left+176+76.f*i;
        text(stats[i].name,x,0,74,16,13,white,true);
        text(stats[i].value,x,15,74,17,13,white,true,true);
    }
    const Actor* me=nullptr;
    for(unsigned i=0;i<state.count;i++)if(state.players[i].id==state.self)me=&state.players[i];
    if(!paused){
        controls.push_back({0,0,48,36,Menu});
        controls.push_back({48,0,48,36,Chat});
        controls.push_back({96,0,48,36,Backpack});
        controls.push_back({left,0,boardWidth,36,ToggleRoster});
        if(roster&&state.count){
            float y=37;
            for(auto& row:rows){
                bool team=row.id==0,self=row.id==int(state.self);
                float h=team?19.f:23.f;
                unsigned tint=team?unsigned(row.color):0x11181e;
                float opacity=team?.77f:.57f;
                rect(left,y,175,h,tint,opacity);
                if(self){
                    rect(left+7,y+4,15,15,0x133344);
                    ink(0x6fd6fb);line(left+10,y+13,left+14,y+9,2);line(left+14,y+9,left+19,y+13,2);
                }
                text(team?row.name:playerName(row.id),left+(self?27:5),y,self?145:166,h,13,white,false,team);
                for(size_t i=0;i<stats.size();i++){
                    float x=left+176+76.f*i;
                    rect(x,y,75,h,tint,opacity);
                    if(i<row.cells.size())text(row.cells[i],x,y,74,h,13,white,true,team);
                }
                y+=h+2;
            }
        }
        if(chat){
            float cw=roundf(W*.30f),ch=roundf((H-36)*.25f)-18;
            bool open=typing||hover(0,36,cw,ch+42);
            static float lastHover=-100;
            if(lastHover>state.time)lastHover=-100;
            if(open)lastHover=state.time;
            float fade=std::clamp((1.3f-state.time+lastHover)/.8f,0.f,1.f);
            if(fade>0)rect(0,36,cw,ch,0,.42f*fade);
            drawMessages(state,cw,ch,lastHover);
            float by=36+ch;
            rect(0,by,cw,42,0,.23f+.19f*fade);
            rect(7,by+7,cw-14,28,white,typing?.95f:.65f);
            std::wstring prompt=cw<282?L"Press / to chat":L"To chat click here or press \"/\" key";
            if(typing){
                prompt=draft+L"|";
                ComPtr<IDWriteTextLayout> measure;
                ok(fonts->CreateTextLayout(prompt.data(),UINT(prompt.size()),chatFont.Get(),3000,28,&measure));
                DWRITE_TEXT_METRICS m{};measure->GetMetrics(&m);
                canvas->PushAxisAlignedClip({12,by+7,cw-12,by+35},D2D1_ANTIALIAS_MODE_ALIASED);
                text(prompt,12+std::min(0.f,cw-26-m.width),by+7,3000,28,18,0,false,true);
                canvas->PopAxisAlignedClip();
            }else text(prompt,12,by+7,cw-24,28,18,0x333333,false,true);
            controls.push_back({0,by,cw,42,Focus});
        }
        if(inventory){
            float bw=std::min(655.f,W-32);
            rect((W-bw)/2,H-290,bw,214,0x1f1f1f,.65f);
            text(L"Backpack",(W-bw)/2+12,H-288,bw-24,32,18,white,false,true);
            text(slotCount?L"Select a tool below or press its number.":L"Your backpack is empty.",(W-bw)/2,H-229,bw,80,18,white,true);
        }
        float rowY=H-70;
        for(int i=0;i<slotCount;++i){
            float x=slots[i].x=W/2-slotCount*34+i*68;
            bool active=selected==i+1;
            rect(x,rowY,64,62,active?cyan:0x17191d,active?.93f:.7f);
            if(active)rect(x+3,rowY+3,58,56,0x20262e,.84f);
            text(std::to_wstring(i+1),x+6,rowY+1,25,18,14,white,false,true);
            text(slots[i].name,x+2,rowY+15,60,42,14,white,true,true);
            controls.push_back({x,rowY,64,62,ToolSlot});
            if(hover(x,rowY,64,62)&&!slots[i].tip.empty()){
                float tx=std::clamp(x-90,0.f,W-248);
                rect(tx,rowY-38,248,32,0,.8f);
                text(slots[i].tip,tx,rowY-38,248,32,15,white,true);
            }
        }
        if(promptKey&&!inventory&&!typing){
            float x=W/2-136,y=H-168;
            rect(x,y,272,72,0x151b21,.84f);
            rect(x+12,y+12,46,46,white,.92f);
            text(std::wstring(1,wchar_t(promptKey)),x+12,y+12,46,46,24,0x17232e,true,true);
            text(object,x+72,y+5,194,25,15,0xc8d5df);
            text(prompt,x+72,y+27,194,35,21,white,false,true);
            rect(x,y+68,272*progress,4,cyan);
            controls.push_back({x,y,272,72,UsePrompt});
        }
        if(driving&&speedHud&&!inventory){
            float left=W*.5f-144,top=H-(slotCount?152.f:90.f);
            float speed=fabsf(carSpeed),ratio=std::clamp(speed/std::max(1.f,carLimit),0.f,1.f);
            unsigned tint=braking?0xff784b:0x64d8ff;
            if(damage>0){
                rect(left,top-26,288,25,0x431b1a,.9f);
                text(damage>=100?L"Engine disabled":L"Damage  "+std::to_wstring(int(damage+.5f))+L"%",left,top-26,288,25,16,0xffc593,true,true);
            }
            rect(left,top,288,76,0x111820,.83f);
            text(L"Speed",left+13,top+3,80,34,20,white,false,true);
            text(!axles?L"NO WHEELS":braking?L"BRAKE":carSpeed<-.05f?L"R":carSpeed>.05f?L"D":L"N",
                 left+88,top+4,100,33,15,tint,true,true);
            text(std::to_wstring(int(speed+.5f)),left+202,top+2,70,36,25,white,true,true);
            rect(left+14,top+39,260,10,white,.23f);
            rect(left+14,top+39,260*ratio,10,tint);
            text(L"W/S   Drive     A/D   Steer     Space   Exit",left+8,top+51,272,23,14,white,true);
        }else if(seated&&!driving&&!inventory)text(L"Space to stand",W/2-90,H-98,180,24,16,white,true,true);
        if(me&&me->owned&&!me->won){
            float sx=W/2-30,sy=H-65;
            controls.push_back({sx,sy,60,60,Equip});
            rect(sx,sy,60,60,0x1f1f1f,.5f);
            if(me->equipped){
                ink(0x5a8ee9);
                canvas->DrawRectangle({sx+3,sy+3,sx+57,sy+57},brush.Get(),6);
            }
            text(L"1",sx+7,sy+4,40,17,13);
            text(L"Spring",sx,sy+17,60,28,14,white,true,true);
        }
        if(me&&!me->won&&summit&&!inventory){
            std::wstring hint=!summit?L"Jump across to the red gate":me->checkpoint?L"Checkpoint "+std::to_wstring(me->checkpoint)+L" / 3":L"Reach the cyan flag";
            if(me->owned&&!me->equipped)hint=L"Press 1 to equip the spring";
            else if(me->feet.z>45&&!me->owned)hint=L"Land on violet for the spring";
            else if(me->checkpoint==1&&!me->owned)hint=L"Orange launches you forward";
            rect(W/2-136,H-106,272,29,0x1f1f1f,.55f);
            text(hint,W/2-136,H-106,272,29,16,white,true,true);
        }
        if(me&&me->won){
            rect(W/2-180,H/2-60,360,120,0x1f1f1f,.8f);
            text(L"Finish   "+seconds(me->elapsed),W/2-180,H/2-56,360,44,24,white,true,true);
            text(L"Local best   "+seconds(personal[summit]),W/2-180,H/2-12,360,28,16,white,true);
            text(L"Press R to run again",W/2-180,H/2+20,360,31,16,white,true);
        }else if(me&&me->elapsed&&!inventory){
            text(seconds(me->elapsed),W-109,H-34,100,28,18,0,true,true);
            text(seconds(me->elapsed),W-110,H-35,100,28,18,white,true,true);
        }
        if(mouseLocked()){
            float x=W/2,y=H/2;
            ink(0x111111,.85f);ring(x,y,8,4);ring(x,y,1,3);
            ink(white);ring(x,y,8,2);ring(x,y,1,1);
        }
    }else{
        rect(0,0,W,H,0x292929,.8f);
        float span=std::min(W-32,800.f),x=(W-span)/2,top=std::max(12.f,(H-580)/2);
        float bottom=H-top-50;
        if(confirm!=None){
            float cx=W/2,cy=H/2;
            text(confirm==Reset?L"Reset your character?":L"Leave this game?",0,cy-88,W,60,28,white,true,true);
            button(Confirm,confirm==Reset?L"Reset":L"Leave",cx-210,cy+4,200,50);
            button(Cancel,L"Cancel",cx+10,cy+4,200,50);
        }else{
            int n=0;
            for(auto t:{People,Settings,Help}){
                float tx=x+span*n++/3,tw=span/3;
                controls.push_back({tx,top,tw,60,t});
                rect(tx,top,tw,60,hover(tx,top,tw,60)?0x606975:0x4e5563);
                unsigned tint=t==tab?white:0xd0d3d7;
                tabIcon(t,tx+tw/2-39,top+29,tint);
                text(t==People?L"Players":t==Help?L"Help":t==Places?L"Places":L"Settings",tx+32,top-1,tw-32,60,21,tint,true,true);
                if(t==tab)rect(tx,top+55,tw-1,5,cyan);
            }
            float y=top+72;
            if(tab==People){
                float row=std::min(55.f,(bottom-y-24)/maxPlayers);
                for(unsigned i=0;i<state.count;i++){
                    auto& p=state.players[i];
                    rect(x,y,span,row,white,.12f);
                    miniAvatar(x+16,y+(row-40)/2,p.id);
                    text(playerName(p.id),x+60,y,span-240,row,20);
                    text(p.id==state.self?L"You":L"",x+span-190,y,170,row,16,white,true);
                    y+=row+2;
                }
            }else if(tab==Places){
                for(auto a:{Yard,Summit}){
                    bool yard=a==Yard;
                    rect(x,y,span,104,white,.12f);
                    rect(x,y,5,104,yard?0x58b1ee:0xaa76ed);
                    text(yard?L"Signal Yard":L"Beacon Summit",x+18,y+10,span-205,37,22,white,false,true);
                    text(yard?L"Short course   /   Three jumps over the canal":L"Long course   /   Checkpoints, launch pad and spring",
                         x+18,y+42,span-205,30,16);
                    text(L"Local best   "+seconds(personal[!yard]),x+18,y+70,span-205,24,14);
                    button(a,yard!=summit?L"Resume":L"Play",x+span-162,y+29,144,46);
                    y+=116;
                }
                text(L"Changing places leaves this session and clears your current run.",x+8,y,span-16,32,15);
            }else if(tab==Settings){
                settingRow(ShiftOption,L"Shift Lock Switch",allowShift,x,y,span);
                y+=55;
                float left=x+span-282;
                if(hover(x,y,span,50))rect(x,y,span,50,white,.12f);
                text(L"Camera Sensitivity",x+14,y,span-305,50,20,white,false,true);
                controls.push_back({left,y,44,50,Slower});
                controls.push_back({left+226,y,44,50,Faster});
                arrow(left+18,y+25,-1,hover(left,y,44,50));
                arrow(left+252,y+25,1,hover(left+226,y,44,50));
                for(int i=0;i<10;i++)rect(left+46+i*13,y+15,11,20,i<sensitivity*(10.f/3)-.5f?cyan:0x8e949a);
                text(std::to_wstring(int(sensitivity*100+.5f))+L"%",left+177,y,56,50,16,white,true,true);
                y+=55;
                settingRow(Reverse,L"Camera Inverted",invert,x,y,span);y+=55;
                settingRow(ToggleRoster,L"Player List",roster,x,y,span);y+=55;
                settingRow(Audio,L"Sound Effects",audio,x,y,span);y+=55;
            }else{
                for(auto line:{L"W A S D     Move relative to the camera",L"Space     Jump    /    Hold to repeat",
                    L"Shift     Toggle shoulder view     |     Backquote     Backpack",
                    L"Right drag     Orbit camera     |     Wheel     Zoom",
                    L"Tab     Player list     |     /     Local chat     |     Enter     Send",
                    L"R     Reset     |     Esc     Menu     |     Shift + F5     Stop playtest"}){
                    text(line,x+12,y,span-24,34,16);y+=35;
                }
            }
            for(int i=0;i<3;i++)
                button(i==0?Reset:i==1?Leave:Resume,i==0?L"Reset Character":i==1?L"Leave Game":L"Resume Game",
                    x+(span+10)*i/3,bottom,(span-20)/3,50,i==0?L"R":i==1?L"L":L"ESC");
        }
    }
    ok(canvas->EndDraw());
}
