// SPDX-License-Identifier: GPL-2.0-or-later
// Derive field offsets from the guest compiler without modifying the ELF.
#include <cstddef>
#include "main.cc"

__attribute__((used, section(".layout")))
static const unsigned layout[] = {
    offsetof(Game, gameStart) + offsetof(GameStart, selection),
    offsetof(Game, gameOption) + offsetof(GameOption, selection),
    offsetof(Game, controller) + offsetof(Controller, bindings),
    offsetof(Game, gamePlay),
    offsetof(GamePlay, framestamp),
    offsetof(GamePlay, finish_framestamp),
    offsetof(GamePlay, states),
    offsetof(GamePlay, cars) + offsetof(Car, x),
    offsetof(GamePlay, cars) + offsetof(Car, y),
    offsetof(GamePlay, cars) + offsetof(Car, vx),
    offsetof(GamePlay, cars) + offsetof(Car, vy),
    offsetof(GamePlay, cars) + offsetof(Car, has_2nd_car),
    offsetof(DisplayManager, man) + offsetof(VDMAManager, total_frame_count),
};
