// TrueMorph: makes race morphs (VanillaHelpers SetUnitDisplayID with a racial display) look like real
// characters of that race. The 1.12 client builds a player's model from a component-data block: race, sex
// and the customization choices (skin, face, hair style, hair color, facial hair) read from the player's
// own fields. After a race morph those choices still belong to the real race, so they point at textures
// and hair geosets the new race doesn't have (white skin, no hair, no head on goblins).
//
// TrueMorph hooks CCharacterComponent's init (0x476B90) while a player's model is being built
// (CGUnit_C at 0x5FB200) and:
//   - applies per-character choices set from Lua (SetUnitCustomization), then
//   - maps any choice the race doesn't have onto one it does, from CharSections / CharHairGeosets /
//     CharacterFacialHairStyles.dbc read through the client's own MPQ files.
// Real characters are untouched: their choices are already valid.
//
// Offsets are for the 1.12.1 (5875) client used by Turtle-based servers; several come from VanillaHelpers
// (https://github.com/isfir/VanillaHelpers, LGPL-3.0). This file is LGPL-3.0 as well.

#include <windows.h>
#include <cstdint>
#include <cstring>
#include <map>
#include <set>
#include <unordered_map>
#include <vector>

#include "MinHook.h"

namespace Off {
enum : uintptr_t {
    UNIT_BUILD_COMPONENT = 0x5FB200,   // void __thiscall CGUnit_C::BuildCharacterComponent()
    COMPONENT_INIT = 0x476B90,         // void __thiscall CCharacterComponent::Init(ComponentData *)
    LOAD_SCRIPT_FUNCTIONS = 0x490250,
    REGISTER_LUA_FUNCTION = 0x704120,
    GET_GUID_FROM_NAME = 0x515970,
    OBJECT_PTR = 0x468460,
    UPDATE_DISPLAY_INFO = 0x60ABE0,
    SFILE_OPEN = 0x6477A0,
    SFILE_READ = 0x648460,
    SFILE_CLOSE = 0x648730,
    LUA_PUSH_NIL = 0x6F37F0,
    LUA_IS_NUMBER = 0x6F34D0,
    LUA_TO_NUMBER = 0x6F3620,
    LUA_PUSH_NUMBER = 0x6F3810,
    LUA_IS_STRING = 0x6F3510,
    LUA_TO_STRING = 0x6F3690,
    LUA_ERROR = 0x6F4940,
};
} // namespace Off

// CGUnit_C / CGPlayer_C layout bits (see VanillaHelpers Game.h and the disassembly at 0x5FB3BB)
static const uint32_t UNIT_DATA = 0x8;          // CGUnitData* (descriptor fields)
static const uint32_t UNIT_GUID = 0x30;
static const uint32_t UNIT_COMPONENT = 0xD30;   // CCharacterComponent*
static const uint32_t DATA_TYPEMASK = 0x8;      // OBJECT_FIELD_TYPE
static const uint32_t DATA_DISPLAYID = 0x20C;   // UNIT_FIELD_DISPLAYID * 4
static const uint32_t COMPONENT_DATA = 0x18;    // the component's copy of ComponentData
static const uint32_t TYPEMASK_PLAYER = 0x10;

#pragma pack(push, 1)
struct ComponentData {
    uint32_t race;
    uint32_t sex;
    uint32_t hairColor;
    uint32_t skin;
    uint32_t unk10;
    uint32_t face;
    uint32_t facialHair;
    uint32_t hairStyle;
    uint8_t rest[0x16C - 0x20];
};
#pragma pack(pop)
static_assert(sizeof(ComponentData) == 0x16C, "ComponentData size");

