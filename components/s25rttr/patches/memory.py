# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-2.0-or-later
"""The engine in 28 MB: upstream needs 246 MB in the menu (docs/scout/memory.md). More of this part is in the overlay:
Savegame.cpp, gameTypes/{CompressedData.*,FoWNode.*,FoWNodes.h}, resources/NationArray.h."""

_BASE_H = "external/libsiedler2/include/libsiedler2/ArchivItem_BitmapBase.h"
_BASE = "external/libsiedler2/src/ArchivItem_BitmapBase.cpp"
_ITEM_H = "external/libsiedler2/include/libsiedler2/ArchivItem.h"
_ITEM = "external/libsiedler2/src/ArchivItem.cpp"
_SERIAL_H = "external/libutil/libs/common/include/s25util/Serializer.h"
_SERIAL = "external/libutil/libs/common/src/Serializer.cpp"
_LOADER_H = "libs/s25main/Loader.h"
_LOADER = "libs/s25main/Loader.cpp"
_CREDITS = "libs/s25main/desktops/dskCredits.cpp"
_WORLD_H = "libs/s25main/world/World.h"
_WORLD = "libs/s25main/world/World.cpp"
_VIEWER = "libs/s25main/world/GameWorldViewer.cpp"
_CLIENT = "libs/s25main/network/GameClient.cpp"


def _between(rel, start, end):
    """The text of an upstream file from start up to end (not included)."""
    import os
    here = os.path.dirname(os.path.abspath(__file__))
    with open(os.path.join(here, "..", "s25client", rel), encoding="utf-8") as f:
        text = f.read()
    a = text.index(start)
    return text[a:text.index(end, a)]


