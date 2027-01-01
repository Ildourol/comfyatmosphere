// The climate and the colour of each zone (2026-12-26). Zones that are not here are mild and keep the game's colours.
// id, warmth 0..1, humidity 0..1, fog x, haze x, day's tint, night's tint (808080 changes nothing), saturation x.
// The tints of 10, 12, 40 and 44 follow Benilla's grading table (chairmanpow/benilla-octo, MIT or Apache-2.0).
    { 1, 0.10f, 0.50f, 1.00f, 1.00f, 0x7C8088, 0x7A8088, 0.95f },     // Dun Morogh
    { 3, 0.85f, 0.12f, 0.70f, 1.30f, 0x8A827A, 0x82807E, 1.00f },     // Badlands
    { 4, 0.90f, 0.15f, 0.80f, 1.30f, 0x8C7E78, 0x847E7E, 1.00f },     // Blasted Lands
    { 8, 0.70f, 0.95f, 1.50f, 1.10f, 0x7E847A, 0x7C8280, 0.92f },     // Swamp of Sorrows
    { 10, 0.40f, 0.75f, 1.35f, 1.10f, 0x7E8082, 0x787C87, 0.80f },    // Duskwood
    { 11, 0.45f, 0.92f, 1.50f, 1.10f, 0x7C8280, 0x7A8084, 0.92f },    // Wetlands
    { 12, 0.55f, 0.55f, 1.00f, 1.00f, 0x84867D, 0x7E8084, 1.03f },    // Elwynn Forest
    { 14, 0.90f, 0.15f, 0.70f, 1.20f, 0x8A8279, 0x82807E, 1.00f },    // Durotar
    { 15, 0.70f, 0.95f, 1.50f, 1.10f, 0x7E847C, 0x7C8282, 0.90f },    // Dustwallow Marsh
    { 16, 0.50f, 0.60f, 1.00f, 1.00f, 0x88827C, 0x808084, 1.03f },    // Azshara
    { 17, 0.88f, 0.15f, 0.65f, 1.20f, 0x88847A, 0x82807E, 1.00f },    // The Barrens
    { 28, 0.40f, 0.60f, 1.30f, 1.10f, 0x86827A, 0x7E807E, 0.86f },    // Western Plaguelands
    { 33, 0.90f, 0.90f, 1.15f, 1.05f, 0x7E877C, 0x7C8282, 1.06f },    // Stranglethorn Vale
    { 35, 0.90f, 0.80f, 1.05f, 1.05f, 0x86857C, 0x7E8082, 1.04f },    // Booty Bay
    { 36, 0.15f, 0.50f, 1.00f, 1.00f, 0x7D8086, 0x7A8088, 0.95f },    // Alterac Mountains
    { 38, 0.45f, 0.50f, 1.00f, 1.00f, 0x82847E, 0x7E8084, 1.00f },    // Loch Modan
    { 40, 0.65f, 0.40f, 0.90f, 1.05f, 0x878278, 0x7E8082, 1.00f },    // Westfall
    { 41, 0.40f, 0.40f, 1.20f, 1.10f, 0x7E8080, 0x7A7E84, 0.80f },    // Deadwind Pass
    { 44, 0.60f, 0.45f, 0.95f, 1.05f, 0x887E7A, 0x827E80, 1.00f },    // Redridge Mountains
    { 45, 0.45f, 0.60f, 1.05f, 1.00f, 0x82847C, 0x7E8084, 0.97f },    // Arathi Highlands
    { 46, 0.95f, 0.10f, 0.90f, 1.50f, 0x8E7E74, 0x887C78, 1.00f },    // Burning Steppes
    { 47, 0.45f, 0.65f, 1.05f, 1.00f, 0x80847E, 0x7E8084, 1.00f },    // The Hinterlands
    { 51, 0.98f, 0.08f, 0.90f, 1.50f, 0x8C7E76, 0x867C7A, 0.95f },    // Searing Gorge
    { 85, 0.35f, 0.75f, 1.35f, 1.10f, 0x7E827C, 0x7A7F84, 0.85f },    // Tirisfal Glades
    { 130, 0.35f, 0.75f, 1.30f, 1.10f, 0x7C8084, 0x7A7F86, 0.86f },   // Silverpine Forest
    { 139, 0.45f, 0.50f, 1.30f, 1.20f, 0x88827A, 0x82807C, 0.85f },   // Eastern Plaguelands
    { 141, 0.50f, 0.70f, 1.10f, 1.00f, 0x82808A, 0x7E7E8A, 1.05f },   // Teldrassil
    { 148, 0.35f, 0.85f, 1.35f, 1.10f, 0x7C8086, 0x7A7F88, 0.90f },   // Darkshore
    { 215, 0.60f, 0.40f, 0.85f, 1.00f, 0x86867C, 0x7E8082, 1.03f },   // Mulgore
    { 267, 0.45f, 0.60f, 1.05f, 1.00f, 0x82847E, 0x7E8084, 1.00f },   // Hillsbrad Foothills
    { 331, 0.45f, 0.80f, 1.20f, 1.00f, 0x7F8385, 0x7C7E88, 1.00f },   // Ashenvale
    { 357, 0.65f, 0.85f, 1.15f, 1.00f, 0x7E857E, 0x7C8084, 1.03f },   // Feralas
    { 361, 0.45f, 0.70f, 1.25f, 1.10f, 0x7F867A, 0x7C847C, 0.90f },   // Felwood
    { 400, 0.90f, 0.12f, 0.70f, 1.20f, 0x8A8278, 0x827E7E, 1.00f },   // Thousand Needles
    { 405, 0.75f, 0.15f, 0.80f, 1.20f, 0x86827C, 0x808080, 0.85f },   // Desolace
    { 406, 0.55f, 0.40f, 0.90f, 1.00f, 0x84847E, 0x7E8082, 1.00f },   // Stonetalon Mountains
    { 440, 0.98f, 0.06f, 0.55f, 1.30f, 0x8A8478, 0x7E8084, 1.00f },   // Tanaris
    { 490, 0.90f, 0.92f, 1.25f, 1.05f, 0x80867C, 0x7E8280, 1.05f },   // Un'Goro Crater
    { 493, 0.40f, 0.70f, 1.10f, 1.00f, 0x7E808A, 0x7A7E8C, 1.03f },   // Moonglade
    { 618, 0.05f, 0.45f, 1.05f, 1.00f, 0x7A808A, 0x787F8A, 0.93f },   // Winterspring
    { 1377, 0.95f, 0.10f, 0.80f, 1.50f, 0x8A8276, 0x82807C, 0.95f },  // Silithus
    { 1519, 0.55f, 0.50f, 0.90f, 1.00f, 0x83827F, 0x7E8084, 1.00f },  // Stormwind City
    { 1537, 0.50f, 0.30f, 0.90f, 1.00f, 0x84817C, 0x84817C, 1.00f },  // Ironforge
    { 1637, 0.90f, 0.15f, 0.75f, 1.15f, 0x8A827A, 0x827F7E, 1.00f },  // Orgrimmar
    { 1638, 0.60f, 0.35f, 0.85f, 1.00f, 0x86857D, 0x7E8082, 1.00f },  // Thunder Bluff
    { 1657, 0.50f, 0.70f, 1.05f, 1.00f, 0x81808A, 0x7D7E8A, 1.04f },  // Darnassus
    { 2040, 0.50f, 0.50f, 0.60f, 0.60f, 0x808080, 0x808080, 1.00f },  // Alah'Thalas, the owner's
    { 1497, 0.40f, 0.60f, 1.00f, 1.00f, 0x7D847D, 0x7D847D, 0.95f },  // Undercity
    { 2597, 0.10f, 0.50f, 1.05f, 1.00f, 0x7C8088, 0x7A8088, 0.95f },  // Alterac Valley
    { 3277, 0.50f, 0.60f, 1.05f, 1.00f, 0x81847F, 0x7D8086, 1.00f },  // Warsong Gulch
