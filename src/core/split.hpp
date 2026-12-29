// Long messages: when Discord refuses a text because it is too long, sends it in several messages instead.
#pragma once
#include "../common/locate.hpp"
#include <cstdint>
#include <string>
#include <string_view>

struct Cut
{
    std::string piece, rest;
};
// The start of a text, limit units of UTF-16 at most, and what follows. Cuts between two paragraphs, lines or words when it can,
// and closes a block of code to open it again in the rest. No piece: there is no good place.
Cut split_text(std::string_view text, size_t limit);

uint64_t split_hook(const bp::Offsets &o, uint64_t base); // instead of the function that says "too long", 0: not available
uint64_t paste_hook();                                    // instead of the question "does this pasted text become a file?", to call after
void split_set(int count);                                // messages for one press of Enter, 0: off. Any thread