using Fastcall0_t = void(__fastcall *)();
using RegisterFunction_t = void(__fastcall *)(const char *name, uintptr_t func);
using GetGUIDFromName_t = uint64_t(__fastcall *)(const char *unitName);
using ObjectPtr_t = void *(__fastcall *)(uint32_t typeMask, const char *debug, uint64_t guid, int code);
using UpdateDisplayInfo_t = void(__thiscall *)(void *unit);
using SFileOpen_t = int(__stdcall *)(const char *name, void **file);
using SFileRead_t = int(__stdcall *)(void *file, void *buf, uint32_t n, uint32_t *read, void *, void *);
using SFileClose_t = int(__stdcall *)(void *file);
using LuaPushNil_t = void(__fastcall *)(void *L);
using LuaIsNumber_t = int(__fastcall *)(void *L, int i);
using LuaToNumber_t = double(__fastcall *)(void *L, int i);
using LuaPushNumber_t = void(__fastcall *)(void *L, double v);
using LuaIsString_t = int(__fastcall *)(void *L, int i);
using LuaToString_t = const char *(__fastcall *)(void *L, int i);
using LuaError_t = void(__cdecl *)(void *L, const char *msg);

#define FN(type, addr) reinterpret_cast<type>(Off::addr)
static const auto RegisterFunction = FN(RegisterFunction_t, REGISTER_LUA_FUNCTION);
static const auto GetGUIDFromName = FN(GetGUIDFromName_t, GET_GUID_FROM_NAME);
static const auto ObjectPtr = FN(ObjectPtr_t, OBJECT_PTR);
static const auto UpdateDisplayInfo = FN(UpdateDisplayInfo_t, UPDATE_DISPLAY_INFO);
static const auto SFileOpen = FN(SFileOpen_t, SFILE_OPEN);
static const auto SFileRead = FN(SFileRead_t, SFILE_READ);
static const auto SFileClose = FN(SFileClose_t, SFILE_CLOSE);
static const auto LuaPushNil = FN(LuaPushNil_t, LUA_PUSH_NIL);
static const auto LuaIsNumber = FN(LuaIsNumber_t, LUA_IS_NUMBER);
static const auto LuaToNumber = FN(LuaToNumber_t, LUA_TO_NUMBER);
static const auto LuaPushNumber = FN(LuaPushNumber_t, LUA_PUSH_NUMBER);
static const auto LuaIsString = FN(LuaIsString_t, LUA_IS_STRING);
static const auto LuaToString = FN(LuaToString_t, LUA_TO_STRING);
static const auto LuaError = FN(LuaError_t, LUA_ERROR);

template <typename T> static T At(void *base, uint32_t off) {
    return *reinterpret_cast<T *>(reinterpret_cast<uint8_t *>(base) + off);
}
template <typename T> static T *Ptr(void *base, uint32_t off) {
    return reinterpret_cast<T *>(reinterpret_cast<uint8_t *>(base) + off);
}

// ---- customization tables ----------------------------------------------------------------------------

struct RaceSex {
    std::set<uint32_t> skins;                          // CharSections type 0, variation 0: colors
    std::map<uint32_t, std::set<uint32_t>> faces;      // skin -> CharSections type 1 variations
    std::set<uint32_t> hairStyles;                     // CharHairGeosets variations
    std::map<uint32_t, std::set<uint32_t>> hairColors; // style -> CharSections type 3 colors
    std::set<uint32_t> anyHairColors;
    std::set<uint32_t> facialHair;                     // CharacterFacialHairStyles variations
};

static std::map<uint32_t, RaceSex> g_tables; // key race * 2 + sex
static bool g_tablesTried = false;
static bool g_enabled = true;

struct Dbc {
    uint32_t count = 0, fields = 0, recSize = 0;
    std::vector<uint8_t> data;
    uint32_t Get(uint32_t rec, uint32_t field) const {
        return *reinterpret_cast<const uint32_t *>(&data[20 + rec * recSize + field * 4]);
    }
};

