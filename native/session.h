#pragma once
#include "world.h"
#include <windows.h>
#include <string>
#include <array>
constexpr int maxPlayers=8;
struct Actor{
    unsigned id=0;
    V feet,velocity;
    float facing=0,stride=0,elapsed=0,best=0;
    int ground=-1;
    unsigned won=0,owned=0,equipped=0;
    int checkpoint=0;
    Motion motion;
};
struct Line{unsigned from=0; float sent=0; wchar_t body[81]{};};
struct Snapshot{
    unsigned self=0,count=0;
    float time=0,platform=0;
    Actor players[maxPlayers]{};
    Line messages[5]{};
};
inline std::wstring displayNames[2];
inline std::wstring playerName(unsigned id){
    if(id>=1&&id<=2&&!displayNames[id-1].empty())return displayNames[id-1];
    return L"Player"+std::to_wstring(id);
}