EDITS = [
    # One copy of each different palette. Each of the 8000 bitmaps had its own (800 bytes).
    (_BASE_H, "    const ArchivItem_Palette* getPalette() const { return palette_.get(); }\n",
     "    const ArchivItem_Palette* getPalette() const { return palette_; }\n"),
    (_BASE_H, "    std::unique_ptr<const ArchivItem_Palette> palette_; /// Die Palette.\n"
     "    TextureFormat format_;                              /// Das Texturformat.\n",
     "    /// The palette. All bitmaps with an equal palette share it, and it is never freed.\n"
     "    const ArchivItem_Palette* palette_;\n"
     "    TextureFormat format_; /// Das Texturformat.\n"),
    (_BASE, "    palette_ = nullptr;\n    if(item.palette_)\n        setPaletteCopy(*item.palette_);\n",
     "    palette_ = item.palette_;\n"),
    (_BASE, "    return getPixelClrIdx(x, y, palette_.get());\n", "    return getPixelClrIdx(x, y, palette_);\n"),
    (_BASE, "    palette_ = std::move(palette);\n",
     "    palette_ = palette ? sharePalette(*palette, &palette) : nullptr;\n"),
    (_BASE, "    if(palette_.get() == &palette)\n        return; // Optimization for setting self palette\n"
     "    setPalette(libsiedler2::clone(palette));\n",
     "    palette_ = sharePalette(palette, nullptr);\n"),
    (_BASE, "namespace libsiedler2 {\n",
     "namespace libsiedler2 {\n"
     "namespace {\n"
     "    /// Return the shared palette with the same colors. If there is none make it from owned (if given) or a copy\n"
     "    const ArchivItem_Palette* sharePalette(const ArchivItem_Palette& palette,\n"
     "                                           std::unique_ptr<ArchivItem_Palette>* owned)\n"
     "    {\n"
     "        static std::vector<std::unique_ptr<const ArchivItem_Palette>> palettes;\n"
     "        for(const auto& shared : palettes)\n"
     "        {\n"
     "            if(shared.get() == &palette || *shared == palette)\n"
     "                return shared.get();\n"
     "        }\n"
     "        palettes.push_back(owned ? std::move(*owned) : libsiedler2::clone(palette));\n"
     "        return palettes.back().get();\n"
     "    }\n"
     "} // namespace\n"),
    (_BASE, "    pxlData_.clear();\n", "    std::vector<uint8_t>().swap(pxlData_);\n"),
    # One copy of each different name: most are \"untitled\"
    (_ITEM_H, "    void setName(const std::string& name) { name_ = name; }\n", "    void setName(const std::string& name);\n"),
    (_ITEM_H, "    std::string getName() const { return name_; }\n", "    std::string getName() const { return *name_; }\n"),
    (_ITEM_H, "    std::string name_; /// Element name\n",
     "    const std::string* name_; /// Element name. All items with this name share it, and it is never freed\n"),
    (_ITEM, '#include "ArchivItem.h"\n', '#include "ArchivItem.h"\n#include <set>\n\n'
     "static const std::string* shareName(const std::string& name)\n"
     "{\n"
     "    static std::set<std::string> names;\n"
     "    return &*names.insert(name).first;\n"
     "}\n"),
    (_ITEM, "libsiedler2::ArchivItem::ArchivItem(BobType bobtype) : bobtype_(bobtype), name_(\"untitled\") {}\n",
     "libsiedler2::ArchivItem::ArchivItem(BobType bobtype) : bobtype_(bobtype)\n"
     "{\n"
     "    static const std::string* const untitled = shareName(\"untitled\");\n"
     "    name_ = untitled;\n"
     "}\n\n"
     "void libsiedler2::ArchivItem::setName(const std::string& name)\n"
     "{\n"
     "    name_ = shareName(name);\n"
     "}\n"),

    # Full-screen pictures are loaded when a desktop asks for them, and freed when the next desktop did not
    (_LOADER_H, "    /// Load general files required also outside of games\n",
     "    /// Free the pictures (load screens, backgrounds, logo) that nobody asked for since the last call\n"
     "    void freeUnusedPictures();\n\n"
     "    /// Load general files required also outside of games\n"),
    (_LOADER_H, "    /// Load all sounds\n",
     "    /// Load a file with a full-screen picture on its first use\n"
     "    void loadPicture(const ResourceId& file);\n"
     "    /// Free what the last game used and the next one does not\n"
     "    void freeGameFiles(const std::vector<ResourceId>& keep);\n\n"
     "    /// Load all sounds\n"),
    (_LOADER, "    ResolvedFile resolvedFile;\n};\n",
     "    ResolvedFile resolvedFile;\n"
     "    /// Loaded at the start for the whole time\n"
     "    bool isPermanent = false;\n"
     "    /// For pictures: used since the last call of freeUnusedPictures\n"
     "    bool isUsed = false;\n};\n\n"
     "static bool isPicture(const ResourceId& file)\n{\n"
     "    for(const ResourceId id : {ResourceId(\"menu\"), ResourceId(\"logo\"), ResourceId(\"setup013\"), ResourceId(\"setup015\")})\n"
     "    {\n        if(file == id)\n            return true;\n    }\n"
     "    return helpers::containsIf(LOAD_SCREENS, [&file](const std::string& name) { return file == ResourceId(name); });\n"
     "}\n"),
    (_LOADER, "glArchivItem_Bitmap* Loader::getImageN(const ResourceId& file, unsigned nr)\n{\n"
     "    return convertChecked<glArchivItem_Bitmap*>(files_[file].archive[nr]);\n}\n",
     "glArchivItem_Bitmap* Loader::getImageN(const ResourceId& file, unsigned nr)\n{\n"
     "    FileEntry& entry = files_[file];\n"
     "    if(entry.archive.empty())\n        loadPicture(file);\n"
     "    entry.isUsed = true;\n"
     "    return convertChecked<glArchivItem_Bitmap*>(entry.archive[nr]);\n}\n\n"
     "void Loader::loadPicture(const ResourceId& file)\n{\n"
     "    if(!isPicture(file))\n        return;\n"
     "    if(file == ResourceId(\"menu\") || file == ResourceId(\"logo\"))\n    {\n"
     "        loadResources({file});\n        return;\n    }\n"
     "    std::ostringstream name;\n    name << file;\n"
     "    const std::string filename = s25util::toUpper(name.str()) + \".LBM\";\n"
     "    bfs::path filePath = config_.expandPath(s25::folders::loadScreens) / filename;\n"
     "    if(!exists(filePath))\n"
     "        filePath = config_.expandPath(s25::folders::loadScreensMissions) / filename;\n"
     "    loadFiles({filePath.string()});\n}\n\n"
     "void Loader::freeUnusedPictures()\n{\n"
     "    for(auto it = files_.begin(); it != files_.end();)\n    {\n"
     "        if(!it->second.isUsed && isPicture(it->first))\n"
     "            it = files_.erase(it);\n"
     "        else\n        {\n"
     "            it->second.isUsed = false;\n"
     "            ++it;\n        }\n    }\n}\n\n"
     "void Loader::freeGameFiles(const std::vector<ResourceId>& keep)\n{\n"
     "    // These have pointers to the files of the nations. fillCaches replaces all the others\n"
     "    building_cache.clear();\n    flag_cache.clear();\n    bob_jobs_cache.clear();\n    fat_carrier_cache.clear();\n"
     "    boundary_stone_cache.clear();\n    fight_cache.clear();\n"
     "    nation_gfx = nationIcons_ = {};\n"
     "    map_gfx = nullptr;\n"
     "    for(auto it = files_.begin(); it != files_.end();)\n    {\n"
     "        if(it->second.isPermanent || isPicture(it->first) || helpers::contains(keep, it->first))\n"
     "            ++it;\n"
     "        else\n"
     "            it = files_.erase(it);\n    }\n}\n"),
    (_LOADER, "    std::vector<std::string> files = {res::resource,\n"
     "                                      res::io,                       // Menu graphics\n"
     "                                      res::setup013, res::setup015}; // Backgrounds for options and free play\n",
     "    const std::vector<std::string> files = {res::resource, res::io}; // Menu graphics\n"),
    (_LOADER, _between("libs/s25main/Loader.cpp", "    const std::array<bfs::path, 2> loadScreenFolders", "    if(!loadFiles(files))"), ""),
    (_LOADER, "    return loadResources({\"io_new\", \"client\", \"languages\", \"logo\", \"menu\", \"rttr\"});\n",
     "    if(!loadResources({\"io_new\", \"client\", \"languages\", \"rttr\"}))\n        return false;\n\n"
     "    for(auto& it : files_)\n        it.second.isPermanent = true;\n    return true;\n"),
    ("libs/s25main/WindowManager.cpp", "    curDesktop = std::move(nextdesktop);\n",
     "    curDesktop = std::move(nextdesktop);\n    LOADER.freeUnusedPictures();\n"),

    # A new game frees the nations and landscape of the last one before it loads its own
    (_LOADER, "    const libsiedler2::ArchivItem_Palette* pal5 = getPaletteN(\"pal5\");\n\n"
     "    if(!loadFiles(files) || !load(ResourceId(\"map_new\"), pal5))\n",
     "    const bfs::path mapGFXFile = config_.expandPath(mapGfxPath);\n"
     "    std::vector<ResourceId> filesToKeep = {\"map_new\", \"charburner\", \"charburner_bobs\", \"wine_bobs\", \"leather_bobs\",\n"
     "                                           ResourceId::make(mapGFXFile)};\n"
     "    for(const std::string& file : files)\n"
     "        filesToKeep.push_back(ResourceId::make(bfs::path(file)));\n"
     "    for(Nation nation : nations)\n    {\n"
     "        const auto resourceSource = getNationResourcesSource(nation, isWinterGFX, config_);\n"
     "        filesToKeep.push_back(ResourceId::make(resourceSource.buildingsFilePath));\n"
     "        filesToKeep.push_back(ResourceId::make(resourceSource.iconsFilePath));\n    }\n"
     "    freeGameFiles(filesToKeep);\n\n"
     "    const libsiedler2::ArchivItem_Palette* pal5 = getPaletteN(\"pal5\");\n\n"
     "    if(!loadFiles(files) || !load(ResourceId(\"map_new\"), pal5))\n"),
    (_LOADER, "    nation_gfx = nationIcons_ = {};\n    for(Nation nation : nations)\n", "    for(Nation nation : nations)\n"),
    (_LOADER, "    const bfs::path mapGFXFile = config_.expandPath(mapGfxPath);\n    if(!load(mapGFXFile, pal5))\n",
     "    if(!load(mapGFXFile, pal5))\n"),
    # The credits need the figures only, not a game
    (_CREDITS, _between("libs/s25main/desktops/dskCredits.cpp", "    WorldDescription worldDesc;", "    {\n        WINDOWMANAGER.show(std::make_unique<iwMsgbox>(_(\"Error\"), _(\"Failed to load game resources\")"),
     "    if(!LOADER.loadFiles({s25::resources::jobs, s25::resources::carrier}))\n"),
    (_CREDITS, '#include "dskMainMenu.h"\n', '#include "dskMainMenu.h"\n#include "files.h"\n'),
    (_CREDITS, '#include "lua/GameDataLoader.h"\n', ""),
    (_CREDITS, '#include "gameData/WorldDescription.h"\n', ""),

    # Sprites of the figures and buildings only for nations that play
    (_LOADER_H, '#include "resources/ResourceId.h"\n', '#include "resources/NationArray.h"\n#include "resources/ResourceId.h"\n'),
    (_LOADER_H, "    helpers::MultiEnumArray<BuildingSprites, Nation, BuildingType> building_cache;\n",
     "    NationArray<helpers::EnumArray<BuildingSprites, BuildingType>> building_cache;\n"),
    (_LOADER_H, "    helpers::MultiEnumArray<AnimationSprites, Nation, FlagType> flag_cache;\n",
     "    NationArray<helpers::EnumArray<AnimationSprites, FlagType>> flag_cache;\n"),
    (_LOADER_H, "    helpers::MultiEnumArray<AnimationSprites, Nation, Job, Direction> bob_jobs_cache;\n"
     "    helpers::MultiEnumArray<AnimationSprites, Nation, Direction> fat_carrier_cache;\n",
     "    NationArray<helpers::MultiEnumArray<AnimationSprites, Job, Direction>> bob_jobs_cache;\n"
     "    NationArray<helpers::EnumArray<AnimationSprites, Direction>> fat_carrier_cache;\n"),
    (_LOADER_H, "    helpers::EnumArray<glSmartBitmap, Nation> boundary_stone_cache;\n",
     "    NationArray<glSmartBitmap> boundary_stone_cache;\n"),
    (_LOADER_H, "    helpers::EnumArray<helpers::MultiArray<FightSprites, NUM_SOLDIER_RANKS, 2>, Nation> fight_cache;\n",
     "    NationArray<helpers::MultiArray<FightSprites, NUM_SOLDIER_RANKS, 2>> fight_cache;\n"),
    # On the heap (PSRAM), not in the internal RAM
    (_LOADER, "    static Loader loader{LOG, RTTRCONFIG};\n    return loader;\n",
     "    static Loader& loader = *new Loader(LOG, RTTRCONFIG);\n    return loader;\n"),

    # Fog of war for the players that take part, not for 8
    ("libs/s25main/gameTypes/MapNode.h", '#include "gameTypes/FoWNode.h"\n', '#include "gameTypes/FoWNodes.h"\n'),
    ("libs/s25main/gameTypes/MapNode.h", '#include "gameData/MaxPlayers.h"\n#include <array>\n', ""),
    ("libs/s25main/gameTypes/MapNode.h", "    std::array<FoWNode, MAX_PLAYERS> fow;\n", "    FoWNodes fow;\n"),
    (_WORLD_H, "    std::vector<MapNode> nodes;\n",
     "    std::vector<MapNode> nodes;\n"
     "    /// Pool for MapNode::fow\n"
     "    std::vector<FoWNode> fowNodes;\n"
     "    /// Players in the pool, one bit for each\n"
     "    uint8_t fowPlayers = 0xFF;\n"),
    (_WORLD_H, "    virtual void init(const MapExtent& mapSize, DescIdx<LandscapeDesc> lt);\n",
     "    virtual void init(const MapExtent& mapSize, DescIdx<LandscapeDesc> lt);\n"
     "    /// Set the players (one bit for each) who see the map. The default is all. To be called before init\n"
     "    void setFoWPlayers(uint8_t players) { fowPlayers = players; }\n"),
    (_WORLD, "    nodes.clear();\n    militarySquares.clear();\n",
     "    nodes.clear();\n    std::vector<FoWNode>().swap(fowNodes);\n    militarySquares.clear();\n"),
    (_WORLD, "        nodes.resize(prodOfComponents(getSize()));\n",
     "        nodes.resize(prodOfComponents(getSize()));\n"
     "        const unsigned numFoWNodes = FoWNodes::getNumNodes(fowPlayers);\n"
     "        fowNodes.resize(nodes.size() * numFoWNodes);\n"
     "        for(unsigned i = 0; i < nodes.size(); ++i)\n"
     "            nodes[i].fow = FoWNodes(fowNodes.data() + i * numFoWNodes, fowPlayers);\n"),
    ("libs/s25main/world/GameWorldBase.cpp", "    World::init(mapSize, lt);\n",
     "    uint8_t fowPlayers = 0;\n"
     "    for(unsigned i = 0; i < players.size(); ++i)\n    {\n"
     "        if(players[i].isUsed())\n            fowPlayers |= 1u << i;\n    }\n"
     "    setFoWPlayers(fowPlayers);\n"
     "    World::init(mapSize, lt);\n"),

    # What a player saw is only kept for points in the fog (gameTypes/FoWNode.h)
    (_WORLD, "        node.object.reset();\n", "        node.removeView();\n"),
    (_WORLD, "            fowNode.object.reset();\n", "            fowNode.removeView();\n"),
    (_WORLD, "    FoWNode& fow = getNodeInt(pt).fow[player];\n", "    FoWView& fow = getNodeInt(pt).fow[player].resetView();\n"),
    (_WORLD, "    return getNode(pt).fow[viewing_player].roads[rDir];\n",
     "    return getNode(pt).fow[viewing_player].getView().roads[rDir];\n"),
    ("libs/s25main/world/GameWorld.cpp", "getNode(tt).fow[player].owner;", "getNode(tt).fow[player].getView().owner;", 2),
    ("libs/s25main/IngameMinimap.cpp", "            const FoWNode& node = gwv.getYoungestFOWNode(pt);\n",
     "            const FoWView& node = gwv.getYoungestFOWNode(pt);\n"),
    ("libs/s25main/world/GameWorldViewer.h", "struct FoWNode;\n", "struct FoWView;\n"),
    ("libs/s25main/world/GameWorldViewer.h", "    const FoWNode& getYoungestFOWNode(MapPoint pos) const;\n",
     "    const FoWView& getYoungestFOWNode(MapPoint pos) const;\n"),
    (_VIEWER, "const FoWNode& GameWorldViewer::getYoungestFOWNode(const MapPoint pos) const\n",
     "const FoWView& GameWorldViewer::getYoungestFOWNode(const MapPoint pos) const\n"),
    (_VIEWER, "    const FoWNode* bestNode = &node.fow[playerId_];\n",
     "    const FoWView* bestNode = &node.fow[playerId_].getView();\n"),
    (_VIEWER, "            const FoWNode* curNode = &node.fow[i];\n            if(curNode->visibility == Visibility::FogOfWar)\n",
     "            const FoWView* curNode = &node.fow[i].getView();\n"
     "            if(node.fow[i].visibility == Visibility::FogOfWar)\n"),

    # Savegames: one buffer of the right size. Doubling it needs the old and the new one together
    (_SERIAL_H, "    /// Get remaining bytes to read\n",
     "    /// Make room for this number of bytes\n    void reserve(unsigned numBytes);\n    /// Get remaining bytes to read\n"),
    (_SERIAL, "void Serializer::ensureSize(const unsigned numBytes)\n",
     "void Serializer::reserve(const unsigned numBytes)\n{\n"
     "    if(!storage_)\n        throw std::logic_error(\"Cannot write to deserializer\");\n"
     "    if(storage_->size() < numBytes)\n    {\n"
     "        storage_->resize(numBytes, boost::container::default_init);\n"
     "        data_ = storage_->data();\n    }\n}\n\n"
     "void Serializer::ensureSize(const unsigned numBytes)\n"),
    (_SERIAL, "        size_t newSize = 8u;\n        while(newSize < numBytes)\n            newSize *= 2u;\n"
     "        storage_->resize(newSize, boost::container::default_init);\n        data_ = storage_->data();\n",
     "        const auto size = static_cast<unsigned>(storage_->size());\n"
     "        reserve(std::max({numBytes, size + size / (size < 65536 ? 1 : 4), 8u}));\n"),
    (_SERIAL, '#include "BinaryFile.h"\n', '#include "BinaryFile.h"\n#include <algorithm>\n'),
    ("libs/s25main/SerializedGameData.cpp", "    const GameWorldBase& gw = game.world_;\n    writeEm = &gw.getEvMgr();\n",
     "    const GameWorldBase& gw = game.world_;\n    writeEm = &gw.getEvMgr();\n\n"
     "    // Measured: 53 to 68 bytes for each point of the map after 30000 to 40000 game frames\n"
     "    reserve(prodOfComponents(gw.getSize()) * 64u + 65536u);\n"),

    # The longest stop of the game: say in the log what it was spent on
    (_CLIENT, "        save.sgd.makeSnapshot(*game);\n",
     "        const auto snapshotStart = std::chrono::steady_clock::now();\n        save.sgd.makeSnapshot(*game);\n"
     "        LOG.write(\"Savegame: %1% bytes collected in %2% ms\\n\") % save.sgd.getLength()\n"
     "          % std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - snapshotStart).count();\n"),

    # FAT refuses these characters, and the title of campaign mission 4 has a colon
    (_CLIENT, '            filename = mapinfo.title + " (" + _("Auto-Save") + ").sav";\n',
     '            filename = mapinfo.title + " (" + _("Auto-Save") + ").sav";\n'
     '        for(char& c : filename)\n        {\n'
     '            if(static_cast<unsigned char>(c) < 0x20 || std::string("<>:\\"/\\\\|?*").find(c) != std::string::npos)\n'
     "                c = '_';\n        }\n"),
    # The copy is for a client that has only the server's name of the map. A savegame has its place already.
    # copy_file() moves 0.3 MB a second on the badge.
    (_CLIENT, "    if(src_path != dstPath)\n    {\n        boost::system::error_code ignoredEc;\n"
     "        constexpr auto overwriteExisting =\n#if BOOST_VERSION >= 107400\n"
     "          boost::filesystem::copy_options::overwrite_existing;\n#else\n"
     "          boost::filesystem::copy_option::overwrite_if_exists;\n#endif\n"
     "        copy_file(src_path, dstPath, overwriteExisting, ignoredEc);\n    }\n",
     "    if(src_path == dstPath)\n        return;\n    size_t size = 0;\n"
     "    const auto data = s2ReadFile(src_path.string().c_str(), size);\n"
     "    if(!data || !s2WriteFile(dstPath.string().c_str(), data.get(), size))\n"
     "        LOG.write(\"Could not copy %1%\\n\") % src_path;\n"),
    (_CLIENT, "    copyFileIfPathDifferent(map.map_path, playedMapPath);\n",
     "    if(map.map_type != MapType::Savegame)\n        copyFileIfPathDifferent(map.map_path, playedMapPath);\n"),
    (_CLIENT, '#include "GameClient.h"\n', '#include "GameClient.h"\n#include "read_file.h"\n'),

    # What is only needed until the game runs
    (_CLIENT, "    mapinfo.mapData.clear();\n}\n",
     "    mapinfo.mapData.clear();\n    mapinfo.luaData.clear();\n"
     "    // From now on it only tells that the game comes from a savegame\n"
     "    if(mapinfo.savegame)\n        mapinfo.savegame = std::make_unique<Savegame>();\n}\n"),
    ("libs/s25main/network/GameServer.cpp", "    loadStartTime = SteadyClock::now();\n\n    return true;\n",
     "    loadStartTime = SteadyClock::now();\n\n"
     "    // Nobody can join any more\n"
     "    mapinfo.mapData.clear();\n    mapinfo.luaData.clear();\n    return true;\n"),
]