static bool ReadDbc(const char *name, Dbc &out) {
    void *file = nullptr;
    if (!SFileOpen(name, &file) || !file)
        return false;
    uint32_t header[5] = {};
    bool ok = SFileRead(file, header, sizeof(header), nullptr, nullptr, nullptr) != 0 &&
              header[0] == 0x43424457; // 'WDBC'
    if (ok) {
        out.count = header[1];
        out.fields = header[2];
        out.recSize = header[3];
        const uint32_t body = out.count * out.recSize + header[4];
        out.data.resize(20 + body);
        memcpy(out.data.data(), header, 20);
        ok = SFileRead(file, out.data.data() + 20, body, nullptr, nullptr, nullptr) != 0;
    }
    SFileClose(file);
    return ok;
}

static void LoadTables() {
    if (g_tablesTried)
        return;
    g_tablesTried = true;
    Dbc sections, hair, facial;
    if (ReadDbc("DBFilesClient\\CharSections.dbc", sections)) {
        // id, race, sex, type, variation, color, tex1, tex2, tex3, flags
        for (uint32_t i = 0; i < sections.count; i++) {
            RaceSex &t = g_tables[sections.Get(i, 1) * 2 + sections.Get(i, 2)];
            const uint32_t type = sections.Get(i, 3), var = sections.Get(i, 4), color = sections.Get(i, 5);
            if (type == 0 && var == 0)
                t.skins.insert(color);
            else if (type == 1)
                t.faces[color].insert(var);
            else if (type == 3) {
                t.hairColors[var].insert(color);
                t.anyHairColors.insert(color);
            }
        }
    }
    if (ReadDbc("DBFilesClient\\CharHairGeosets.dbc", hair)) {
        // id, race, sex, variation, geoset, showScalp
        for (uint32_t i = 0; i < hair.count; i++)
            g_tables[hair.Get(i, 1) * 2 + hair.Get(i, 2)].hairStyles.insert(hair.Get(i, 3));
    }
    if (ReadDbc("DBFilesClient\\CharacterFacialHairStyles.dbc", facial)) {
        // race, sex, variation, geosets...
        for (uint32_t i = 0; i < facial.count; i++)
            g_tables[facial.Get(i, 0) * 2 + facial.Get(i, 1)].facialHair.insert(facial.Get(i, 2));
    }
}

// a valid value: the value itself when the race has it, else one picked by it (stable for the character)
static uint32_t Fit(uint32_t value, const std::set<uint32_t> &valid) {
    if (valid.empty() || valid.count(value))
        return value;
    auto it = valid.begin();
    std::advance(it, value % valid.size());
    return *it;
}

// ---- per-character choices ---------------------------------------------------------------------------

struct Custom {
    int skin = -1, face = -1, hairStyle = -1, hairColor = -1, facialHair = -1; // -1 = keep
};
static std::unordered_map<uint64_t, Custom> g_custom;
static uint64_t g_buildingGuid = 0; // the player whose model is being built, 0 otherwise
static uint32_t g_fixCount = 0;

static void FixComponentData(ComponentData &cd, uint64_t guid) {
    const auto itCustom = g_custom.find(guid);
    if (itCustom != g_custom.end()) {
        const Custom &c = itCustom->second;
        if (c.skin >= 0) cd.skin = c.skin;
        if (c.face >= 0) cd.face = c.face;
        if (c.hairStyle >= 0) cd.hairStyle = c.hairStyle;
        if (c.hairColor >= 0) cd.hairColor = c.hairColor;
        if (c.facialHair >= 0) cd.facialHair = c.facialHair;
    }
    if (!g_enabled)
        return;
    LoadTables();
    const auto itTable = g_tables.find(cd.race * 2 + cd.sex);
    if (itTable == g_tables.end())
        return;
    const RaceSex &t = itTable->second;
    const ComponentData before = cd;
    cd.skin = Fit(cd.skin, t.skins);
    const auto itFaces = t.faces.find(cd.skin);
    if (itFaces != t.faces.end())
        cd.face = Fit(cd.face, itFaces->second);
    cd.hairStyle = Fit(cd.hairStyle, t.hairStyles);
    const auto itColors = t.hairColors.find(cd.hairStyle);
    cd.hairColor = Fit(cd.hairColor, itColors != t.hairColors.end() ? itColors->second : t.anyHairColors);
    cd.facialHair = Fit(cd.facialHair, t.facialHair);
    if (memcmp(&before, &cd, 0x20) != 0)
        g_fixCount++;
}

