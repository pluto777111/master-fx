#pragma once
#include <opxy/effect.hpp>

namespace ottsend {
// The OTT processor (about 300 bytes, with 64-bit members) and its 1 KiB
// output block live in the send's buffer, not in State: State stays small
// and 4-byte aligned, and the block stays off the audio stack.
const opxy::u32 kBufferWords = 512;  // definition.json: bufferBytes 2048
struct State {
    opxy::u32 ready;   // 0 until process has reset the processor in the buffer
    opxy::i32 wet;     // smoothed return level, Q31
};
void initialize(State& state);
void process(State& state, opxy::Buffer buffer, opxy::Channel left, opxy::Channel right,
             opxy::Parameters parameters);
}
