# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-2.0-or-later
"""Takes out the options that do nothing on the badge: network, debug data, display mode and size, OpenGL, drivers.

Upstream's lines stay in the file between #if 0 and #endif. What reads the controls of these options goes too: the
engine does not test for a missing control.
"""
OPTIONS = 'libs/s25main/desktops/dskOptions.cpp'
SETTINGS = 'libs/s25main/ingameWindows/iwSettings.cpp'


def cut(file, first, after):
    """Takes out everything from the text first up to the text after"""
    return [(file, first, '#if 0\n' + first), (file, after, '#endif\n' + after)]


EDITS = [
    # Common: port, IP version, proxy, UPnP, debug data
    *cut(OPTIONS, '    curPos.y += sectionSpacingCommon;\n    groupCommon->addText(ID_txtPort,',
         '    curPos.y += sectionSpacingCommon;\n    groupCommon->addText(ID_txtMapScrollMode,'),
    *cut(OPTIONS, '    curPos.y += sectionSpacingCommon;\n    groupCommon->addText(ID_txtDebugData,',
         '    addOnOffOption(*groupCommon, curPos, ID_grpGFInfo,'),
    # Graphics: only the frame rate stays
    *cut(OPTIONS, '    groupGraphics->addText(ID_txtDisplayMode,', '    groupGraphics->addText(ID_txtFramerate,'),
    *cut(OPTIONS, '    curPos.y += sectionSpacing;\n    addOnOffOption(*groupGraphics, curPos, ID_grpVBO,',
         '    curPos = optionRowsStartPosition;\n\n    addOnOffOption(*groupSound, curPos, ID_grpEffects,'),
    *cut(OPTIONS, '    loadVideoModes();\n\n', '    // Fill "Limit Framerate"\n'),
    # Sound: the driver
    *cut(OPTIONS, '    curPos.y += sectionSpacing;\n    groupSound->addText(ID_txtAudioDriver,',
         '    // Select "General"\n'),
    # The button "Back"
    *cut(OPTIONS, '            if(!validatePort(groupCommon->getCtrl<ctrlEdit>(ID_edtPort)->getText(),',
         '            SETTINGS.save();\n\n            // Is the selected backend'),
    *cut(OPTIONS, '            // Is the selected backend required',
         '            WINDOWMANAGER.switchTo(std::make_unique<dskMainMenu>());\n        }\n        break;\n'
         '        case ID_btAddons:'),
    (OPTIONS, '    Desktop::msgScreenResize(sr);\n    updateGuiScale();\n    updateWindowSizeComboBox();\n',
     '    Desktop::msgScreenResize(sr);\n'),
    # Ctrl and the wheel changed the GUI scale
    (OPTIONS, '    if(VIDEODRIVER.getModKeyState().ctrl)\n', '    if(false)\n', 2),

    # The window of F10 in a game
    (SETTINGS, 'Extent(370, 254)', 'Extent(370, 184)'),
    *cut(SETTINGS, '    addText(ID_txtDisplayMode,', '    addText(ID_txtMapScrollMode,'),
    (SETTINGS, '    updateWindowSizeComboBox();\n    updateResolutionGroups();\n}\n', '}\n'),
    (SETTINGS, '            auto& grpWindowSize = *getCtrl<ctrlGroup>(ID_grpWindowSize);\n', ''),
    *cut(SETTINGS, '            SETTINGS.video.displayMode = DisplayMode(getCtrl<',
         '            SETTINGS.interface.mapScrollMode =\n'),
    *cut(SETTINGS, '            SETTINGS.video.fullscreenSize = supportedResolutions_\n',
         '            closeBehavior_ = CloseBehavior::Regular;\n'),
    *cut(SETTINGS, '            const auto screenSize = SETTINGS.video.displayMode', '            SETTINGS.save();\n'),
    (SETTINGS, '    IngameWindow::msgScreenResize(sr);\n    updateWindowSizeComboBox();\n',
     '    IngameWindow::msgScreenResize(sr);\n'),
]
