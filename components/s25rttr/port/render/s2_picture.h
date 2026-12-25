// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// What IVideoDriver::getMapPointer() returns in this port: the picture that
// the next frame is drawn into. The engine's own use of that function (OpenGL
// function loading by name) is gone with OpenGL.
//
// The driver owns the struct and the pixels. VideoDriverWrapper reads the
// struct once after CreateScreen() and again after every SwapBuffers(), so a
// driver with two pictures only changes px (and stride) in SwapBuffers().
// The size is always getRenderSize(): 800x480. The pixels are RGB565 in the
// CPU's byte order; the picture of the frame before may still be in there,
// because every frame is painted completely.
#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct s2_picture {
    uint16_t* px;      // NULL: no picture yet, nothing is drawn
    int       stride;  // pixels (not bytes) from one line to the next
};

#ifdef __cplusplus
}
#endif
