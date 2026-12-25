// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Changed for the Tanmatsu port: draws into rd_screen, without OpenGL.

#include "OpenGLRenderer.h"
#include "DrawPoint.h"
#include "glArchivItem_Bitmap.h"

void OpenGLRenderer::draw3DBorder(const Rect& rect, bool elevated, glArchivItem_Bitmap& texture)
{
    const Extent rectSize = rect.getSize();
    if(rectSize.x < 4 || rectSize.y < 4)
        return;

    DrawPoint origin = rect.getOrigin();

    // Position of the horizontal and vertical image border
    DrawPoint horImgBorderPos(origin);
    DrawPoint vertImgBorderPos(origin);

    if(!elevated)
    {
        // For deepened effect the img border is at bottom and right
        // else it stays top and left
        horImgBorderPos += DrawPoint(0, rectSize.y - 2);
        vertImgBorderPos += DrawPoint(rectSize.x - 2, 0);
    }
    // Draw img borders
    texture.drawPart(Rect(horImgBorderPos, Extent(rectSize.x, 2)));
    texture.drawPart(Rect(vertImgBorderPos, Extent(2, rectSize.y)));

    // Draw black borders over the img borders
    if(rd_screen.px)
        rd_border3d(&rd_screen, rect.left, rect.top, rect.right, rect.bottom, elevated);
}

void OpenGLRenderer::draw3DContent(const Rect& rect, bool elevated, glArchivItem_Bitmap& texture, bool illuminated,
                                   unsigned color)
{
    DrawPoint contentOffset(0, 0);
    if(elevated)
    {
        // Move a bit to left upper for elevated version
        contentOffset = DrawPoint(2, 2);
    }
    texture.drawPart(rect, contentOffset, color, illuminated ? 2 : 1);
}

void OpenGLRenderer::drawRect(const Rect& rect, unsigned color)
{
    if(rd_screen.px)
        rd_fill(&rd_screen, rect.left, rect.top, rect.right, rect.bottom, color);
}

void OpenGLRenderer::drawLine(DrawPoint pt1, DrawPoint pt2, unsigned width, unsigned color)
{
    if(rd_screen.px)
        rd_line(&rd_screen, pt1.x, pt1.y, pt2.x, pt2.y, static_cast<int>(width), color);
}

bool OpenGLRenderer::initOpenGL(OpenGL_Loader_Proc)
{
    return true;
}
