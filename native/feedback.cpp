#include "feedback.h"
#include "footfalls.h"
#include <stdexcept>
#include "ui.h"
#include <xaudio2.h>
#include <wrl/client.h>
#include <fstream>
#include <filesystem>
#include <cstring>
#include <array>

namespace {
const wchar_t* config(){
    static auto path=std::filesystem::absolute("local.ini").wstring();
    return path.c_str();
}
int read(const wchar_t* key,int value=0){
    return GetPrivateProfileIntW(L"Game",key,value,config());
}
void write(const wchar_t* key,int value){
    WritePrivateProfileStringW(L"Game",key,std::to_wstring(value).c_str(),config());
}
// Original, short mono cues. Keep PCM alive for the entire asynchronous playback.
enum Sound {Jump,Land,Checkpoint,Tool,Win,Launch,StepA,StepB,StepC,StepD,Splash,PaddleA,PaddleB};
using Clip=std::vector<unsigned char>;
Clip synth(float low,float high,float duration,bool arpeggio){
    constexpr int rate=22050;
    int count=int(rate*duration);
    Clip data(44+count*2);
    auto put=[&](int at,unsigned value,int size=4){memcpy(data.data()+at,&value,size);};
    memcpy(data.data(),"RIFF",4);put(4,unsigned(data.size()-8));
    memcpy(data.data()+8,"WAVEfmt ",8);put(16,16);put(20,1,2);put(22,1,2);
    put(24,rate);put(28,rate*2);put(32,2,2);put(34,16,2);
    memcpy(data.data()+36,"data",4);put(40,count*2);
    float phase=0;
    for(int i=0;i<count;i++){
        float t=float(i)/count,freq=low+(high-low)*t;
        if(arpeggio){
            constexpr float notes[]={1,1.25f,1.5f,2};
            freq=low*notes[int(t*4)];
        }
        phase+=6.283185f*freq/rate;
        float env=std::min(1.f,i/90.f)*std::min(1.f,(count-i)/300.f)*(1-t*.75f);
        short v=short((sinf(phase)+.18f*sinf(phase*2))*env*4100);
        memcpy(data.data()+44+i*2,&v,2);
    }
    return data;
}
// Play the synthesized contacts at native pitch. Submit only the contact
// that the player triggered, so stopping never leaves a queued loop.
constexpr float stepVolume=1.f;
Clip loadPCM(const char* path, unsigned frames){
    std::ifstream file(path,std::ios::binary);
    Clip bytes(44+2*frames);
    constexpr WAVEFORMATEX format{WAVE_FORMAT_PCM,1,22050,44100,2,16,0};
    if(!file.read(reinterpret_cast<char*>(bytes.data()),bytes.size()) ||
       memcmp(bytes.data(),"RIFF",4)||memcmp(bytes.data()+8,"WAVEfmt ",8)||
       memcmp(bytes.data()+20,&format,16)||memcmp(bytes.data()+36,"data",4))
        throw std::runtime_error(std::string("Missing or invalid ")+path);
    return bytes;
}
Clip footstep(int index){
    static const Clip source=loadPCM("walking.wav",footfalls::offsets.back());
    auto first=source.begin()+44+2*footfalls::offsets[index];
    auto last=source.begin()+44+2*footfalls::offsets[index+1];
    Clip result(source.begin(),source.begin()+44);
    result.insert(result.end(),first,last);
    return result;
}
const Clip& sample(Sound s){
    static const std::array<Clip,13> clips={loadPCM("jump.wav",6174),loadPCM("land.wav",4851),
        synth(480,0,.32f,true),synth(660,980,.14f,false),synth(395,0,.68f,true),synth(160,940,.27f,false),
        footstep(0),footstep(1),footstep(2),footstep(3),loadPCM("splash.wav",11800),loadPCM("paddle1.wav",10000),loadPCM("paddle2.wav",10000)};
    return clips[s];
}
struct Mixer{
    Microsoft::WRL::ComPtr<IXAudio2> engine;
    IXAudio2MasteringVoice* main=nullptr;
    IXAudio2SourceVoice* voices[8]{};
    struct Channel {int id=0; IXAudio2SourceVoice* voice=nullptr;};
    Channel channels[32]{};
    unsigned next=0;
    bool ready=false;
    Mixer(){
        if(FAILED(XAudio2Create(&engine))||FAILED(engine->CreateMasteringVoice(&main)))return;
        WAVEFORMATEX fmt{WAVE_FORMAT_PCM,1,22050,44100,2,16,0};
        for(auto& v:voices)if(FAILED(engine->CreateSourceVoice(&v,&fmt)))return;
        ready=true;
    }
    ~Mixer(){
        for(auto& c:channels)if(c.voice)c.voice->DestroyVoice();
        for(auto v:voices)if(v)v->DestroyVoice();
        if(main)main->DestroyVoice();
    }
};
std::unique_ptr<Mixer> mix;
void cue(Sound s,float volume=.65f){
    if(!ui.audio)return;
    auto& clip=sample(s);
    if(!mix)mix=std::make_unique<Mixer>();
    if(!mix->ready)return;
    auto v=mix->voices[mix->next++%8];
    v->Stop();v->FlushSourceBuffers();
    XAUDIO2_BUFFER buf{};buf.Flags=XAUDIO2_END_OF_STREAM;
    buf.pAudioData=clip.data()+44;buf.AudioBytes=UINT32(clip.size()-44);
    v->SetVolume(volume);
    if(SUCCEEDED(v->SubmitSourceBuffer(&buf)))v->Start();
}
}
void stopAudio(){mix.reset();}
// A distinct voice per playing Sound keeps loops independent of footsteps.
static unsigned startedSounds;
static UINT64 playedSoundFrames;
extern "C" __declspec(dllexport) UINT64 SoundFrames(){return playedSoundFrames;}
extern "C" __declspec(dllexport) unsigned StartedSounds(){return startedSounds;}
float playerSound(int id,int command,int preset,float volume,float speed,bool loop){
    static const std::array<Clip,5> cues={
        synth(830,170,.075f,false),synth(520,795,.32f,true),synth(180,68,.54f,false),
        synth(390,780,.65f,true),synth(145,148,1.2f,false)};
    static constexpr Sound motionCues[]={Splash,PaddleA,PaddleB,Jump,Land,StepA};
    if(preset<1||preset>11)return -1;
    const auto& clip=preset<=5?cues[preset-1]:sample(motionCues[preset-6]);
    float seconds=float(clip.size()-44)/44100;
    if(!command||!ui.audio)return seconds;
    if(!mix)mix=std::make_unique<Mixer>();
    if(!mix->ready)return seconds;
    Mixer::Channel* slot=nullptr;
    for(auto& c:mix->channels){
        if(c.id==id){slot=&c;break;}
        if(!c.id)slot=&c;
    }
    if(!slot||(!slot->id&&command!=1))return command==1?-1:seconds;
    auto& v=slot->voice;
    if(command==1){
        if(v){v->DestroyVoice();v=nullptr;}
        WAVEFORMATEX fmt{WAVE_FORMAT_PCM,1,22050,44100,2,16,0};
        if(FAILED(mix->engine->CreateSourceVoice(&v,&fmt,0,4)))return -1;
        slot->id=id;
        XAUDIO2_BUFFER buf{}; // Keep SamplesPlayed available until this dedicated voice is released.
        buf.pAudioData=clip.data()+44;buf.AudioBytes=UINT32(clip.size()-44);
        if(loop)buf.LoopCount=XAUDIO2_LOOP_INFINITE;
        if(FAILED(v->SubmitSourceBuffer(&buf)))return -1;
    }
    if(command==2){
        XAUDIO2_VOICE_STATE state{};
        v->GetState(&state);
        playedSoundFrames+=state.SamplesPlayed;
        v->DestroyVoice();v=nullptr;slot->id=0;return seconds;
    }
    if(command==3){v->Stop();return seconds;}
    v->SetVolume(volume);v->SetFrequencyRatio(speed);
    if(command==1||command==4){
        if(FAILED(v->Start()))return -1;
        ++startedSounds;
    }
    return seconds;
}
void loadPreferences(){
    ui.allowShift=read(L"ShiftLock",1)!=0;
    ui.sensitivity=std::clamp(read(L"Sensitivity",100),20,300)/100.f;
    ui.invert=read(L"Invert")!=0;ui.audio=read(L"Sound",1)!=0;
    ui.personal[0]=std::max(0,read(L"YardMs"))*.001f;
    ui.personal[1]=std::max(0,read(L"SummitMs"))*.001f;
}
void savePreferences(){
    write(L"ShiftLock",ui.allowShift);
    write(L"Sensitivity",int(ui.sensitivity*100+.5f));
    write(L"Invert",ui.invert);write(L"Sound",ui.audio);
}
void updateFeedback(const World& a,const World& b){
    if(!a.won&&b.won){
        auto key=ui.summit?L"SummitMs":L"YardMs";
        int best=read(key),ms=int(b.elapsed*1000+.5f);
        if(ms>0&&(best<=0||ms<best)){best=ms;write(key,best);}
        ui.personal[ui.summit]=best*.001f;
        cue(Win);
    }else if(a.checkpoint!=b.checkpoint&&b.checkpoint)cue(Checkpoint);
    else if(!a.spring&&b.spring)cue(Tool);
    else if(!a.motion.wet&&b.motion.wet)cue(Splash,std::clamp(.36f-a.velocity.y*.014f,.35f,.94f));
    else if(a.motion.swimming&&!b.motion.swimming&&b.velocity.y>20)cue(Splash,.41f);
    else if(int(a.motion.strokes)!=int(b.motion.strokes))cue(int(b.motion.strokes)%2?PaddleA:PaddleB,.6f);
    else if(a.velocity.y<30&&b.velocity.y>75)cue(Launch);
    else if(a.ground>=0&&b.ground<0&&b.velocity.y>0)cue(Jump);
    else if(a.ground<0&&b.ground>=0&&b.motion.impact>20)cue(Land,std::clamp((b.motion.impact-15)/65,.21f,.9f));
    // The landing already voices the first contact during impact recovery.
    if(!b.motion.wet&&b.ground>=0&&a.ground>=0&&b.motion.landing<=0&&b.motion.steps>a.motion.steps)
        cue(Sound(StepA+(b.motion.steps-1)%4),stepVolume);
}