// ---- hooks ---------------------------------------------------------------------------------------------

using BuildComponent_t = void(__fastcall *)(void *unit, void *edx);
using ComponentInit_t = void(__fastcall *)(void *component, void *edx, ComponentData *data);
static BuildComponent_t BuildComponent_o = nullptr;
static ComponentInit_t ComponentInit_o = nullptr;
static Fastcall0_t LoadScriptFunctions_o = nullptr;

static void __fastcall BuildComponent_h(void *unit, void *edx) {
    const uint64_t saved = g_buildingGuid;
    void *data = At<void *>(unit, UNIT_DATA);
    g_buildingGuid = (data && (At<uint32_t>(data, DATA_TYPEMASK) & TYPEMASK_PLAYER))
                         ? At<uint64_t>(unit, UNIT_GUID)
                         : 0;
    BuildComponent_o(unit, edx);
    g_buildingGuid = saved;
}

static void __fastcall ComponentInit_h(void *component, void *edx, ComponentData *data) {
    if (g_buildingGuid == 0 || data == nullptr)
        return ComponentInit_o(component, edx, data);
    ComponentData copy = *data;
    FixComponentData(copy, g_buildingGuid);
    ComponentInit_o(component, edx, &copy);
}

// ---- Lua -----------------------------------------------------------------------------------------------

static void *UnitFromLua(void *L, int index) {
    if (!LuaIsString(L, index))
        return nullptr;
    const uint64_t guid = GetGUIDFromName(LuaToString(L, index));
    if (!guid)
        return nullptr;
    return ObjectPtr(TYPEMASK_PLAYER, nullptr, guid, 0);
}

// Rebuilds a unit's model: UpdateDisplayInfo skips an unchanged display, so swap it once (as VanillaHelpers
// does).
static void ReloadModel(void *unit) {
    uint32_t *display = Ptr<uint32_t>(At<void *>(unit, UNIT_DATA), DATA_DISPLAYID);
    const uint32_t original = *display;
    *display = 15435;
    UpdateDisplayInfo(unit);
    *display = original;
    UpdateDisplayInfo(unit);
}

static int OptInt(void *L, int index) {
    return LuaIsNumber(L, index) ? static_cast<int>(LuaToNumber(L, index)) : -1;
}

// SetUnitCustomization(unit [, skin, face, hairStyle, hairColor, facialHair]): nil keeps the character's own
// (fitted to the race); no numbers at all clears the choices.
static int __fastcall Script_SetUnitCustomization(void *L) {
    void *unit = UnitFromLua(L, 1);
    if (!unit) {
        LuaError(L, "Usage: SetUnitCustomization(unit [, skin, face, hairStyle, hairColor, facialHair]) - unit not found");
        return 0;
    }
    const uint64_t guid = At<uint64_t>(unit, UNIT_GUID);
    Custom c;
    c.skin = OptInt(L, 2);
    c.face = OptInt(L, 3);
    c.hairStyle = OptInt(L, 4);
    c.hairColor = OptInt(L, 5);
    c.facialHair = OptInt(L, 6);
    if (c.skin < 0 && c.face < 0 && c.hairStyle < 0 && c.hairColor < 0 && c.facialHair < 0)
        g_custom.erase(guid);
    else
        g_custom[guid] = c;
    ReloadModel(unit);
    return 0;
}

