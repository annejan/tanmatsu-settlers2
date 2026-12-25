// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
#include "glad/glad.h"
#include "rd2d.h"

static int  saved[8][2];
static int  depth;
static bool projection;

static int inside(int v, int size) {
    return v < 0 ? 0 : v > size ? size : v;
}

void glScissor(GLint x, GLint y, GLsizei width, GLsizei height) {
    if (!rd_screen.px) {
        return;
    }
    const int top = rd_screen.height - (y + height);
    rd_screen.cx0 = inside(x, rd_screen.width);
    rd_screen.cy0 = inside(top, rd_screen.height);
    rd_screen.cx1 = inside(x + width, rd_screen.width);
    rd_screen.cy1 = inside(top + height, rd_screen.height);
}

void glMatrixMode(GLenum mode) {
    projection = mode == GL_PROJECTION;
}

void glPushMatrix(void) {
    if (!projection && depth < 8) {
        saved[depth][0] = rd_screen.ox;
        saved[depth][1] = rd_screen.oy;
        ++depth;
    }
}

void glPopMatrix(void) {
    if (!projection && depth > 0) {
        --depth;
        rd_screen.ox = saved[depth][0];
        rd_screen.oy = saved[depth][1];
    }
}

void glTranslatef(GLfloat x, GLfloat y, GLfloat z) {
    (void)z;
    if (!projection) {
        rd_screen.ox += (int)x;
        rd_screen.oy += (int)y;
    }
}

void glScalef(GLfloat x, GLfloat y, GLfloat z) {
    (void)x;
    (void)y;
    (void)z;
}
