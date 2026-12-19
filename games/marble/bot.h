#pragma once
#include "world.h"

/// Follows the waypoints of a level. Plays behind the title screen, and in the
/// tests it proves that every level can be finished.
class Bot {
public:
    PlayerInput think(World& world);

private:
    size_t next_ = 0;
    int falls_ = 0;
    bool boarding_ = false;
};
