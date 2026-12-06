#pragma once
#include "drawing.hpp"

namespace band {

// Left seat. The lure swings over the microphone as the fish sings.
inline void singer(Art& art, int bounce, int swing) {
    const int x = 44 + swing / 2, y = 158 - bounce;
    const auto scales = rgb(43, 139, 175), fin = rgb(93, 218, 215);
    art.tri(x - 15, y, x - 29, y - 12 + swing, x - 28, y + 13 + swing, fin);
    art.tri(x - 8, y - 9, x - 12, y - 24, x + 6, y - 12, scales);
    art.oval(x, y, 21, 15, scales);
    art.oval(x - 4, y + 6, 10, 5, rgb(58, 177, 181));
    for (int i = 0; i < 3; ++i) art.oval(x - 12 + 5 * i, y + 2, 1, 1, prism::mint);
    art.oval(x + 10, y - 5, 4, 4, prism::ice);
    art.oval(x + 11, y - 5, 2, 2, prism::panel);
    art.oval(x + 18, y + 4, 4, 1 + bounce / 2, prism::panel);
    const int lure = x + 19 + swing;
    art.line(x + 3, y - 13, x + 7, y - 29, fin, 2);
    art.line(x + 7, y - 29, lure, y - 27, fin, 2);
    art.line(lure, y - 27, lure + 2, y - 21, fin);
    art.oval(lure + 2, y - 20, 4, 4, rgb(253, 185, 71));
    art.oval(lure + 2, y - 20, 2, 2, prism::lemon);
    art.line(66, 189, 66, 174, fin, 2);
    art.line(66, 174, 73, 163, fin, 2);
    art.oval(73, 162, 4, 3, prism::ice);
    art.line(60, 190, 72, 190, fin, 2);
}

// Center seat. The crab carries a spiral shell and alternates its claws.
inline void drummer(Art& art, float beat, int side) {
    const int x = 119, y = 151;
    const auto shell = rgb(138, 88, 183), ridge = rgb(221, 168, 236);
    const auto coral = rgb(244, 125, 70), bronze = rgb(244, 192, 94);
    art.oval(x - 3, y - 6, 16, 17, shell);
    art.line(x - 16, y - 8, x - 11, y - 18, ridge, 2);
    art.line(x - 11, y - 18, x, y - 20, ridge, 2);
    art.line(x, y - 20, x + 6, y - 13, ridge, 2);
    art.line(x + 6, y - 13, x + 1, y - 7, ridge, 2);
    art.oval(x, y - 11, 3, 3, ridge);
    for (int dir : {-1, 1}) {
        for (int leg = 0; leg < 3; ++leg) {
            const int foot = x + dir * (10 + leg * 4);
            art.line(x + dir * 6, y + 8, foot, y + 15 + leg, coral, 2);
            art.line(foot, y + 15 + leg, foot + dir * 2, y + 20, coral, 2);
        }
    }
    art.oval(x, y + 5, 12, 8, coral);
    for (int dir : {-1, 1}) {
        const int eye = x + dir * 6;
        art.line(eye, y + 3, eye + dir * 2, y - 5, coral, 3);
        art.oval(eye + dir * 2, y - 5, 3, 3, prism::white);
        art.oval(eye + dir * 2 + side, y - 5, 1, 1, prism::panel);
        const float lift = (1.f + dir * side * std::cos(beat * 3.141593f)) * .5f;
        const int drum = x + dir * 19, hand = y + 5 - int(10 * lift);
        art.rect(drum - 9, 174, 18, 9, rgb(48, 132, 134));
        art.oval(drum, 183, 9, 3, bronze);
        art.oval(drum, 174, 10, 3, prism::ice);
        art.line(x + dir * 8, y + 8, drum, hand, coral, 3);
        art.oval(drum, hand, 4, 4, coral);
        art.line(drum, hand, drum + dir * 4, hand - 5, coral, 2);
        const int tip = 171 - int(32 * lift);
        art.line(drum, hand, drum + dir * 5, tip, bronze, 2);
        art.oval(drum + dir * 5, tip, 2, 2, prism::peach);
    }
}

// Right seat. A curled tail anchors the seahorse as its fins work the flute.
inline void recorderPlayer(Art& art, int bounce, int swing, int side) {
    const int x = 184 + swing / 3, y = 144 - bounce / 2;
    const auto body = rgb(235, 147, 67), belly = rgb(253, 210, 128);
    const auto fin = rgb(248, 106, 96), reed = rgb(97, 226, 185);
    art.tri(x - 8, y, x - 15, y - 16, x, y - 7, fin);
    art.tri(x - 2, y - 7, x - 4, y - 18, x + 5, y - 8, fin);
    art.tri(x - 10, y + 11, x - 21 - side, y + 9, x - 13, y + 25, fin);
    art.line(x - 5, y + 26, x - 13, y + 36, body, 6);
    art.line(x - 13, y + 36, x - 20, y + 32, body, 5);
    art.line(x - 20, y + 32, x - 18, y + 27, body, 4);
    art.oval(x - 6, y + 17, 10, 15, body);
    art.oval(x - 2, y + 18, 5, 9, belly);
    art.line(x - 5, y + 13, x + 1, y, body, 10);
    art.oval(x + 2, y, 9, 8, body);
    art.line(x + 6, y + 2, x + 17, y + 6, belly, 5);
    art.oval(x + 5, y - 3, 2, 2, prism::panel);
    const int pipe = x + 17;
    art.line(pipe, y + 6, pipe + 10, y + 34, reed, 4);
    for (int i = 0; i < 4; ++i) art.oval(pipe + 3 + i * 2, y + 13 + i * 5, 1, 1, prism::panel);
    for (int i = 0; i < 2; ++i) {
        const int lift = ((i == 0) == (side > 0)) ? bounce / 2 : 0;
        art.line(x + 2, y + 14 + i * 5, pipe + 3 + i * 4 - lift, y + 14 + i * 9 - lift, fin, 3);
    }
}

inline void dancers(Art& art, int pose) {
    const float beat = (pose & 255) / 256.f;
    const int bounce = int(std::sin(beat * 3.141593f) * 6);
    const int side = (pose & 256) ? 1 : -1;
    art.oval(120, 195, 109, 6, rgb(2, 14, 18));
    art.line(23, 195, 217, 195, rgb(111, 195, 171));
    singer(art, bounce, side * bounce);
    drummer(art, beat, side);
    recorderPlayer(art, bounce, side * bounce, side);
}
}
