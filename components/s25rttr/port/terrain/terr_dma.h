// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The copy of the cached terrain into the picture, without the CPU: 768 KB a
// frame, from PSRAM to PSRAM. badge/terr_dma.cpp does it with the GDMA,
// pc/terr_dma.cpp is a stand-in for tests.
//
// The lines become ready from the top down. The caller may use the lines that
// dmaWait() returned, and nothing else of the picture. The source must stay
// as it is until the last line.
#pragma once

#include <cstdint>

namespace terr {
// Lines [0, lines) of dst, `width` pixels each, from the ring picture of TileCache
struct CopyJob
{
    uint16_t* dst;
    int stride, width, lines;
    const uint16_t* src; // the whole ring picture
    int sx, sy;          // where line 0 starts in it
};
// The same with the CPU: lines [y0, y1)
void copyLines(const CopyJob& job, int y0, int y1);

// Starts the copy. dirtyRows: bit n is set when the CPU wrote to row n of the
// cache's blocks since the last start; cleared here. False: nothing was done,
// use copyLines().
bool dmaStart(const CopyJob& job, uint32_t& dirtyRows);
// Waits until at least the lines [0, line) are there, and returns how many
// are. Never fails: when the DMA stops or takes too long, the CPU copies the
// rest, and dmaStart() returns false from then on.
int dmaWait(int line);

enum class CopyMode : uint8_t
{
    Cpu,    // memcpy, as before
    Wait,   // DMA, and the drawing waits for all of it
    Overlap // DMA, and the drawing waits only for the lines it needs
};
// To compare them on the badge. Overlap also needs rd_finish(), see rd2d.h.
extern CopyMode copyMode;

// Sums since the last takeStats(), for the heartbeat
struct Stats
{
    uint32_t frames;    // times the main view was drawn
    uint32_t dmaCopies; // of these, with the DMA
    uint32_t dmaUs;     // from the start of a copy to its last line
    uint32_t waitUs;    // the game task waited for lines
    uint32_t cpuUs;     // copies with the CPU
    uint32_t refreshUs; // drew blocks of the cache again
    uint32_t blocks;    // how many
};
extern Stats stats; // written by the game task and the DMA's interrupt
Stats takeStats();
uint32_t nowUs();
} // namespace terr
