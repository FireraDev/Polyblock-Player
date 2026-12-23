#pragma once
#include "world.h"
void loadPreferences();
void savePreferences();
void updateFeedback(const World& previous,const World& current);
void stopAudio();
