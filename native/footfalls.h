#pragma once
#include <array>

// Offsets into the supplied four-contact recording, in mono PCM frames.
namespace footfalls {
constexpr int rate=22050;
constexpr std::array<int,5> offsets{0,6712,14808,22008,29139};
constexpr float gap(unsigned after){
    unsigned i=after%4;
    return 16.f*float(offsets[i+1]-offsets[i])/rate;
}
}
