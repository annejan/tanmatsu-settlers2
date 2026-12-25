// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// See ../terr_dma.h. The PC's stand-in is as late as a DMA can be: it paints
// the picture pink and copies a line only when somebody waits for it. Code
// that draws without rd_need() shows as pink, or as a sprite that is gone.
#include "../terr_dma.h"
#include <algorithm>
#include <chrono>

namespace terr {
CopyMode copyMode = CopyMode::Overlap;
Stats stats;

namespace {
CopyJob job;
int done;
} // namespace

bool dmaStart(const CopyJob& j, uint32_t& dirtyRows)
{
    if(copyMode == CopyMode::Cpu)
        return false;
    job = j;
    done = 0;
    dirtyRows = 0;
    for(int y = 0; y < j.lines; ++y)
        std::fill_n(j.dst + y * j.stride, j.width, uint16_t(0xF81F));
    ++stats.dmaCopies;
    return true;
}

int dmaWait(int line)
{
    line = std::min((line + 31) & ~31, job.lines);
    if(line > done)
    {
        copyLines(job, done, line);
        done = line;
    }
    return done;
}

Stats takeStats()
{
    const Stats s = stats;
    stats = {};
    return s;
}

uint32_t nowUs()
{
    return uint32_t(
      std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
}
} // namespace terr
