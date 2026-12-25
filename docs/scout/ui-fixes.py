import os,sys
# ui-fixes.py <folder for the changed files> <s25client/libs/s25main>
B,S=(a.rstrip('/')+'/' for a in sys.argv[1:3])
P=[ # file, find, replace, exact count
('ingameWindows/iwAddons.cpp','Extent(700, 530)','Extent(700, 480)',1),
('ingameWindows/iwAIDebug.cpp','Extent(280, 515)','Extent(280, 480)',1),
('ingameWindows/iwMapGenerator.cpp','Extent(270, 520)','Extent(270, 472)',1),
('ingameWindows/iwMapGenerator.cpp','curPos.y += 30;','curPos.y += 26;',12),
('ingameWindows/iwOptionsWindow.cpp','Extent(300, 525)','Extent(300, 476)',1),
('ingameWindows/iwOptionsWindow.cpp','textSpacing = 17','textSpacing = 14',1),
('ingameWindows/iwOptionsWindow.cpp','curPos.y += 3 + imageButtonSize.y / 2;','curPos.y += 3;',2),
('ingameWindows/iwBuildings.cpp','Extent(185, 480)','Extent(270, 480)',1),
('ingameWindows/iwBuildings.cpp','Extent(4, helpers::divCeil(bts.size(), 4) + 1)','Extent(6, helpers::divCeil(bts.size(), 6) + 1)',1),
('ingameWindows/iwBuildings.cpp','bts.size() / 4 + (bts.size() % 4 > 0 ? 1 : 0)','bts.size() / 6 + (bts.size() % 6 > 0 ? 1 : 0)',1),
('ingameWindows/iwBuildings.cpp','helpers::divCeil(bts.size(), 4)','helpers::divCeil(bts.size(), 6)',1),
('ingameWindows/iwBuildings.cpp','x < 4;','x < 6;',2),
('ingameWindows/iwBuildings.cpp','y * 4 + x','y * 6 + x',7),
('ingameWindows/iwBuildingProductivities.cpp','distance_y = 35','distance_y = 28',1),
('ingameWindows/iwDiplomacy.cpp','CELL_HEIGHT = 60','CELL_HEIGHT = 46',1),
('ingameWindows/iwDiplomacy.cpp','SPACE_HEIGHT = 10','SPACE_HEIGHT = 3',1),
('ingameWindows/iwDiplomacy.cpp','Extent btSize(40, 40)','Extent btSize(40, 32)',1),
('ingameWindows/iwDiplomacy.cpp','btSize.y + 4)','btSize.y + 1)',2),
('desktops/dskMainMenu.cpp','addImage(ID_logo, DrawPoint(20, 20)','addImage(ID_logo, DrawPoint(20, 0)',1),
('desktops/dskSinglePlayer.cpp','addImage(11, DrawPoint(20, 20)','addImage(11, DrawPoint(20, 0)',1),
('desktops/dskMultiPlayer.cpp','addImage(11, DrawPoint(20, 20)','addImage(11, DrawPoint(20, 0)',1),
('desktops/dskDirectIP.cpp','addImage(ID_imgLogo, DrawPoint(20, 20)','addImage(ID_imgLogo, DrawPoint(20, 0)',1),
]
t={}
for f,a,b,n in P:
    s=t.setdefault(f,open(S+f).read())
    c=s.count(a)
    if c!=n: print('COUNT',f,repr(a),c,'expected',n)
    t[f]=s.replace(a,b)
for f,s in t.items():
    os.makedirs(os.path.dirname(B+f),exist_ok=True); open(B+f,'w').write(s)
f='controls/ctrlComboBox.cpp'; s=open(S+f).read()
a='''    // list field
    list->setVisible(show);'''
assert s.count(a)==1
s=s.replace(a,'''    if(show)
    {
        // Open upwards when the list would leave the screen
        const int below = getDrawPos().y + static_cast<int>(getSize().y + list->getSize().y);
        const bool up = below > static_cast<int>(VIDEODRIVER.getRenderSize().y);
        list->setPos(DrawPoint(0, up ? -static_cast<int>(list->getSize().y) : static_cast<int>(getSize().y)));
    }
'''+a)
s=s.replace('#include "ctrlComboBox.h"','#include "ctrlComboBox.h"\n#include "drivers/VideoDriverWrapper.h"',1)
os.makedirs(B+'controls',exist_ok=True); open(B+f,'w').write(s)
s=open(B+f).read(); a='    myRect.bottom = list->getDrawRect().bottom;'
assert s.count(a)==1
s=s.replace(a,'    myRect.top = std::min(myRect.top, list->getDrawRect().top);\n    myRect.bottom = std::max(myRect.bottom, list->getDrawRect().bottom);')
s=s.replace('#include "Loader.h"','#include "Loader.h"\n#include <algorithm>',1)
open(B+f,'w').write(s)
f='ingameWindows/iwMissionStatement.cpp'; s=open(S+f).read()
for a,b in [('Extent(640, 480)','Extent(760, 480)'),
 ('text->resize(text->getContentSize());','text->resize(elMin(text->getContentSize(), Extent(maxTextWidth, getIwSize().y - textSpace - buttonSpace - buttonSize.y - 2)));')]:
    assert s.count(a)==1,a; s=s.replace(a,b)
open(B+f,'w').write(s)
