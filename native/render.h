#pragma once
#include "world.h"
#include <windows.h>
void init(HWND hwnd);
void render(const World& w,float yaw,float pitch,float zoom,bool capture);
