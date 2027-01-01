// Reading the running client: the camera's and the local player's world positions. See client.cpp.
#pragma once

#include <cstdint>

bool ClientInWorld();   // the local player exists in the object manager
bool ClientCamera(float cam[3]);      // camera world position
bool ClientEyeLiquid(int& kind, float& up);   // liquid camera is in (15=none), height under surface (yd)
bool ClientInArea(int areaId);        // true if local player is in given AreaId or parent AreaId
bool ClientPlayer(float pos[3], bool* onShip = nullptr);   // local player world position (feet); on a ship
                                                          // or zeppelin, the camera's (see client.cpp)
bool ClientPlayerMounted(bool& mounted);   // whether the local player rides a mount
bool ClientHour(float& hour);         // the game's time of day, 0..24
int  ClientAreaId();                  // current AreaId (zone/sub-zone, 0x00B71EA8); -1 if unreadable
int  ClientWeatherSlots();            // CMapWeather effect slots (+0x28/+0x2C/+0x30): 0 clear, 1 rain, 2 snow, 3 sand, -1 unknown
int  ClientWeatherPulse();            // CMapWeather +0x20 pulse: 0..3, -1 idle, -2 no manager, -3 error
void ClientFrameEnd();                // at Present: the player's object is looked up again next frame
// A unit or player with its model (2026-10-04): UNIT_FIELD_DISPLAYID (0x83) and UNIT_FIELD_MOUNTDISPLAYID (0x85),
// both CreatureDisplayInfo.dbc rows; mount 0 on foot. stealthed: UNIT_FIELD_BYTES_1 (0x8A) byte 3 has
// UNIT_BYTE1_FLAGS_CREEP (0x02), which the server sets with a stealth aura. self: the local player. dead
// (2026-10-16): UNIT_FIELD_HEALTH (0x16) is 0, a corpse; or, for the local player, PLAYER_FLAGS (0xBE) has
// PLAYER_FLAGS_GHOST (0x10), a ghost after the release.
struct ClientUnit { float pos[3]; unsigned display, mount, bytes1; bool stealthed, self, dead; };
int  ClientUnitList(ClientUnit* out, int max);   // every unit and player with its display ids; the count
// Unit or player snapshot for semantic spell-light gathering (Phase 1).
struct ClientSpellUnit
{
    float    pos[3];
    uint32_t guidLo;
    uint32_t guidHi;
    uint32_t targetLo;
    uint32_t targetHi;
    uint32_t auras[48];
    int      auraCount;
    uint32_t display;
    uint32_t bytes1;
    uint32_t channelSpell;
    uint32_t castingSpell;
    uint32_t createdBySpell;
    uint32_t mainHandPermEnchant;
    uint32_t mainHandTempEnchant;
    uint32_t offHandPermEnchant;
    uint32_t offHandTempEnchant;
    bool     isPlayer;
    bool     stealthed;
    bool     self;
    bool     dead;
};
int  ClientSpellUnits(ClientSpellUnit* out, int max);

// DynamicObject (type == 6) snapshot for ground AoE spell-light gathering.
struct ClientDynamicObject
{
    float    pos[3];
    uint32_t spellId;
    float    radius;
};
int  ClientDynamicObjects(ClientDynamicObject* out, int max);
// Position-only snapshot for sprites, wakes and ripples. Render thread, valid until ClientFrameEnd.
struct UnitPositions { float pos[256][3]; int count; };
const UnitPositions& ClientUnits();
bool ClientMapName(char* out, int size);   // the current map's folder name ("Azeroth", "Kalimdor")

// A game object the server spawned (a torch, a lamppost, a brazier no map file places).
struct ClientObject
{
    float    pos[3];    // world position
    float    facing;    // radians about z, counter-clockwise from +x
    float    scale;
    unsigned display;   // GameObjectDisplayInfo.dbc row
};
int  ClientGameObjects(ClientObject* out, int max);   // every game object; the count
// The probe (2026-10-06): every transport game object (type 15, a ship or a zeppelin; 11, an elevator), its update
// fields, and each place in its own memory within 400 yards of at, to find where a ship under way is kept.
void ClientTransportsLog(const float at[3]);
