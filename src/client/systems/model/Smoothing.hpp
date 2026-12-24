#pragma once

namespace perlin::entity {
    // The number of ticks an entity takes to reach a position the server sent; 0 puts it there at once.
    inline int smoothingTicks = 3;
}