// race, sex, skin, face, hairStyle, hairColor, facialHair = GetUnitCustomization(unit): what the model shows
static int __fastcall Script_GetUnitCustomization(void *L) {
    void *unit = UnitFromLua(L, 1);
    void *component = unit ? At<void *>(unit, UNIT_COMPONENT) : nullptr;
    if (!component) {
        LuaPushNil(L);
        return 1;
    }
    const ComponentData *cd = Ptr<ComponentData>(component, COMPONENT_DATA);
    const uint32_t values[] = {cd->race, cd->sex, cd->skin, cd->face, cd->hairStyle, cd->hairColor, cd->facialHair};
    for (uint32_t v : values)
        LuaPushNumber(L, v);
    return 7;
}

// skins, faces, hairStyles, hairColors, facialHairs = GetCustomizationCounts(race, sex): how many of each the
// race has (faces for skin 0, hair colors for style 0)
static int __fastcall Script_GetCustomizationCounts(void *L) {
    if (!LuaIsNumber(L, 1) || !LuaIsNumber(L, 2)) {
        LuaError(L, "Usage: GetCustomizationCounts(race, sex) - sex 0 male, 1 female");
        return 0;
    }
    LoadTables();
    const auto it = g_tables.find(static_cast<uint32_t>(LuaToNumber(L, 1)) * 2 +
                                  static_cast<uint32_t>(LuaToNumber(L, 2)));
    if (it == g_tables.end()) {
        LuaPushNil(L);
        return 1;
    }
    const RaceSex &t = it->second;
    const auto f = t.faces.find(0);
    const auto h = t.hairColors.find(0);
    LuaPushNumber(L, double(t.skins.size()));
    LuaPushNumber(L, double(f != t.faces.end() ? f->second.size() : 0));
    LuaPushNumber(L, double(t.hairStyles.size()));
    LuaPushNumber(L, double(h != t.hairColors.end() ? h->second.size() : t.anyHairColors.size()));
    LuaPushNumber(L, double(t.facialHair.size()));
    return 5;
}

// TrueMorphStatus([enabled]): turns the race fitting on or off; returns enabled, fixes made, tables loaded
static int __fastcall Script_TrueMorphStatus(void *L) {
    if (LuaIsNumber(L, 1))
        g_enabled = LuaToNumber(L, 1) != 0;
    LuaPushNumber(L, g_enabled ? 1 : 0);
    LuaPushNumber(L, double(g_fixCount));
    LuaPushNumber(L, double(g_tables.size()));
    return 3;
}

static void __fastcall LoadScriptFunctions_h() {
    LoadScriptFunctions_o();
    RegisterFunction("SetUnitCustomization", reinterpret_cast<uintptr_t>(&Script_SetUnitCustomization));
    RegisterFunction("GetUnitCustomization", reinterpret_cast<uintptr_t>(&Script_GetUnitCustomization));
    RegisterFunction("GetCustomizationCounts", reinterpret_cast<uintptr_t>(&Script_GetCustomizationCounts));
    RegisterFunction("TrueMorphStatus", reinterpret_cast<uintptr_t>(&Script_TrueMorphStatus));
}

// ---- entry ---------------------------------------------------------------------------------------------

template <typename T> static bool Hook(uintptr_t target, void *detour, T &original) {
    return MH_CreateHook(reinterpret_cast<void *>(target), detour, reinterpret_cast<void **>(&original)) ==
               MH_OK &&
           MH_EnableHook(reinterpret_cast<void *>(target)) == MH_OK;
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(module);
        if (MH_Initialize() != MH_OK)
            return FALSE;
        if (!Hook(Off::UNIT_BUILD_COMPONENT, reinterpret_cast<void *>(&BuildComponent_h), BuildComponent_o) ||
            !Hook(Off::COMPONENT_INIT, reinterpret_cast<void *>(&ComponentInit_h), ComponentInit_o) ||
            !Hook(Off::LOAD_SCRIPT_FUNCTIONS, reinterpret_cast<void *>(&LoadScriptFunctions_h),
                  LoadScriptFunctions_o))
            return FALSE;
    } else if (reason == DLL_PROCESS_DETACH) {
        MH_Uninitialize();
    }
    return TRUE;
}
