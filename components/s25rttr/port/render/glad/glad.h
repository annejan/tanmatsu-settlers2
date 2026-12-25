// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// There is no OpenGL here. world/GameWorldView.cpp sets the visible rectangle
// and the origin of the map with these few functions; they set the clip and
// the origin of rd_screen. The zoom is always 1, so the projection matrix
// never changes and scaling does nothing.
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

typedef float        GLfloat;
typedef int          GLint;
typedef int          GLsizei;
typedef unsigned     GLuint;
typedef unsigned     GLenum;

enum { GL_MODELVIEW = 0x1700, GL_PROJECTION = 0x1701 };

// As in OpenGL, y counts from the bottom of the picture.
void glScissor(GLint x, GLint y, GLsizei width, GLsizei height);
void glMatrixMode(GLenum mode);
void glPushMatrix(void);
void glPopMatrix(void);
void glTranslatef(GLfloat x, GLfloat y, GLfloat z);
void glScalef(GLfloat x, GLfloat y, GLfloat z);

#ifdef __cplusplus
}
#endif
