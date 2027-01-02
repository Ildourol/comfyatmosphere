-- Adds the comfyatmosphere controls to the options window, on a page of their own: Video -> Atmosphere. The
-- clouds' controls are on it too (2026-10-11, the owner); from 2026-10-10 they had a Clouds page under it.
--
-- This client's options panel is data-driven, as the ComfyGrass addon describes: GameOptions is a global
-- table, and OptionsFrame.lua builds each page from it (both in patch-9.mpq). An entry with `options` is
-- a page in the list on the left, and one without is a heading (Video, Sound, Interface). So each page is
-- one entry, put after Shaders, and each control is one table entry with a cvar. The list shows 18 rows
-- and the client uses 15, so the page fits without scrolling the list. Until 2026-09-29 the controls
-- were added to the Shaders page.
--
-- The panel calls SetCVar while a slider moves, and comfyatmos.dll reads the CVars a few times a second, so
-- a change shows in the world at once. Cancel puts the old values back the same way.
--
-- comfyatmos.dll registers the CVars, with the values in comfyatmos.ini as their defaults. So the page's
-- Defaults button puts the ini values back.
--
-- Without the DLL the CVars do not exist, and GetCVar raises an error for a CVar that does not exist.
-- The panel calls GetCVar for every entry on a page, so an entry for a missing CVar would break the
-- whole page. The controls are added only when the DLL has registered its CVars, and each one
-- only if its own CVar exists: an older DLL has fewer of them than this addon.
--
-- Without the DLL the addon says nothing. A launcher that turns the mod off removes its dlls.txt line
-- and leaves this folder, so a message here would repeat at every login.
--
-- The client saves the values to Config.wtf itself, and only the ones moved away from their default
-- (measured: a thickness of 85 was written, fog at its default 1 was not). So a setting nobody moved
-- still follows comfyatmos.ini, and the addon keeps no copy of its own.

COMFYATMOSPHERE_CATEGORY       = "Atmosphere";
COMFYATMOSPHERE_MASTER         = "Atmosphere Effects";
COMFYATMOSPHERE_VOLUME         = "Volumetric Light";
COMFYATMOSPHERE_VOLUME_STRENGTH = "Volumetric Light Strength";
COMFYATMOSPHERE_TYNDALL        = "Tyndall Shafts";
COMFYATMOSPHERE_NIGHT_KEEP_SPELLS = "Spell Brightness at Night";
COMFYATMOSPHERE_WATER_SPLIT    = "Split Sea / Lake Colours";
COMFYATMOSPHERE_WATER_SEA_R    = "Sea Colour Red";
COMFYATMOSPHERE_WATER_SEA_G    = "Sea Colour Green";
COMFYATMOSPHERE_WATER_SEA_B    = "Sea Colour Blue";
COMFYATMOSPHERE_WATER_LAKE_R   = "Lake Colour Red";
COMFYATMOSPHERE_WATER_LAKE_G   = "Lake Colour Green";
COMFYATMOSPHERE_WATER_LAKE_B   = "Lake Colour Blue";
COMFYATMOSPHERE_VOLUME_QUALITY = "Volumetric Light Quality";
COMFYATMOSPHERE_VOLUME_STEPS   = "Volumetric Light Steps";
COMFYATMOSPHERE_VOLUME_DOWNSCALE = "Light Resolution Scale";
COMFYATMOSPHERE_VOLUME_BLUR    = "Volumetric Blur";
COMFYATMOSPHERE_VOLUME_OCCLUSION = "Sun Occlusion Fade";
COMFYATMOSPHERE_VOLUME_SMOOTH  = "Light Smoothing";
COMFYATMOSPHERE_VOLUME_LEAF_SHADE = "Canopy Light Shafts";
COMFYATMOSPHERE_VOLUME_DENSITY = "Light Density";
COMFYATMOSPHERE_VOLUME_DISTANCE = "Light Distance";
COMFYATMOSPHERE_VOLUME_DIRECTION = "Light Toward the Sun";
COMFYATMOSPHERE_LAMPS          = "Lamps";
COMFYATMOSPHERE_LAMP_GLOW      = "Lamp Glow";
COMFYATMOSPHERE_LAMP_DISTANCE  = "Lamp Distance";
COMFYATMOSPHERE_LAMP_MAX_LIGHTS = "Max Screen Lights";
COMFYATMOSPHERE_LAMP_MAX_DIST  = "Lamp Draw Distance";
COMFYATMOSPHERE_LANTERN_LIGHT  = "Lantern Light";
COMFYATMOSPHERE_TORCH_LIGHT    = "Torch Light";
COMFYATMOSPHERE_BRAZIER_LIGHT  = "Brazier Light";
COMFYATMOSPHERE_CAMPFIRE_LIGHT = "Campfire Light";
COMFYATMOSPHERE_CARRIED_LIGHT  = "Carried Torch Light";
COMFYATMOSPHERE_TERRAIN_LIGHTS = "Game Terrain Lights";
COMFYATMOSPHERE_INDOOR_LAMPS   = "Indoor Lamps";
COMFYATMOSPHERE_LAMPS_DAY      = "Lamps by Day";
COMFYATMOSPHERE_SPELLS         = "Spell Effects";
COMFYATMOSPHERE_SPELL_QUALITY  = "Spell Light Quality";
COMFYATMOSPHERE_SPELL_INTENSITY = "Intensity";
COMFYATMOSPHERE_SPELL_RADIUS   = "Radius Scale";
COMFYATMOSPHERE_SPELL_MAX_LIGHTS = "Max Active Lights";
COMFYATMOSPHERE_SPELL_CASTING  = "Casts & Channels";
COMFYATMOSPHERE_SPELL_PROJECTILES = "Projectiles & Impacts";
COMFYATMOSPHERE_SPELL_TOTEMS   = "Totems";
COMFYATMOSPHERE_SPELL_AURAS    = "Active Auras";
COMFYATMOSPHERE_SPELL_INCLUDE_BUFFS = "Include All Buffs";
COMFYATMOSPHERE_SPELL_AIR_GLOW = "Air Glow";
COMFYATMOSPHERE_SPELL_SURFACE  = "Surface Illumination";
COMFYATMOSPHERE_SPELL_WEAPON_ENCHANTS = "Weapon Enchants";
COMFYATMOSPHERE_SPELL_GROUND_AOE = "Ground AoE Effects";
COMFYATMOSPHERE_SUN_SHADOWS    = "Sun Shadows";
COMFYATMOSPHERE_SUN_SHADOW_STRENGTH = "Sun Shadow Strength";
COMFYATMOSPHERE_SHADOWS_NIGHT  = "Night Shadows";
COMFYATMOSPHERE_SHADOWS_UNIT_STRENGTH = "Character Shadow Strength";
COMFYATMOSPHERE_GAME_TERRAIN_SHADOWS = "Game Terrain Shadows";
COMFYATMOSPHERE_SHADOWS_BODY   = "Character Backside Shadow";
COMFYATMOSPHERE_SHADOW_ON_WATER = "Shadow on Water";
COMFYATMOSPHERE_SUN_GLIDE      = "Sun Smoothing";
COMFYATMOSPHERE_SHADOWS_WORLD  = "All World Shadows";
COMFYATMOSPHERE_SHADOWS_TERRAIN   = "Terrain Shadows";
COMFYATMOSPHERE_SHADOWS_BUILDINGS = "Building Shadows";
COMFYATMOSPHERE_SHADOWS_TREES     = "Tree Shadows";
COMFYATMOSPHERE_SHADOWS_DOODADS   = "Doodad Shadows";
COMFYATMOSPHERE_SHADOWS_UNITS  = "Player / Creature Shadows";
COMFYATMOSPHERE_SHADOW_LOCK    = "Lock Shadow Angle";
COMFYATMOSPHERE_SHADOW_TILT    = "Shadow Angle";
COMFYATMOSPHERE_SHADOW_RISE_FROM = "Low Sun From";
COMFYATMOSPHERE_SHADOW_HIGHEST = "Highest Sun";
COMFYATMOSPHERE_SUNLIGHT       = "Sunlight";
COMFYATMOSPHERE_TREE_SHADE     = "Tree Shadow Strength";
COMFYATMOSPHERE_FOLIAGE_SIZE   = "Foliage Shade Size";
COMFYATMOSPHERE_FOLIAGE_EDGE   = "Foliage Shade Edge";
COMFYATMOSPHERE_FOLIAGE_SELF   = "Foliage Self Shade";
COMFYATMOSPHERE_FOLIAGE_UNITS  = "Creature Shadow on Foliage";
COMFYATMOSPHERE_WATER          = "Water Effects";
COMFYATMOSPHERE_WATER_SUNSET   = "Sunset Water";
COMFYATMOSPHERE_WATER_ZONE_SATURATION = "Water Saturation";
COMFYATMOSPHERE_WATER_CLARITY  = "Water Clarity";
COMFYATMOSPHERE_WATER_BRIGHT   = "Water Brightness";
COMFYATMOSPHERE_WATER_REFLECT  = "Sky Reflection";
COMFYATMOSPHERE_WATER_OBJECTS  = "Water Reflections";
COMFYATMOSPHERE_WATER_OBJECTS_REACH = "Reflection Distance";
COMFYATMOSPHERE_WATER_BEND     = "Underwater Distortion";
COMFYATMOSPHERE_WATER_COVER    = "Underwater Cover";
COMFYATMOSPHERE_WATER_WAKE     = "Wake";
COMFYATMOSPHERE_WATER_RIPPLE_DEPTH = "Standing Ripple Depth";
COMFYATMOSPHERE_WATER_RIPPLE_MOVING = "Moving Ripple Depth";
COMFYATMOSPHERE_WATER_RIPPLE_SPREAD = "Standing Ripple Spread";
COMFYATMOSPHERE_WATER_RIPPLE_SPREAD_MOVING = "Moving Ripple Spread";
COMFYATMOSPHERE_WATER_JUMP_RIPPLE = "Jump Ripple";
COMFYATMOSPHERE_GAME_GLOW = "Game Glow";
COMFYATMOSPHERE_WATER_FOAM     = "Foam";
COMFYATMOSPHERE_WATER_FOAM_DRAWN = "Drawn Foam";
COMFYATMOSPHERE_WATER_FOAM_SIZE = "Foam Size";
COMFYATMOSPHERE_WATER_FOAM_REACH = "Drawn Foam Reach";
COMFYATMOSPHERE_WATER_FOAM_EDGE = "Foam Breakup";
COMFYATMOSPHERE_WATER_WAKE_FOAM = "Wake Foam";
COMFYATMOSPHERE_WATER_SHIP_WAKE = "Ship Wake";
COMFYATMOSPHERE_WATER_SHIP_FORWARD = "Ship Wake Forward";
COMFYATMOSPHERE_WATER_SHIP_DEPTH = "Ship Wake Depth";
COMFYATMOSPHERE_WATER_OBJECT_FOAM = "Object Foam";
COMFYATMOSPHERE_WATER_LAKE_SWASH = "Lake Swash";
COMFYATMOSPHERE_WATER_LAKE_FOAM = "Lake Foam";
COMFYATMOSPHERE_WATER_LAKE_WAVES = "Lake Waves";
COMFYATMOSPHERE_WATER_RAIN = "Rain on Water";
COMFYATMOSPHERE_LIGHTHOUSES = "Lighthouses";
COMFYATMOSPHERE_LIGHTHOUSE_BEAM = "Lighthouse Beam";
COMFYATMOSPHERE_LH_BEACON = "Lighthouse Beacon";
COMFYATMOSPHERE_LH_LENGTH = "Beam Length";
COMFYATMOSPHERE_LH_DISTANCE = "Lighthouse Distance";
COMFYATMOSPHERE_LH_WIDTH = "Beam Width";
COMFYATMOSPHERE_LH_SPREAD = "Beam Spread";
COMFYATMOSPHERE_LH_SPEED = "Beam Speed";
COMFYATMOSPHERE_LH_TWO = "Two Beams";
COMFYATMOSPHERE_LH_GLINT = "Lighthouse Glint";
COMFYATMOSPHERE_LH_FACE = "Wave Face Strength";
COMFYATMOSPHERE_LH_TILT = "Wave Face Tilt";
COMFYATMOSPHERE_LH_SOFT = "Wave Face Softness";
COMFYATMOSPHERE_LH_WEDGE = "Beam Width on Water";
COMFYATMOSPHERE_HEADLIGHTS = "Headlights";
COMFYATMOSPHERE_HEADLIGHT_STRENGTH = "Headlight Strength";
COMFYATMOSPHERE_HEADLIGHT_AIR = "Headlight Beam";
COMFYATMOSPHERE_HEADLIGHT_LENGTH = "Headlight Length";
COMFYATMOSPHERE_HEADLIGHT_ANGLE = "Headlight Angle";
COMFYATMOSPHERE_WATER_OBJECT_FOAM_WIDTH = "Object Foam Width";
COMFYATMOSPHERE_WATER_OPEN_FOAM = "Open Water Foam";
COMFYATMOSPHERE_WATER_OPEN_FOAM_AMOUNT = "Open Water Foam Amount";
COMFYATMOSPHERE_WATER_SWASH    = "Swash";
COMFYATMOSPHERE_WATER_SWASH_HEIGHT = "Swash Height";
COMFYATMOSPHERE_WATER_SWASH_LENGTH = "Swash Length";
COMFYATMOSPHERE_WATER_SWASH_SPEED  = "Swash Speed";
COMFYATMOSPHERE_WATER_WET_SAND = "Wet Sand";
COMFYATMOSPHERE_WATER_WET_SAND_DISTANCE = "Wet Sand Distance";
COMFYATMOSPHERE_WATER_GLINT    = "Sun Glint";
COMFYATMOSPHERE_WATER_MOON_GLINT = "Moon Glint";
COMFYATMOSPHERE_WATER_GLINT_SIZE = "Glint Size";
COMFYATMOSPHERE_WATER_EDGE     = "Edge Line";
COMFYATMOSPHERE_WATER_EDGE_WIDTH = "Edge Line Width";
COMFYATMOSPHERE_WAVE_HEIGHT    = "Wave Height";
COMFYATMOSPHERE_WAVE_SIZE      = "Wave Size";
COMFYATMOSPHERE_SHADE_TINT     = "Shade Colour";
COMFYATMOSPHERE_SUN_TINT       = "Sunlight Warmth";
COMFYATMOSPHERE_SHADOW_RESOLUTION = "Shadow Resolution";
COMFYATMOSPHERE_SHADOW_SOFTNESS = "Shadow Softness";
COMFYATMOSPHERE_SHADOW_EVERY   = "Shadow Redraw";
COMFYATMOSPHERE_SHADOW_NEAR    = "Near Shadow Distance";
COMFYATMOSPHERE_AO_ENABLED     = "Ambient Occlusion (SSAO)";
COMFYATMOSPHERE_AO_STRENGTH    = "AO Strength";
COMFYATMOSPHERE_AO_RADIUS      = "AO Radius";
COMFYATMOSPHERE_AO_BIAS        = "AO Bias";
COMFYATMOSPHERE_AO_DISTANCE    = "AO Distance";
COMFYATMOSPHERE_AO_QUALITY     = "AO Quality";
COMFYATMOSPHERE_SHADOW_RANGE   = "Far Shadow Distance";
COMFYATMOSPHERE_SHADOW_MID_RANGE = "Mid Shadow Distance";
COMFYATMOSPHERE_SHADOW_MIN_TRIANGLES = "Shadow Model Culling";
COMFYATMOSPHERE_SHADOW_FAR_EVERY = "Far Shadow Redraw";
COMFYATMOSPHERE_SHADOW_MID_EVERY = "Mid Shadow Redraw";
COMFYATMOSPHERE_SHADOW_TERRAIN_LEAVES = "Terrain Soft Shade";
COMFYATMOSPHERE_SHADOW_HORIZON_DEPTH = "Horizon Shadow Distance";
COMFYATMOSPHERE_RAYS           = "Sun Rays";
COMFYATMOSPHERE_RAYS_STRENGTH  = "Sun Rays Strength";
COMFYATMOSPHERE_RAYS_SOFTEN    = "Sun Rays Softness";
COMFYATMOSPHERE_RAYS_SMOOTH    = "Sun Rays Smoothing";
COMFYATMOSPHERE_RAYS_PASSES    = "Sun Rays Blur Passes";
COMFYATMOSPHERE_DEBUG_VIEW     = "Debug View";
COMFYATMOSPHERE_NIGHT_STRENGTH = "Night Strength";
COMFYATMOSPHERE_NIGHT_DARKNESS_ON = "Darker Nights";
COMFYATMOSPHERE_NIGHT_DARKNESS = "Night Darkness";
COMFYATMOSPHERE_NIGHT_SKY      = "Sky Darkness";
COMFYATMOSPHERE_RAIN_DARKNESS  = "Rain Darkness";
COMFYATMOSPHERE_NIGHT_WEATHER  = "Weather Darkness Sync";
COMFYATMOSPHERE_NIGHT_INDOORS  = "Darken Indoors";
COMFYATMOSPHERE_NIGHT_DUSK     = "Dusk Hour";
COMFYATMOSPHERE_NIGHT_DAWN     = "Dawn Hour";
COMFYATMOSPHERE_NIGHT_FADE     = "Transition Fade (min)";
COMFYATMOSPHERE_MOONLIGHT      = "Moonlight Colour";
COMFYATMOSPHERE_COLOR          = "Color Effects";
COMFYATMOSPHERE_DAY_SATURATION = "Day Saturation";
COMFYATMOSPHERE_NIGHT_SATURATION = "Night Saturation";
COMFYATMOSPHERE_AA             = "Post-Process AA";
COMFYATMOSPHERE_AA_QUALITY     = "AA Quality";
COMFYATMOSPHERE_SHARPEN        = "Sharpening";
COMFYATMOSPHERE_MSAA           = "MSAA";
COMFYATMOSPHERE_ANISO          = "Anisotropic";
COMFYATMOSPHERE_TRILINEAR      = "Trilinear";
COMFYATMOSPHERE_SPECULAR       = "Specular";
COMFYATMOSPHERE_FFX_GLOW       = "Full-Screen Glow";
COMFYATMOSPHERE_FAR_CLIP       = "View Distance";
COMFYATMOSPHERE_WEATHER_DENSITY = "Weather Density";
COMFYATMOSPHERE_APPLY_VIDEO    = "Apply Video";
COMFYATMOSPHERE_CLOUDS         = "Clouds";
COMFYATMOSPHERE_CLOUD_COVER    = "Cloud Cover";
COMFYATMOSPHERE_CLOUD_SHAPES_ON = "Cloud Shapes";
COMFYATMOSPHERE_CLOUD_SHAPES   = "Cloud Shape Amount";
COMFYATMOSPHERE_CLOUD_SOFTNESS = "Cloud Softness";
COMFYATMOSPHERE_CLOUD_BILLOWS  = "Cloud Shape Billows";
COMFYATMOSPHERE_CLOUD_CLEARING = "Cloud Shape Cutout";
COMFYATMOSPHERE_CLOUD_CUTOUT_WIDTH = "Cloud Shape Cutout Width";
COMFYATMOSPHERE_CLOUD_SHAPE_SIZE = "Cloud Shape Size";
COMFYATMOSPHERE_CLOUD_RESHAPE  = "Cloud Reshaping";
COMFYATMOSPHERE_CLOUD_PUFFINESS = "Cloud Puffiness";
COMFYATMOSPHERE_CLOUD_SPEED    = "Cloud Speed";
COMFYATMOSPHERE_CLOUD_TRANSITION = "Cloud Transition Time";
COMFYATMOSPHERE_CLOUD_SCALE    = "Cloud Scale";
COMFYATMOSPHERE_CLOUD_LAYER_SOFTNESS = "Cloud Layer Softness";
COMFYATMOSPHERE_CLOUD_STYLE    = "Cloud Style";
COMFYATMOSPHERE_CLOUD_DOME     = "Cloud Dome Curvature";
COMFYATMOSPHERE_CLOUD_CEL      = "BotW 3-Tone Cel Shading";
COMFYATMOSPHERE_CLOUD_BAND_SOFT = "Cel Band Softness";
COMFYATMOSPHERE_CLOUD_RENDERSCALE = "Cloud Render Scale";
COMFYATMOSPHERE_CLOUD_ZONE_PRESETS = "Zone Cloud Presets";
COMFYATMOSPHERE_CLOUD_DAY_TRANS = "Clear Day Transparency";
COMFYATMOSPHERE_CLOUD_RAIN_DARKEN = "Weather Cloud Darkening";
COMFYATMOSPHERE_CLOUD_TINT_MIX = "Sky Color Tint";
COMFYATMOSPHERE_CLOUD_EVOLVE   = "Cloud Shape Evolution";
COMFYATMOSPHERE_CLOUD_DETAIL   = "Cloud Fine Detail";
COMFYATMOSPHERE_CLOUD_L2       = "Cloud Layer 2";
COMFYATMOSPHERE_CLOUD_L2_COVER = "Layer 2 Coverage";
COMFYATMOSPHERE_CLOUD_L3       = "Cloud Layer 3";
COMFYATMOSPHERE_CLOUD_L3_COVER = "Layer 3 Coverage";
COMFYATMOSPHERE_MIST           = "Fog";
COMFYATMOSPHERE_MIST_DENSITY   = "Fog Density";
COMFYATMOSPHERE_MIST_HEIGHT    = "Fog Height";
COMFYATMOSPHERE_MIST_BRIGHTNESS = "Fog Brightness";
COMFYATMOSPHERE_MIST_SUN       = "Fog Sunlight";
COMFYATMOSPHERE_MIST_TOWARD    = "Fog Toward the Sun";
COMFYATMOSPHERE_MIST_HORIZON   = "Fog Horizon Glow";
COMFYATMOSPHERE_MIST_REACH     = "Fog Reach";
COMFYATMOSPHERE_MIST_SKY       = "Fog on Sky";
COMFYATMOSPHERE_MIST_PATCHES   = "Fog Patchiness";
COMFYATMOSPHERE_MIST_LOW       = "Low Ground Mist";
COMFYATMOSPHERE_MIST_WATER     = "Water Mist";
COMFYATMOSPHERE_MIST_MORNING   = "Morning Mist";
COMFYATMOSPHERE_MIST_LAMPS     = "Lamps in Mist";
COMFYATMOSPHERE_MIST_WIND      = "Wind Speed";
COMFYATMOSPHERE_MIST_WIND_DIR  = "Wind Direction";
COMFYATMOSPHERE_GRASS          = "Grass";
COMFYATMOSPHERE_GRASS_WIND     = "Grass Wind";
COMFYATMOSPHERE_GRASS_SPEED    = "Grass Wave Speed";
COMFYATMOSPHERE_GRASS_WAVE     = "Grass Wave Length";
COMFYATMOSPHERE_GRASS_WIND_DIR = "Grass Wind Direction";
COMFYATMOSPHERE_GRASS_LEAN     = "Grass Lean";
COMFYATMOSPHERE_GRASS_PARTING  = "Grass Parting Force";
COMFYATMOSPHERE_GRASS_RADIUS   = "Grass Parting Radius";
COMFYATMOSPHERE_FOLIAGE_DENSITY = "Foliage Density";

local ENTRIES = {
	-- name is a KEY, not a string: the panel does _G[option.name] to get the label.
	{
		-- Every effect at once. The panel can make a control depend on one CVar only, and the others
		-- depend on their own boxes, so they stay movable while this is off; they do nothing then.
		name = "COMFYATMOSPHERE_MASTER",
		desc = "All the effects on this page at once. Off, the game looks as it does without the mod.",
		type = "checkbutton",
		cvar = "comfyAtmosphere",
	},
	{
		name = "COMFYATMOSPHERE_VOLUME",
		desc = "Fog glows where sunlight reaches it and stays dark where leaves and walls shade it.",
		type = "checkbutton",
		cvar = "comfyVolume",
		warning = "Costs the most frame rate of these settings: it draws the world a second time, from the sun.",
	},
	{
		name = "COMFYATMOSPHERE_VOLUME_STRENGTH",
		desc = "How bright the lit fog is.",
		type = "slider",
		cvar = "comfyVolumeStrength",
		dependency = { "comfyVolume", "1" },
		minval = 0,
		maxval = 100,
		step = 5,
		numberLabels = 1,
	},
	{
		name = "COMFYATMOSPHERE_TYNDALL",
		desc = "Boosts sun and moon shafts where sight crosses shade (beams through trees and arches). 0 keeps the plain volumetric march.",
		type = "slider",
		cvar = "comfyTyndall",
		dependency = { "comfyVolume", "1" },
		minval = 0,
		maxval = 300,
		step = 10,
		numberLabels = 1,
	},
	{
		-- Three positions: 1 low, 2 medium, 3 high. Without numberLabels the panel labels the ends Low
		-- and High (OptionsFrame.lua in patch-9.mpq).
		name = "COMFYATMOSPHERE_VOLUME_QUALITY",
		desc = "Lower runs faster.",
		type = "slider",
		cvar = "comfyVolumeQuality",
		dependency = { "comfyVolume", "1" },
		minval = 1,
		maxval = 3,
		step = 1,
	},
	{
		name = "COMFYATMOSPHERE_VOLUME_STEPS",
		desc = "Number of light samples along each ray. Lower runs faster; 32 to 48 gives great performance with no visible loss.",
		type = "slider",
		cvar = "comfyVolumeSteps",
		dependency = { "comfyVolume", "1", "comfyVolumeQuality", "3" },
		minval = 16,
		maxval = 96,
		step = 8,
		numberLabels = 1,
	},
	{
		name = "COMFYATMOSPHERE_VOLUME_DOWNSCALE",
		desc = "Work resolution of the volumetric light (1: Full, 2: Half, 3: Third, 4: Quarter). Higher numbers run much faster.",
		type = "slider",
		cvar = "comfyVolumeDownscale",
		dependency = { "comfyVolume", "1", "comfyVolumeQuality", "3" },
		minval = 1,
		maxval = 4,
		step = 1,
		numberLabels = 1,
	},
	{
		name = "COMFYATMOSPHERE_VOLUME_BLUR",
		desc = "Smooth the noise pattern left by ray steps. Ticking off skips the blur pass to save GPU time.",
		type = "checkbutton",
		cvar = "comfyVolumeBlur",
		dependency = { "comfyVolume", "1" },
	},
	{
		name = "COMFYATMOSPHERE_VOLUME_OCCLUSION",
		desc = "Fades the volumetric light when the sun disc is hidden behind distant terrain. Ticking off skips occlusion tests.",
		type = "checkbutton",
		cvar = "comfyVolumeOcclusion",
		dependency = { "comfyVolume", "1" },
	},
	{
		name = "COMFYATMOSPHERE_VOLUME_SMOOTH",
		desc = "How much of the previous frame's glow is kept and reprojected. Lower values reduce historical ghosting; higher values produce smoother shafts at low step counts.",
		type = "slider",
		cvar = "comfyVolumeSmooth",
		dependency = { "comfyVolume", "1" },
		minval = 0,
		maxval = 95,
		step = 5,
		numberLabels = 1,
	},
	{
		name = "COMFYATMOSPHERE_VOLUME_LEAF_SHADE",
		desc = "How much leaves and branches block light in the air (0 = all light passes through, 100 = shafts through leaf gaps). 0 skips leaf shadow lookups in the air.",
		type = "slider",
		cvar = "comfyVolumeLeafShade",
		dependency = { "comfyVolume", "1" },
		minval = 0,
		maxval = 100,
		step = 10,
		numberLabels = 1,
	},
	{
		-- Thousandths: comfyatmos.dll divides by 1000 for [volume] density (15 is 0.015).
		name = "COMFYATMOSPHERE_VOLUME_DENSITY",
		desc = "How thick the air is. Higher gives brighter shafts through the trees.",
		type = "slider",
		cvar = "comfyVolumeDensity",
		dependency = { "comfyVolume", "1" },
		minval = 0,
		maxval = 40,
		step = 1,
		numberLabels = 1,
	},
	{
		-- Yards, [volume] maxDistance. Shorter samples the air more finely: sharper shafts close by.
		name = "COMFYATMOSPHERE_VOLUME_DISTANCE",
		desc = "How far away, in yards, the light still glows. Shorter makes the shafts near you sharper.",
		type = "slider",
		cvar = "comfyVolumeDistance",
		dependency = { "comfyVolume", "1" },
		minval = 50,
		maxval = 250,
		step = 10,
		numberLabels = 1,
	},
	{
		-- Thousandths: comfyatmos.dll divides by 1000 for [volume] anisotropy (25 is 0.025).
		name = "COMFYATMOSPHERE_VOLUME_DIRECTION",
		desc = "0 glows the same from every side. Higher glows more when you look toward the sun.",
		type = "slider",
		cvar = "comfyVolumeDirection",
		dependency = { "comfyVolume", "1" },
		minval = 0,
		maxval = 500,
		step = 5,
		numberLabels = 1,
	},
	{
		-- The fog rides on the light's march. Without the light the march runs for the fog alone, with no
		-- shadow map (2026-10-02).
		name = "COMFYATMOSPHERE_MIST",
		desc = "Fog that lies on the ground and thins higher up. The sun lights it. With Volumetric Light on, it shows shafts where trees and walls shade it.",
		type = "checkbutton",
		cvar = "comfyMist",
	},
	{
		-- Ten-thousandths a yard: comfyatmos.dll divides by 10000 for [fog] density (40 is 0.004).
		name = "COMFYATMOSPHERE_MIST_DENSITY",
		desc = "How thick the fog is at the ground. Higher, you see less far.",
		type = "slider",
		cvar = "comfyMistDensity",
		dependency = { "comfyMist", "1" },
		minval = 0,
		maxval = 200,
		step = 5,
		numberLabels = 1,
	},
	{
		-- Yards, [fog] height: the fog thins by 2.7 times every this many yards up.
		name = "COMFYATMOSPHERE_MIST_HEIGHT",
		desc = "How deep the fog layer is, in yards. Lower keeps it on the ground; higher fills the air.",
		type = "slider",
		cvar = "comfyMistHeight",
		dependency = { "comfyMist", "1" },
		minval = 5,
		maxval = 200,
		step = 5,
		numberLabels = 1,
	},
	{
		-- Percent: [fog] brightness, the sky's light on the fog (the game's fog colour times this).
		name = "COMFYATMOSPHERE_MIST_BRIGHTNESS",
		desc = "How bright the fog is in the shade. 100 is the game's own fog colour.",
		type = "slider",
		cvar = "comfyMistBrightness",
		dependency = { "comfyMist", "1" },
		minval = 0,
		maxval = 200,
		step = 5,
		numberLabels = 1,
	},
	{
		-- Tenths: comfyatmos.dll divides by 10 for [fog] sunLight (40 is 4).
		name = "COMFYATMOSPHERE_MIST_SUN",
		desc = "How brightly the sun lights the fog.",
		type = "slider",
		cvar = "comfyMistSun",
		dependency = { "comfyMist", "1" },
		minval = 0,
		maxval = 200,
		step = 5,
		numberLabels = 1,
	},
	{
		-- A percentage: comfyatmos.dll divides it by 100 for [fog] toward (2026-10-08).
		name = "COMFYATMOSPHERE_MIST_TOWARD",
		desc = "How much brighter the fog glows looking toward the sun, and darker looking away. 0 is the same from every side.",
		type = "slider",
		cvar = "comfyMistToward",
		dependency = { "comfyMist", "1" },
		minval = 0,
		maxval = 90,
		step = 5,
		numberLabels = 1,
	},
	{
		-- A percentage: comfyatmos.dll divides it by 100 for [fog] horizonGlow (2026-10-08).
		name = "COMFYATMOSPHERE_MIST_HORIZON",
		desc = "With the sun low, how brightly the fog glows along the horizon in the sun's colour, brightest under the sun. 0 is none.",
		type = "slider",
		cvar = "comfyMistHorizon",
		dependency = { "comfyMist", "1" },
		minval = 0,
		maxval = 200,
		step = 10,
		numberLabels = 1,
	},
	{
		-- Yards, [fog] reach. Past it the game's own fog is the far wall.
		name = "COMFYATMOSPHERE_MIST_REACH",
		desc = "How far away, in yards, the fog still gathers. Lower lets you see further across open land and sea.",
		type = "slider",
		cvar = "comfyMistReach",
		dependency = { "comfyMist", "1" },
		minval = 100,
		maxval = 2000,
		step = 50,
		numberLabels = 1,
	},
	{
		-- Yards, [fog] skyDistance: how far a line of sight to the sky gathers fog.
		name = "COMFYATMOSPHERE_MIST_SKY",
		desc = "How much the fog covers the sky, in yards of fog. 0 leaves the sky clear; higher hides the horizon.",
		type = "slider",
		cvar = "comfyMistSky",
		dependency = { "comfyMist", "1" },
		minval = 0,
		maxval = 1000,
		step = 25,
		numberLabels = 1,
	},
	{
		-- Percent: [fog] patchiness.
		name = "COMFYATMOSPHERE_MIST_PATCHES",
		desc = "0 is an even fog. Higher breaks it into patches with clear air between them.",
		type = "slider",
		cvar = "comfyMistPatches",
		dependency = { "comfyMist", "1" },
		minval = 0,
		maxval = 100,
		step = 5,
		numberLabels = 1,
	},
	{
		-- Percent: [fog] lowGround. 150 makes a valley 25 yards deep hold 2.5 times the fog.
		name = "COMFYATMOSPHERE_MIST_LOW",
		desc = "Extra mist in valleys and hollows. 0 is none.",
		type = "slider",
		cvar = "comfyMistLow",
		dependency = { "comfyMist", "1" },
		minval = 0,
		maxval = 400,
		step = 10,
		numberLabels = 1,
	},
	{
		-- Percent: [fog] water. 100 doubles the fog over water.
		name = "COMFYATMOSPHERE_MIST_WATER",
		desc = "Extra mist over rivers, lakes and the sea. 0 is none.",
		type = "slider",
		cvar = "comfyMistWater",
		dependency = { "comfyMist", "1" },
		minval = 0,
		maxval = 400,
		step = 10,
		numberLabels = 1,
	},
	{
		-- Percent: [fog] morning. 100 doubles the fog at dawn and adds half at dusk.
		name = "COMFYATMOSPHERE_MIST_MORNING",
		desc = "Extra mist at dawn, and half as much at dusk. 0 is none.",
		type = "slider",
		cvar = "comfyMistMorning",
		dependency = { "comfyMist", "1" },
		minval = 0,
		maxval = 400,
		step = 10,
		numberLabels = 1,
	},
	{
		-- Percent: [fog] lampMist.
		name = "COMFYATMOSPHERE_MIST_LAMPS",
		desc = "How much brighter lamps glow in thick mist. 0 is no change.",
		type = "slider",
		cvar = "comfyMistLamps",
		dependency = { "comfyMist", "1" },
		minval = 0,
		maxval = 200,
		step = 10,
		numberLabels = 1,
	},
	{
		-- Tenths of a yard a second: comfyatmos.dll divides by 10 for [fog] windSpeed (20 is 2).
		name = "COMFYATMOSPHERE_MIST_WIND",
		desc = "How fast the wind carries the fog patches.",
		type = "slider",
		cvar = "comfyMistWind",
		dependency = { "comfyMist", "1" },
		minval = 0,
		maxval = 100,
		step = 5,
		numberLabels = 1,
	},
	{
		-- Degrees, [fog] windDeg: the way the wind blows. 0 north, 90 east.
		name = "COMFYATMOSPHERE_MIST_WIND_DIR",
		desc = "The way the wind blows, in degrees: 0 north, 90 east, 180 south, 270 west.",
		type = "slider",
		cvar = "comfyMistWindDir",
		dependency = { "comfyMist", "1" },
		minval = 0,
		maxval = 360,
		step = 15,
		numberLabels = 1,
	},
	{
		-- [lamps] enabled. Night Darkness is drawn in the lamps' pass but stays on without them.
		name = "COMFYATMOSPHERE_LAMPS",
		desc = "Lamps, candles and torches glow in the air and light the walls and ground near them. Needs Volumetric Light on.",
		type = "checkbutton",
		cvar = "comfyLamps",
		dependency = { "comfyVolume", "1" },
	},
	{
		-- [lamps] strength: the glow around lamps, candles and torches and their light on the walls near them.
		name = "COMFYATMOSPHERE_LAMP_GLOW",
		desc = "How strongly lamps, candles and torches glow and light the walls and ground near them.",
		type = "slider",
		cvar = "comfyLampGlow",
		dependency = { "comfyLamps", "1" },
		minval = 0,
		maxval = 50,
		step = 1,
		numberLabels = 1,
	},
	{
		-- Percent: [lamps] fogReach. 100 fades a lamp's glow as the game fades its lamp sprites in the fog.
		name = "COMFYATMOSPHERE_LAMP_DISTANCE",
		desc = "How far away lamps still glow. At 100 they fade into the fog as the game's own lamp glows do.",
		type = "slider",
		cvar = "comfyLampDistance",
		dependency = { "comfyLamps", "1" },
		minval = 50,
		maxval = 400,
		step = 10,
		numberLabels = 1,
	},
	{
		name = "COMFYATMOSPHERE_LAMP_MAX_LIGHTS",
		desc = "Maximum number of lights drawn on screen at once. Lowering this increases FPS in cities like Stormwind or Ironforge.",
		type = "slider",
		cvar = "comfyLampMaxLights",
		dependency = { "comfyLamps", "1" },
		minval = 4,
		maxval = 32,
		step = 4,
		numberLabels = 1,
	},
	{
		name = "COMFYATMOSPHERE_LAMP_MAX_DIST",
		desc = "How far away, in yards, a lamp's light is still drawn. Shorter culls distant lights and saves GPU time.",
		type = "slider",
		cvar = "comfyLampMaxDistance",
		dependency = { "comfyLamps", "1" },
		minval = 30,
		maxval = 180,
		step = 10,
		numberLabels = 1,
	},
	{
		-- Percent: [lamps] lanternLight.
		name = "COMFYATMOSPHERE_LANTERN_LIGHT",
		desc = "How brightly lampposts, lanterns, candles and chandeliers glow and light the ground and walls near them.",
		type = "slider",
		cvar = "comfyLanternLight",
		dependency = { "comfyLamps", "1" },
		minval = 0,
		maxval = 200,
		step = 1,
		numberLabels = 1,
	},
	{
		-- Percent: [lamps] torchLight. The game lights its models with its own torches already.
		name = "COMFYATMOSPHERE_TORCH_LIGHT",
		desc = "How brightly torches glow and light the ground and walls near them. Braziers, campfires and carried torches have sliders of their own. The game lights characters near them already, so at 100 they are lit twice.",
		type = "slider",
		cvar = "comfyTorchLight",
		dependency = { "comfyLamps", "1" },
		minval = 0,
		maxval = 200,
		step = 1,
		numberLabels = 1,
	},
	{
		name = "COMFYATMOSPHERE_BRAZIER_LIGHT",
		desc = "How brightly braziers glow and light the ground and walls near them.",
		type = "slider",
		cvar = "comfyBrazierLight",
		dependency = { "comfyLamps", "1" },
		minval = 0,
		maxval = 200,
		step = 1,
		numberLabels = 1,
	},
	{
		name = "COMFYATMOSPHERE_CAMPFIRE_LIGHT",
		desc = "How brightly campfires, fire pits, bonfires and fireplaces glow and light the ground and walls near them.",
		type = "slider",
		cvar = "comfyCampfireLight",
		dependency = { "comfyLamps", "1" },
		minval = 0,
		maxval = 200,
		step = 1,
		numberLabels = 1,
	},
	{
		name = "COMFYATMOSPHERE_CARRIED_LIGHT",
		desc = "How brightly the torches NPCs carry glow and light the ground and walls near them.",
		type = "slider",
		cvar = "comfyCarriedLight",
		dependency = { "comfyLamps", "1" },
		minval = 0,
		maxval = 200,
		step = 1,
		numberLabels = 1,
	},
	{
		name = "COMFYATMOSPHERE_TERRAIN_LIGHTS",
		desc = "On: the game's own point lights (torches, NPC torches) light the ground per vertex. Off: they are switched off for the ground only, removing the bright square under a torch; our light on surfaces still lights the ground.",
		type = "checkbutton",
		cvar = "comfyTerrainLights",
	},
	{
		-- Percent: [lamps] indoors.
		name = "COMFYATMOSPHERE_INDOOR_LAMPS",
		desc = "How bright lamps, candles and fires are while you are inside a building. A room holds many lights close together.",
		type = "slider",
		cvar = "comfyIndoorLamps",
		dependency = { "comfyLamps", "1" },
		minval = 0,
		maxval = 100,
		step = 1,
		numberLabels = 1,
	},
	{
		-- Percent: [lamps] day, of the night's strength. The change follows the game clock at dusk and dawn.
		name = "COMFYATMOSPHERE_LAMPS_DAY",
		desc = "How bright lamps, candles and torches are by day, as a share of their night brightness. 0 puts them out by day. Inside buildings, Indoor Lamps applies instead.",
		type = "slider",
		cvar = "comfyLampsDay",
		dependency = { "comfyLamps", "1" },
		minval = 0,
		maxval = 100,
		step = 1,
		numberLabels = 1,
	},
	{
		-- The sun shadows use the volumetric light's shadow map, so they need it on. While both are on,
		-- the round shadow the game draws under each character is turned off (SyncUnitShadow below).
		name = "COMFYATMOSPHERE_SUN_SHADOWS",
		desc = "Trees, buildings and characters shade the ground and each other. Replaces the round shadow under characters. Needs Volumetric Light on.",
		type = "checkbutton",
		cvar = "comfySunShadows",
		dependency = { "comfyVolume", "1" },
	},
	{
		name = "COMFYATMOSPHERE_SHADOWS_WORLD",
		desc = "The world casts shadows: the four below choose which parts. Off, none of them do and the ground keeps the game's own shadows.",
		type = "checkbutton",
		cvar = "comfySunShadowsWorld",
		dependency = { "comfySunShadows", "1" },
	},
	{
		name = "COMFYATMOSPHERE_SHADOWS_TERRAIN",
		desc = "Hills and mountains cast shadows.",
		type = "checkbutton",
		cvar = "comfySunShadowsTerrain",
		dependency = { "comfySunShadowsWorld", "1" },
	},
	{
		name = "COMFYATMOSPHERE_SHADOWS_BUILDINGS",
		desc = "Buildings cast shadows.",
		type = "checkbutton",
		cvar = "comfySunShadowsBuildings",
		dependency = { "comfySunShadowsWorld", "1" },
	},
	{
		name = "COMFYATMOSPHERE_SHADOWS_TREES",
		desc = "Trees and bushes cast shadows.",
		type = "checkbutton",
		cvar = "comfySunShadowsTrees",
		dependency = { "comfySunShadowsWorld", "1" },
	},
	{
		name = "COMFYATMOSPHERE_SHADOWS_DOODADS",
		desc = "Fences, rocks, barrels and other doodads cast shadows.",
		type = "checkbutton",
		cvar = "comfySunShadowsDoodads",
		dependency = { "comfySunShadowsWorld", "1" },
	},
	{
		name = "COMFYATMOSPHERE_SHADOWS_UNITS",
		desc = "Players and creatures cast shadows. Off, they get the game's round shadow instead.",
		type = "checkbutton",
		cvar = "comfySunShadowsUnits",
		dependency = { "comfySunShadows", "1" },
	},
	{
		name = "COMFYATMOSPHERE_SHADOW_LOCK",
		desc = "Shadows keep one angle all day, as the game's own shadows do, instead of following the sun.",
		type = "checkbutton",
		cvar = "comfyShadowLock",
		dependency = { "comfySunShadows", "1" },
	},
	{
		-- Degrees from straight down, [sunshadows] lockTilt.
		name = "COMFYATMOSPHERE_SHADOW_TILT",
		desc = "With Lock Shadow Angle: how far from straight down the light comes, in degrees. Lower gives shorter shadows.",
		type = "slider",
		cvar = "comfyShadowTilt",
		dependency = { "comfyShadowLock", "1" },
		minval = 0,
		maxval = 60,
		step = 5,
		numberLabels = 1,
	},
	{
		-- Degrees: [sunshadows] riseFrom (2026-10-14).
		name = "COMFYATMOSPHERE_SHADOW_RISE_FROM",
		desc = "With the sun or moon lower than this, in degrees, the shadows' light climbs back up as it sinks, over the next 12 degrees down, so the shadows stay short. 0 is never.",
		type = "slider",
		cvar = "comfyShadowRiseFrom",
		dependency = { "comfySunShadows", "1", "comfyShadowLock", "0" },
		minval = 0,
		maxval = 30,
		step = 1,
		numberLabels = 1,
	},
	{
		-- Degrees: [sunshadows] highest (2026-10-15).
		name = "COMFYATMOSPHERE_SHADOW_HIGHEST",
		desc = "The highest the shadows' light stands, in degrees: at noon, and at the end of the climb under Low Sun From. Lower gives longer shadows; 90 is straight down.",
		type = "slider",
		cvar = "comfyShadowHighest",
		dependency = { "comfySunShadows", "1", "comfyShadowLock", "0" },
		minval = 10,
		maxval = 89,
		step = 1,
		numberLabels = 1,
	},
	{
		name = "COMFYATMOSPHERE_SUN_SHADOW_STRENGTH",
		desc = "How dark the shadows are.",
		type = "slider",
		cvar = "comfySunShadowStrength",
		dependency = { "comfyVolume", "1" },
		minval = 0,
		maxval = 100,
		step = 5,
		numberLabels = 1,
	},
	{
		name = "COMFYATMOSPHERE_SHADOWS_NIGHT",
		desc = "The shadows the moon casts at night. 100 is as dark as by day. 0 is off.",
		type = "slider",
		cvar = "comfySunShadowsNight",
		dependency = { "comfySunShadows", "1" },
		minval = 0,
		maxval = 100,
		step = 5,
		numberLabels = 1,
	},
	{
		name = "COMFYATMOSPHERE_SHADOWS_UNIT_STRENGTH",
		desc = "Makes the shadows of players and creatures darker than the world's, also inside the shade of a building. 0 makes them as dark as the world's.",
		type = "slider",
		cvar = "comfySunShadowsUnitStrength",
		dependency = { "comfySunShadowsUnits", "1" },
		minval = 0,
		maxval = 100,
		step = 5,
		numberLabels = 1,
	},
	{
		name = "COMFYATMOSPHERE_GAME_TERRAIN_SHADOWS",
		desc = "On: the game's own baked terrain shadows (its mapShadows setting) are left as you have them. Off: they are held off while the effects are on, since they disagree with the sun shadows. Needs a logout (or a restart) to take effect.",
		type = "checkbutton",
		cvar = "comfyGameTerrainShadows",
	},
	{
		-- Percent: comfyatmos.dll takes it as [sunshadows] bodyShade.
		name = "COMFYATMOSPHERE_SHADOWS_BODY",
		desc = "How dark the shade is on the body of a player or creature, on its side away from the sun. 100 is the darkest. 0 is off: the body keeps only the game's own lighting. The shadow it casts does not change.",
		type = "slider",
		cvar = "comfySunShadowsBody",
		dependency = { "comfySunShadowsUnits", "1" },
		minval = 0,
		maxval = 100,
		step = 5,
		numberLabels = 1,
	},
	{
		-- Percent: comfyatmos.dll divides by 100 for [sunshadows] water.
		name = "COMFYATMOSPHERE_SHADOW_ON_WATER",
		desc = "How dark a shadow is on the water's surface, against one on the ground, with a soft edge. The bed under clear water keeps its own shadow. 0 is none on the surface.",
		type = "slider",
		cvar = "comfyShadowOnWater",
		dependency = { "comfySunShadows", "1" },
		minval = 0,
		maxval = 100,
		step = 5,
		numberLabels = 1,
	},
	{
		-- Seconds: comfyatmos.dll takes it as [sun] glide.
		name = "COMFYATMOSPHERE_SUN_GLIDE",
		desc = "Seconds at least that the shadows, sun rays and light take to follow a step of the sun. The sky moves the sun once a game minute, and each move is spread over the minute. 0 follows at once.",
		type = "slider",
		cvar = "comfySunGlide",
		dependency = { "comfyVolume", "1" },
		minval = 0,
		maxval = 30,
		step = 1,
		numberLabels = 1,
	},
	{
		-- A percentage: comfyatmos.dll divides it by 100 for [sunshadows] leafShade.
		name = "COMFYATMOSPHERE_TREE_SHADE",
		desc = "How dark the shadows of trees and bushes are. They still show inside the shadow of a hill or a mountain.",
		type = "slider",
		cvar = "comfyTreeShade",
		dependency = { "comfyVolume", "1" },
		minval = 0,
		maxval = 100,
		step = 5,
		numberLabels = 1,
	},
	{
		-- Tenths of a yard: comfyatmos.dll divides it by 10 for [sunshadows] foliageRadius (2026-10-08).
		name = "COMFYATMOSPHERE_FOLIAGE_SIZE",
		desc = "The ground's grass and ferns take the shade of the ground round them, this many tenths of a yard across, so a plant is dark under cover and lit in the open, with no dapples on it. 0 lets the shade fall on them as it falls.",
		type = "slider",
		cvar = "comfyFoliageShadeSize",
		dependency = { "comfyVolume", "1" },
		minval = 0,
		maxval = 50,
		step = 1,
		numberLabels = 1,
	},
	{
		-- A percentage: comfyatmos.dll divides it by 100 for [sunshadows] foliageEdge (2026-10-08).
		name = "COMFYATMOSPHERE_FOLIAGE_EDGE",
		desc = "How softly a plant goes from lit to dark at the edge of a shadow. Low switches it at once; high blends it over a wider edge.",
		type = "slider",
		cvar = "comfyFoliageShadeEdge",
		dependency = { "comfyVolume", "1" },
		minval = 0,
		maxval = 50,
		step = 5,
		numberLabels = 1,
	},
	{
		-- Tenths of a yard: comfyatmos.dll divides it by 10 for [sunshadows] foliageSlack (2026-10-08).
		name = "COMFYATMOSPHERE_FOLIAGE_SELF",
		desc = "The ground's grass and ferns take no shade from leaves nearer than this many tenths of a yard: their own and their neighbours'. Higher stops a tall fern shading itself; a tree's crown higher up still shades it.",
		type = "slider",
		cvar = "comfyFoliageSelfShade",
		dependency = { "comfyVolume", "1" },
		minval = 0,
		maxval = 50,
		step = 1,
		numberLabels = 1,
	},
	{
		-- A percentage: comfyatmos.dll divides it by 100 for [sunshadows] foliageUnits (2026-10-08).
		name = "COMFYATMOSPHERE_FOLIAGE_UNITS",
		desc = "How much of the shadows of characters and creatures falls on the ground's grass and ferns. 0 is none, so a passer-by does not print its shape on them.",
		type = "slider",
		cvar = "comfyFoliageCreatureShadow",
		dependency = { "comfyVolume", "1" },
		minval = 0,
		maxval = 100,
		step = 5,
		numberLabels = 1,
	},
	{
		-- comfyatmos.dll takes it as [water] enabled.
		name = "COMFYATMOSPHERE_WATER",
		desc = "The water's colour, waves and sun glint, the foam and wet sand at the shore, and ripples round anyone in the water. Off, the game draws its own water.",
		type = "checkbutton",
		cvar = "comfyWater",
	},
	{
		-- A percentage: comfyatmos.dll divides it by 100 for [water] sunset (2026-10-07).
		name = "COMFYATMOSPHERE_WATER_SUNSET",
		desc = "How much more of the sky's red glow the water reflects with the sun low. 0 is none.",
		type = "slider",
		cvar = "comfyWaterSunset",
		dependency = { "comfyWater", "1" },
		minval = 0,
		maxval = 100,
		step = 10,
		numberLabels = 1,
	},
	{
		-- A percentage: comfyatmos.dll divides it by 100 for [water] zoneSaturation (2026-10-14; the sky's colour since 2026-10-16).
		name = "COMFYATMOSPHERE_WATER_ZONE_SATURATION",
		desc = "How strong the water's colour is. The water takes the sky's colour for the place and the time of day. 0 is grey, 100 the sky's own colour.",
		type = "slider",
		cvar = "comfyWaterZoneSaturation",
		dependency = { "comfyWater", "1" },
		minval = 0,
		maxval = 300,
		step = 5,
		numberLabels = 1,
	},
	{
		-- A percentage: comfyatmos.dll divides it by 100 for [water] brightness.
		name = "COMFYATMOSPHERE_WATER_BRIGHT",
		desc = "How light or dark the water is. The glint and the foam keep their brightness.",
		type = "slider",
		cvar = "comfyWaterBright",
		dependency = { "comfyWater", "1" },
		minval = 25,
		maxval = 200,
		step = 5,
		numberLabels = 1,
	},
	{
		-- A percentage: comfyatmos.dll divides it by 100 for [water] clarity.
		name = "COMFYATMOSPHERE_WATER_CLARITY",
		desc = "How far you see into the water. 200 is twice as far as 100.",
		type = "slider",
		cvar = "comfyWaterClarity",
		dependency = { "comfyWater", "1" },
		minval = 25,
		maxval = 400,
		step = 25,
		numberLabels = 1,
	},
	{
		-- A percentage: comfyatmos.dll divides it by 100 for [water] reflection.
		name = "COMFYATMOSPHERE_WATER_REFLECT",
		desc = "How much of the sky the water shows when you look across it. 0 shows only the water's own colour.",
		type = "slider",
		cvar = "comfyWaterReflect",
		dependency = { "comfyWater", "1" },
		minval = 0,
		maxval = 100,
		step = 5,
		numberLabels = 1,
	},
	{
		-- A percentage: comfyatmos.dll divides it by 100 for [water] objects.
		name = "COMFYATMOSPHERE_WATER_OBJECTS",
		desc = "Screen-space water reflections of trees, buildings and players. 0 is off (opt-in).",
		type = "slider",
		cvar = "comfyWaterObjects",
		dependency = { "comfyWater", "1" },
		minval = 0,
		maxval = 100,
		step = 5,
		numberLabels = 1,
	},
	{
		-- Yards: [water] objectsReach.
		name = "COMFYATMOSPHERE_WATER_OBJECTS_REACH",
		desc = "How far the mirrored reflection ray is followed, in yards.",
		type = "slider",
		cvar = "comfyWaterObjectsReach",
		dependency = { "comfyWater", "1" },
		isEnabled = function()
			local ok, v = pcall(GetCVar, "comfyWaterObjects");
			return ok and (tonumber(v) or 0) > 0;
		end,
		disabledText = "Disabled: raise Water Reflections above 0.",
		minval = 50,
		maxval = 1000,
		step = 25,
		numberLabels = 1,
	},
	{
		name = "COMFYATMOSPHERE_WATER_SPLIT",
		desc = "Give the sea and inland water (lakes, ponds, rivers) independent deep colours instead of the zone sky colour. Mutually exclusive with Zone Water.",
		type = "checkbutton",
		cvar = "comfyWaterSplit",
		dependency = { "comfyWater", "1" },
		isEnabled = function()
			local ok, v = pcall(GetCVar, "comfyZoneWater");
			return not (ok and v == "1");
		end,
		disabledText = "Disabled: turn off Zone Water to use Split Sea / Lake Colours.",
	},
	{
		name = "COMFYATMOSPHERE_WATER_SEA_R",
		desc = "Red component of the deep sea colour (0-255).",
		type = "slider",
		cvar = "comfyWaterSeaR",
		dependency = { "comfyWater", "1", "comfyWaterSplit", "1" },
		minval = 0,
		maxval = 255,
		step = 5,
		numberLabels = 1,
	},
	{
		name = "COMFYATMOSPHERE_WATER_SEA_G",
		desc = "Green component of the deep sea colour (0-255).",
		type = "slider",
		cvar = "comfyWaterSeaG",
		dependency = { "comfyWater", "1", "comfyWaterSplit", "1" },
		minval = 0,
		maxval = 255,
		step = 5,
		numberLabels = 1,
	},
	{
		name = "COMFYATMOSPHERE_WATER_SEA_B",
		desc = "Blue component of the deep sea colour (0-255).",
		type = "slider",
		cvar = "comfyWaterSeaB",
		dependency = { "comfyWater", "1", "comfyWaterSplit", "1" },
		minval = 0,
		maxval = 255,
		step = 5,
		numberLabels = 1,
	},
	{
		name = "COMFYATMOSPHERE_WATER_LAKE_R",
		desc = "Red component of the deep lake, pond, and river colour (0-255).",
		type = "slider",
		cvar = "comfyWaterLakeR",
		dependency = { "comfyWater", "1", "comfyWaterSplit", "1" },
		minval = 0,
		maxval = 255,
		step = 5,
		numberLabels = 1,
	},
	{
		name = "COMFYATMOSPHERE_WATER_LAKE_G",
		desc = "Green component of the deep lake, pond, and river colour (0-255).",
		type = "slider",
		cvar = "comfyWaterLakeG",
		dependency = { "comfyWater", "1", "comfyWaterSplit", "1" },
		minval = 0,
		maxval = 255,
		step = 5,
		numberLabels = 1,
	},
	{
		name = "COMFYATMOSPHERE_WATER_LAKE_B",
		desc = "Blue component of the deep lake, pond, and river colour (0-255).",
		type = "slider",
		cvar = "comfyWaterLakeB",
		dependency = { "comfyWater", "1", "comfyWaterSplit", "1" },
		minval = 0,
		maxval = 255,
		step = 5,
		numberLabels = 1,
	},
	{
		-- comfyatmos.dll takes it as [water] refraction: 100 is half a yard.
		name = "COMFYATMOSPHERE_WATER_BEND",
		desc = "How much the waves bend what you see under the water. 0 is off.",
		type = "slider",
		cvar = "comfyWaterBend",
		dependency = { "comfyWater", "1" },
		minval = 0,
		maxval = 100,
		step = 5,
		numberLabels = 1,
	},
	{
		-- A percentage: comfyatmos.dll divides it by 100 for [water] foam.
		name = "COMFYATMOSPHERE_WATER_FOAM",
		desc = "How white the foam is: at the shore, on the ripples and in the wake. Lower lets the water show through it. 0 is off.",
		type = "slider",
		cvar = "comfyWaterFoam",
		dependency = { "comfyWater", "1" },
		minval = 0,
		maxval = 100,
		step = 5,
		numberLabels = 1,
	},
	{
		-- [water] foamDrawn (2026-10-05): foam made by comfyatmos.dll, or the game's waterfall texture as before.
		name = "COMFYATMOSPHERE_WATER_FOAM_DRAWN",
		desc = "Foam in clean, soft shapes that break up as they age. Off, the game's own foam texture.",
		type = "checkbutton",
		cvar = "comfyWaterFoamDrawn",
		dependency = { "comfyWater", "1" },
	},
	{
		-- Tenths of a yard: comfyatmos.dll divides by 10 for [water] foamCell.
		name = "COMFYATMOSPHERE_WATER_FOAM_SIZE",
		desc = "How large the shapes of the foam are, in tenths of a yard.",
		type = "slider",
		cvar = "comfyWaterFoamSize",
		dependency = { "comfyWaterFoamDrawn", "1" },
		minval = 3,
		maxval = 30,
		step = 1,
		numberLabels = 1,
	},
	{
		-- Tenths of a yard: comfyatmos.dll divides by 10 for [water] foamLife.
		name = "COMFYATMOSPHERE_WATER_FOAM_REACH",
		desc = "How far out from the water's edge the foam lasts, in tenths of a yard.",
		type = "slider",
		cvar = "comfyWaterFoamReach",
		dependency = { "comfyWaterFoamDrawn", "1" },
		minval = 5,
		maxval = 100,
		step = 5,
		numberLabels = 1,
	},
	{
		-- A percentage: comfyatmos.dll divides by 100 for [water] foamEdge.
		name = "COMFYATMOSPHERE_WATER_FOAM_EDGE",
		desc = "How broken the foam is at the water's edge. Low makes a solid band of foam along the sand; high leaves it in pieces, as farther out.",
		type = "slider",
		cvar = "comfyWaterFoamEdge",
		dependency = { "comfyWaterFoamDrawn", "1" },
		minval = 0,
		maxval = 90,
		step = 5,
		numberLabels = 1,
	},
	{
		-- A percentage: comfyatmos.dll divides by 100 for [water] wakeFoam.
		name = "COMFYATMOSPHERE_WATER_WAKE_FOAM",
		desc = "The splash of foam at anyone walking or swimming through the water. 0 is none.",
		type = "slider",
		cvar = "comfyWaterWakeFoam",
		dependency = { "comfyWaterFoamDrawn", "1" },
		minval = 0,
		maxval = 100,
		step = 5,
		numberLabels = 1,
	},
	{
		-- [water] shipWake: a ship's wake as a body's this many times the size; 0 off.
		name = "COMFYATMOSPHERE_WATER_SHIP_WAKE",
		desc = "The wake behind a ship under way, as a swimmer's wake this many times the size. 0 is none.",
		type = "slider",
		cvar = "comfyWaterShipWake",
		dependency = { "comfyWater", "1" },
		minval = 0,
		maxval = 20,
		step = 1,
		numberLabels = 1,
	},
	{
		-- [water] shipWakeForward: yards ahead of the hull's origin, along its way.
		name = "COMFYATMOSPHERE_WATER_SHIP_FORWARD",
		desc = "How far forward along the ship the wake starts, in yards. Active when Ship Wake is above 0.",
		type = "slider",
		cvar = "comfyWaterShipForward",
		dependency = { "comfyWater", "1" },
		isEnabled = function() return (tonumber(GetCVar("comfyWaterShipWake")) or 0) > 0; end,
		disabledText = "Disabled: set Ship Wake above 0.",
		minval = 0,
		maxval = 60,
		step = 1,
		numberLabels = 1,
	},
	{
		-- A percentage: comfyatmos.dll divides by 100 for [water] shipWakeDepth.
		name = "COMFYATMOSPHERE_WATER_SHIP_DEPTH",
		desc = "How deep the waves of a ship's wake are, against a swimmer's. Active when Ship Wake is above 0.",
		type = "slider",
		cvar = "comfyWaterShipDepth",
		dependency = { "comfyWater", "1" },
		isEnabled = function() return (tonumber(GetCVar("comfyWaterShipWake")) or 0) > 0; end,
		disabledText = "Disabled: set Ship Wake above 0.",
		minval = 0,
		maxval = 600,
		step = 10,
		numberLabels = 1,
	},
	{
		-- A percentage: comfyatmos.dll divides by 100 for [water] lakeSwash.
		name = "COMFYATMOSPHERE_WATER_LAKE_SWASH",
		desc = "How much of the sea's swash and shore waves a lake, a pond or a river gets. 0 is none, 100 as much as the sea.",
		type = "slider",
		cvar = "comfyWaterLakeSwash",
		dependency = { "comfyWater", "1" },
		minval = 0,
		maxval = 100,
		step = 5,
		numberLabels = 1,
	},
	{
		-- A percentage: comfyatmos.dll divides by 100 for [water] lakeFoam.
		name = "COMFYATMOSPHERE_WATER_LAKE_FOAM",
		desc = "How much of the sea's shore foam a lake, a pond or a river gets. 100 is as much as the sea.",
		type = "slider",
		cvar = "comfyWaterLakeFoam",
		dependency = { "comfyWater", "1" },
		minval = 0,
		maxval = 100,
		step = 5,
		numberLabels = 1,
	},
	{
		-- A percentage: comfyatmos.dll divides by 100 for [water] lakeWaves.
		name = "COMFYATMOSPHERE_WATER_LAKE_WAVES",
		desc = "How much of the sea's waves (Wave Height) a lake, a pond or a river gets. 0 lies flat, 100 rises as the sea.",
		type = "slider",
		cvar = "comfyWaterLakeWaves",
		dependency = { "comfyWater", "1" },
		minval = 0,
		maxval = 100,
		step = 5,
		numberLabels = 1,
	},
	{
		-- [lighthouse] enabled: a beacon and turning beams on the lighthouses at night.
		name = "COMFYATMOSPHERE_LIGHTHOUSES",
		desc = "A light in each lighthouse at night, with beams turning round.",
		type = "checkbutton",
		cvar = "comfyLighthouses",
	},
	{
		-- A percentage: comfyatmos.dll divides by 100 for [lighthouse] beam.
		name = "COMFYATMOSPHERE_LIGHTHOUSE_BEAM",
		desc = "How bright the lighthouses' beams are. 0 leaves the light alone.",
		type = "slider",
		cvar = "comfyLighthouseBeam",
		dependency = { "comfyLighthouses", "1" },
		minval = 0,
		maxval = 100,
		step = 2,
		numberLabels = 1,
	},
	{
		-- A percentage: comfyatmos.dll divides by 100 for [lighthouse] beacon.
		name = "COMFYATMOSPHERE_LH_BEACON",
		desc = "How bright the light in the lamp room is.",
		type = "slider",
		cvar = "comfyLighthouseBeacon",
		dependency = { "comfyLighthouses", "1" },
		minval = 0,
		maxval = 300,
		step = 10,
		numberLabels = 1,
	},
	{
		-- Yards: [lighthouse] beamLength.
		name = "COMFYATMOSPHERE_LH_LENGTH",
		desc = "How far the beam reaches, in yards.",
		type = "slider",
		cvar = "comfyLighthouseLength",
		dependency = { "comfyLighthouses", "1" },
		minval = 50,
		maxval = 1000,
		step = 25,
		numberLabels = 1,
	},
	{
		-- Yards: [lighthouse] reach.
		name = "COMFYATMOSPHERE_LH_DISTANCE",
		desc = "How far off a lighthouse's light shows, in yards. It fades out over the last quarter.",
		type = "slider",
		cvar = "comfyLighthouseDistance",
		dependency = { "comfyLighthouses", "1" },
		minval = 100,
		maxval = 1500,
		step = 50,
		numberLabels = 1,
	},
	{
		-- Tenths of a yard: comfyatmos.dll divides by 10 for [lighthouse] beamWidth.
		name = "COMFYATMOSPHERE_LH_WIDTH",
		desc = "How thick the beam is at the lamp, in tenths of a yard.",
		type = "slider",
		cvar = "comfyLighthouseWidth",
		dependency = { "comfyLighthouses", "1" },
		minval = 1,
		maxval = 50,
		step = 1,
		numberLabels = 1,
	},
	{
		-- Thousandths: comfyatmos.dll divides by 1000 for [lighthouse] beamSpread.
		name = "COMFYATMOSPHERE_LH_SPREAD",
		desc = "How much wider the beam gets as it goes out. 0 is a straight beam.",
		type = "slider",
		cvar = "comfyLighthouseSpread",
		dependency = { "comfyLighthouses", "1" },
		minval = 0,
		maxval = 150,
		step = 5,
		numberLabels = 1,
	},
	{
		-- Seconds: [lighthouse] beamSpeed.
		name = "COMFYATMOSPHERE_LH_SPEED",
		desc = "Seconds the beam takes to go round once.",
		type = "slider",
		cvar = "comfyLighthouseSpeed",
		dependency = { "comfyLighthouses", "1" },
		minval = 2,
		maxval = 60,
		step = 1,
		numberLabels = 1,
	},
	{
		-- [lighthouse] beamCount: 2 with this on, else 1.
		name = "COMFYATMOSPHERE_LH_TWO",
		desc = "A second beam, opposite the first.",
		type = "checkbutton",
		cvar = "comfyLighthouseTwoBeams",
		dependency = { "comfyLighthouses", "1" },
	},
	{
		-- A percentage: comfyatmos.dll divides by 100 for [lighthouse] glint.
		name = "COMFYATMOSPHERE_LH_GLINT",
		desc = "How much light the lighthouse puts on the water: its glitter and the waves its beam lights.",
		type = "slider",
		cvar = "comfyLighthouseGlint",
		dependency = { "comfyLighthouses", "1" },
		minval = 0,
		maxval = 300,
		step = 10,
		numberLabels = 1,
	},
	{
		-- A percentage: [lighthouse] faceStrength.
		name = "COMFYATMOSPHERE_LH_FACE",
		desc = "How bright the waves are where the beam crosses the water.",
		type = "slider",
		cvar = "comfyLighthouseFace",
		dependency = { "comfyLighthouses", "1" },
		minval = 0,
		maxval = 400,
		step = 10,
		numberLabels = 1,
	},
	{
		-- Thousandths: [lighthouse] faceTilt.
		name = "COMFYATMOSPHERE_LH_TILT",
		desc = "How far a wave must tilt toward the lighthouse to catch the beam. Lower lights more of them.",
		type = "slider",
		cvar = "comfyLighthouseFaceTilt",
		dependency = { "comfyLighthouses", "1" },
		minval = 0,
		maxval = 300,
		step = 5,
		numberLabels = 1,
	},
	{
		-- Thousandths: [lighthouse] faceSoft.
		name = "COMFYATMOSPHERE_LH_SOFT",
		desc = "How soft the edge is between the waves the beam lights and the dark ones.",
		type = "slider",
		cvar = "comfyLighthouseFaceSoft",
		dependency = { "comfyLighthouses", "1" },
		minval = 5,
		maxval = 300,
		step = 5,
		numberLabels = 1,
	},
	{
		-- A percentage: comfyatmos.dll divides by 100 for [lighthouse] waterWidth.
		name = "COMFYATMOSPHERE_LH_WEDGE",
		desc = "How wide the patch of water the beam lights is, as a share of the beam's own width. Beam Spread widens it too.",
		type = "slider",
		cvar = "comfyLighthouseWaterWidth",
		dependency = { "comfyLighthouses", "1" },
		minval = 25,
		maxval = 400,
		step = 5,
		numberLabels = 1,
	},
	{
		-- [headlight] enabled: opt-in mount headlights at night.
		name = "COMFYATMOSPHERE_HEADLIGHTS",
		desc = "A cone of light from matching mounts' lamps at night (opt-in, default off).",
		type = "checkbutton",
		cvar = "comfyHeadlights",
	},
	{
		-- A percentage: comfyatmos.dll divides by 100 for [headlight] strength.
		name = "COMFYATMOSPHERE_HEADLIGHT_STRENGTH",
		desc = "How bright the mount headlight is.",
		type = "slider",
		cvar = "comfyHeadlightStrength",
		dependency = { "comfyHeadlights", "1" },
		minval = 0,
		maxval = 300,
		step = 10,
		numberLabels = 1,
	},
	{
		-- A percentage: comfyatmos.dll divides by 100 for [headlight] air.
		name = "COMFYATMOSPHERE_HEADLIGHT_AIR",
		desc = "How visible the headlight cone is in the air.",
		type = "slider",
		cvar = "comfyHeadlightAir",
		dependency = { "comfyHeadlights", "1" },
		minval = 0,
		maxval = 300,
		step = 10,
		numberLabels = 1,
	},
	{
		-- Yards: [headlight] length.
		name = "COMFYATMOSPHERE_HEADLIGHT_LENGTH",
		desc = "How far the headlight cone reaches, in yards.",
		type = "slider",
		cvar = "comfyHeadlightLength",
		dependency = { "comfyHeadlights", "1" },
		minval = 5,
		maxval = 200,
		step = 5,
		numberLabels = 1,
	},
	{
		-- Degrees: [headlight] angle.
		name = "COMFYATMOSPHERE_HEADLIGHT_ANGLE",
		desc = "Half-angle width of the headlight cone, in degrees.",
		type = "slider",
		cvar = "comfyHeadlightAngle",
		dependency = { "comfyHeadlights", "1" },
		minval = 3,
		maxval = 45,
		step = 1,
		numberLabels = 1,
	},
	{
		-- [spells] enabled: opt-in dynamic point lights for spells, casts, totems and auras.
		name = "COMFYATMOSPHERE_SPELLS",
		desc = "Spells, channeled casts, totems and auras cast dynamic coloured light into the air and onto nearby surfaces. Default OFF. Active Auras is opt-in.",
		type = "checkbutton",
		cvar = "comfySpells",
	},
	{
		name = "COMFYATMOSPHERE_SPELL_QUALITY",
		desc = "Quality of magical spell lighting; sets starting defaults for Max Active Lights and Air Glow (1 Low: 4 lights, 2 Medium: 6 lights, 3 High: 8 lights + Air Glow ON; distance cap 45/55/65 yd).",
		type = "slider",
		cvar = "comfySpellQuality",
		dependency = { "comfySpells", "1" },
		minval = 1,
		maxval = 3,
		step = 1,
	},
	{
		-- Percent: comfyatmos.dll divides by 100 for [spells] intensity.
		name = "COMFYATMOSPHERE_SPELL_INTENSITY",
		desc = "Brightness of magical spell lights as a percentage (0-200%).",
		type = "slider",
		cvar = "comfySpellIntensity",
		dependency = { "comfySpells", "1" },
		minval = 0,
		maxval = 200,
		step = 5,
		numberLabels = 1,
	},
	{
		-- Percent: comfyatmos.dll divides by 100 for [spells] radiusScale (100% centered).
		name = "COMFYATMOSPHERE_SPELL_RADIUS",
		desc = "Radius scale of magical spell lights as a percentage (0-200%, 100% default).",
		type = "slider",
		cvar = "comfySpellRadius",
		dependency = { "comfySpells", "1" },
		minval = 0,
		maxval = 200,
		step = 5,
		numberLabels = 1,
	},
	{
		name = "COMFYATMOSPHERE_SPELL_MAX_LIGHTS",
		desc = "Maximum number of active magical spell lights drawn at once (1-16). Lowering this saves GPU time in raids or cities.",
		type = "slider",
		cvar = "comfySpellMaxLights",
		dependency = { "comfySpells", "1" },
		minval = 1,
		maxval = 16,
		step = 1,
		numberLabels = 1,
	},
	{
		name = "COMFYATMOSPHERE_SPELL_CASTING",
		desc = "Cast dynamic spell light from all active cast-bar spells (Fireball, Frostbolt, Holy Light, Shadow Bolt, etc.) and channeled spells on you, other players, and NPCs.",
		type = "checkbutton",
		cvar = "comfySpellCasting",
		dependency = { "comfySpells", "1" },
	},
	{
		name = "COMFYATMOSPHERE_SPELL_PROJECTILES",
		desc = "Emit colored light from flying spell projectiles, cast-bar glows, and impacts (Fireball, Frostbolt, Shadow Bolt, Arcane Missiles). Filters out static lamps and torches.",
		type = "checkbutton",
		cvar = "comfySpellProjectiles",
		dependency = { "comfySpells", "1" },
	},
	{
		name = "COMFYATMOSPHERE_SPELL_TOTEMS",
		desc = "Cast dynamic spell light from shaman totems.",
		type = "checkbutton",
		cvar = "comfySpellTotems",
		dependency = { "comfySpells", "1" },
	},
	{
		name = "COMFYATMOSPHERE_SPELL_AURAS",
		desc = "Cast dynamic spell light from active magical auras and buffs.",
		type = "checkbutton",
		cvar = "comfySpellAuras",
		dependency = { "comfySpells", "1" },
	},
	{
		name = "COMFYATMOSPHERE_SPELL_INCLUDE_BUFFS",
		desc = "When Active Auras is ON, also light visible buffs without a continuous 3D aura effect (Frost Armor, Fortitude, Arcane Intellect). Hidden/stance/target-ring draws remain excluded.",
		type = "checkbutton",
		cvar = "comfySpellIncludeBuffs",
		dependency = { "comfySpells", "1", "comfySpellAuras", "1" },
	},
	{
		name = "COMFYATMOSPHERE_SPELL_AIR_GLOW",
		desc = "Show volumetric glow in the air around magical spell lights. At least one of Air Glow or Surface Illumination must be ON.",
		type = "checkbutton",
		cvar = "comfySpellAirGlow",
		dependency = { "comfySpells", "1" },
	},
	{
		name = "COMFYATMOSPHERE_SPELL_SURFACE",
		desc = "Illuminate nearby terrain, walls and characters with magical spell light. At least one of Air Glow or Surface Illumination must be ON.",
		type = "checkbutton",
		cvar = "comfySpellSurface",
		dependency = { "comfySpells", "1" },
	},
	{
		name = "COMFYATMOSPHERE_SPELL_WEAPON_ENCHANTS",
		desc = "Emit subtle colored light from enchanted player weapons (Fiery Weapon, Icy Chill, Crusader, Lifestealing, etc.). Default OFF.",
		type = "checkbutton",
		cvar = "comfySpellWeaponEnchants",
		dependency = { "comfySpells", "1" },
	},
	{
		name = "COMFYATMOSPHERE_SPELL_GROUND_AOE",
		desc = "Emit colored ground light from persistent AoE spell objects (Consecration, Rain of Fire, Flamestrike, Blizzard). Default OFF.",
		type = "checkbutton",
		cvar = "comfySpellGroundAoe",
		dependency = { "comfySpells", "1" },
	},
	{
		-- A percentage: comfyatmos.dll divides by 100 for [water] rain.
		name = "COMFYATMOSPHERE_WATER_RAIN",
		desc = "Rings on the water where the rain falls, while it rains. 0 is none.",
		type = "slider",
		cvar = "comfyWaterRain",
		dependency = { "comfyWater", "1" },
		minval = 0,
		maxval = 200,
		step = 10,
		numberLabels = 1,
	},
	{
		-- A percentage: comfyatmos.dll divides by 100 for [water] objectFoam.
		name = "COMFYATMOSPHERE_WATER_OBJECT_FOAM",
		desc = "Foam round anything standing in the water: posts, rocks, piers. 0 is none.",
		type = "slider",
		cvar = "comfyWaterObjectFoam",
		dependency = { "comfyWaterFoamDrawn", "1" },
		minval = 0,
		maxval = 100,
		step = 5,
		numberLabels = 1,
	},
	{
		-- Tenths of a yard: comfyatmos.dll divides by 10 for [water] objectFoamWidth.
		name = "COMFYATMOSPHERE_WATER_OBJECT_FOAM_WIDTH",
		desc = "How far out from an object in the water its foam reaches, in tenths of a yard.",
		type = "slider",
		cvar = "comfyWaterObjectFoamWidth",
		dependency = { "comfyWaterFoamDrawn", "1" },
		minval = 2,
		maxval = 30,
		step = 1,
		numberLabels = 1,
	},
	{
		-- [water] openFoam: foam on the swell's crests out in deep water.
		name = "COMFYATMOSPHERE_WATER_OPEN_FOAM",
		desc = "Foam on the tops of the waves out in deep water.",
		type = "checkbutton",
		cvar = "comfyWaterOpenFoam",
		dependency = { "comfyWater", "1" },
	},
	{
		-- A percentage: comfyatmos.dll divides by 100 for [water] whitecaps.
		name = "COMFYATMOSPHERE_WATER_OPEN_FOAM_AMOUNT",
		desc = "How much foam the waves out in deep water carry.",
		type = "slider",
		cvar = "comfyWaterOpenFoamAmount",
		dependency = { "comfyWater", "1", "comfyWaterOpenFoam", "1" },
		minval = 0,
		maxval = 100,
		step = 5,
		numberLabels = 1,
	},
	{
		-- comfyatmos.dll takes it as [water] swash, on or off (2026-10-05: a slider whose 5 to 100 changed nothing).
		name = "COMFYATMOSPHERE_WATER_SWASH",
		desc = "The water runs up the beach and slides back, with foam on its edge.",
		type = "checkbutton",
		cvar = "comfyWaterSwash",
		dependency = { "comfyWater", "1" },
	},
	{
		-- Hundredths of a yard: comfyatmos.dll divides it by 100 for [water] swashHeight.
		name = "COMFYATMOSPHERE_WATER_SWASH_HEIGHT",
		desc = "How far up the shore the water runs. 30 climbs 0.3 yards, and 1.5 yards up a gentle beach.",
		type = "slider",
		cvar = "comfyWaterSwashHeight",
		dependency = { "comfyWaterSwash", "1" },
		minval = 5,
		maxval = 100,
		step = 5,
		numberLabels = 1,
	},
	{
		-- Yards: comfyatmos.dll takes it as [water] swashLength.
		name = "COMFYATMOSPHERE_WATER_SWASH_LENGTH",
		desc = "How many yards along the shore one surge spans. Lower gives more, shorter surges side by side.",
		type = "slider",
		cvar = "comfyWaterSwashLength",
		dependency = { "comfyWaterSwash", "1" },
		minval = 5,
		maxval = 100,
		step = 5,
		numberLabels = 1,
	},
	{
		-- A percentage: comfyatmos.dll divides it by 100 for [water] swashSpeed.
		name = "COMFYATMOSPHERE_WATER_SWASH_SPEED",
		desc = "How fast the surges come. 100 is one every 11 seconds.",
		type = "slider",
		cvar = "comfyWaterSwashSpeed",
		dependency = { "comfyWaterSwash", "1" },
		minval = 10,
		maxval = 300,
		step = 10,
		numberLabels = 1,
	},
	{
		-- A percentage: comfyatmos.dll divides it by 100 for [water] wetSand (2026-10-07).
		name = "COMFYATMOSPHERE_WATER_WET_SAND",
		desc = "How much darker the sand is just above the water, where the waves have wet it. 0 is off.",
		type = "slider",
		cvar = "comfyWaterWetSand",
		dependency = { "comfyWater", "1" },
		minval = 0,
		maxval = 100,
		step = 5,
		numberLabels = 1,
	},
	{
		-- Yards: [water] wetSandReach (2026-10-13). Full to half of it, none at it.
		name = "COMFYATMOSPHERE_WATER_WET_SAND_DISTANCE",
		desc = "How far from you the wet sand shows, in yards. It fades out over the second half of this distance.",
		type = "slider",
		cvar = "comfyWaterWetSandDistance",
		dependency = { "comfyWater", "1" },
		minval = 20,
		maxval = 300,
		step = 10,
		numberLabels = 1,
	},
	{
		-- A percentage: comfyatmos.dll divides it by 100 for [water] edgeLine.
		name = "COMFYATMOSPHERE_WATER_EDGE",
		desc = "How bright the thin white line is where the water meets the sand. 0 is off.",
		type = "slider",
		cvar = "comfyWaterEdge",
		dependency = { "comfyWater", "1" },
		minval = 0,
		maxval = 100,
		step = 5,
		numberLabels = 1,
	},
	{
		-- Tenths of a yard: comfyatmos.dll divides it by 10 for [water] edgeWidth.
		name = "COMFYATMOSPHERE_WATER_EDGE_WIDTH",
		desc = "How wide that line is, in tenths of a yard along the sand.",
		type = "slider",
		cvar = "comfyWaterEdgeWidth",
		dependency = { "comfyWater", "1" },
		minval = 1,
		maxval = 20,
		step = 1,
		numberLabels = 1,
	},
	{
		-- A percentage: comfyatmos.dll divides it by 100 for [water] glint.
		name = "COMFYATMOSPHERE_WATER_GLINT",
		desc = "How bright the sun's reflection on the waves is. 0 is off.",
		type = "slider",
		cvar = "comfyWaterGlint",
		dependency = { "comfyWater", "1" },
		minval = 0,
		maxval = 300,
		step = 10,
		numberLabels = 1,
	},
	{
		-- A percentage: comfyatmos.dll divides it by 100 for [water] moonGlint.
		name = "COMFYATMOSPHERE_WATER_MOON_GLINT",
		desc = "How bright the two moons' reflections on the waves are at night. 0 is off.",
		type = "slider",
		cvar = "comfyWaterMoonGlint",
		dependency = { "comfyWater", "1" },
		minval = 0,
		maxval = 300,
		step = 10,
		numberLabels = 1,
	},
	{
		-- A percentage: comfyatmos.dll divides it by 100 for [water] glintSize.
		name = "COMFYATMOSPHERE_WATER_GLINT_SIZE",
		desc = "How wide the sun's and moons' reflections spread. 200 is twice as wide as 100.",
		type = "slider",
		cvar = "comfyWaterGlintSize",
		dependency = { "comfyWater", "1" },
		minval = 25,
		maxval = 400,
		step = 25,
		numberLabels = 1,
	},
	{
		-- A percentage: comfyatmos.dll divides it by 100 for [water] wake.
		name = "COMFYATMOSPHERE_WATER_WAKE",
		desc = "The wake behind anyone moving through the water. 0 is off.",
		type = "slider",
		cvar = "comfyWaterWake",
		dependency = { "comfyWater", "1" },
		minval = 0,
		maxval = 100,
		step = 5,
		numberLabels = 1,
	},
	{
		-- A percentage: comfyatmos.dll divides it by 100 for [water] rippleDepth.
		name = "COMFYATMOSPHERE_WATER_RIPPLE_DEPTH",
		desc = "How deep the rings round anyone standing still in the water look. 100 is as it was; their white line stays the same.",
		type = "slider",
		cvar = "comfyWaterRippleDepth",
		dependency = { "comfyWater", "1" },
		minval = 0,
		maxval = 400,
		step = 10,
		numberLabels = 1,
	},
	{
		-- A percentage: comfyatmos.dll divides it by 100 for [water] rippleDepthMoving.
		name = "COMFYATMOSPHERE_WATER_RIPPLE_MOVING",
		desc = "How deep the rings look that anyone walking or swimming leaves behind. 100 is as it was; their white line stays the same.",
		type = "slider",
		cvar = "comfyWaterRippleMoving",
		dependency = { "comfyWater", "1" },
		minval = 0,
		maxval = 400,
		step = 10,
		numberLabels = 1,
	},
	{
		-- A percentage: comfyatmos.dll divides it by 100 for [water] rippleSpread.
		name = "COMFYATMOSPHERE_WATER_RIPPLE_SPREAD",
		desc = "How large the rings round anyone standing still in the water grow. 100 is as it was.",
		type = "slider",
		cvar = "comfyWaterRippleSpread",
		dependency = { "comfyWater", "1" },
		minval = 10,
		maxval = 300,
		step = 10,
		numberLabels = 1,
	},
	{
		-- A percentage: comfyatmos.dll divides it by 100 for [water] rippleSpreadMoving.
		name = "COMFYATMOSPHERE_WATER_RIPPLE_SPREAD_MOVING",
		desc = "How large the rings grow that anyone walking or swimming leaves behind. 100 is as it was.",
		type = "slider",
		cvar = "comfyWaterRippleSpreadMoving",
		dependency = { "comfyWater", "1" },
		minval = 10,
		maxval = 300,
		step = 10,
		numberLabels = 1,
	},
	{
		-- A percentage: comfyatmos.dll divides it by 100 for [water] jumpRipple.
		name = "COMFYATMOSPHERE_WATER_JUMP_RIPPLE",
		desc = "How deep the ring is where anyone lands in the water from a jump or a fall. A harder landing makes a deeper one. 0 is none.",
		type = "slider",
		cvar = "comfyWaterJumpRipple",
		dependency = { "comfyWater", "1" },
		minval = 0,
		maxval = 600,
		step = 25,
		numberLabels = 1,
	},
	{
		-- A percentage: comfyatmos.dll divides it by 100 for [water] cover.
		name = "COMFYATMOSPHERE_WATER_COVER",
		desc = "How much the water hides a character standing in it. 0 shows the legs as clear as the sand beside them.",
		type = "slider",
		cvar = "comfyWaterCover",
		dependency = { "comfyWater", "1" },
		minval = 0,
		maxval = 100,
		step = 5,
		numberLabels = 1,
	},
	{
		-- Tenths of a yard: comfyatmos.dll divides it by 10 for [water] waveHeight.
		name = "COMFYATMOSPHERE_WAVE_HEIGHT",
		desc = "How tall the waves rise out on deep water, in tenths of a yard. They calm toward the shore. 0 is flat water.",
		type = "slider",
		cvar = "comfyWaveHeight",
		dependency = { "comfyWater", "1" },
		minval = 0,
		maxval = 30,
		step = 1,
		numberLabels = 1,
	},
	{
		-- A percentage: comfyatmos.dll divides it by 100 for [water] waveScale.
		name = "COMFYATMOSPHERE_WAVE_SIZE",
		desc = "How long the waves are, in percent. 200 is twice as long as 100.",
		type = "slider",
		cvar = "comfyWaveSize",
		dependency = { "comfyWater", "1" },
		minval = 50,
		maxval = 400,
		step = 25,
		numberLabels = 1,
	},
	{
		-- A percentage: comfyatmos.dll divides it by 100 for [sunshadows] sunlight.
		name = "COMFYATMOSPHERE_SUNLIGHT",
		desc = "Makes what the sun reaches brighter, by up to this many percent. 0 leaves it as the game draws it.",
		type = "slider",
		cvar = "comfySunlight",
		dependency = { "comfyVolume", "1" },
		minval = 0,
		maxval = 50,
		step = 5,
		numberLabels = 1,
	},
	{
		-- Percent: comfyatmos.dll divides by 100 for [sunshadows] shadeTint.
		name = "COMFYATMOSPHERE_SHADE_TINT",
		desc = "Shade takes the sky's cool blue instead of only going darker.",
		type = "slider",
		cvar = "comfyShadeTint",
		dependency = { "comfySunShadows", "1" },
		minval = 0,
		maxval = 100,
		step = 5,
		numberLabels = 1,
	},
	{
		-- Percent: comfyatmos.dll divides by 100 for [sunshadows] sunTint.
		name = "COMFYATMOSPHERE_SUN_TINT",
		desc = "Sunlit ground takes a warm colour.",
		type = "slider",
		cvar = "comfySunTint",
		dependency = { "comfySunShadows", "1" },
		minval = 0,
		maxval = 100,
		step = 5,
		numberLabels = 1,
	},
	{
		-- Three positions: 1024, 2048 and 4096 texels a side. The sun shadows use the volumetric light's
		-- shadow map, so they need it on.
		name = "COMFYATMOSPHERE_SHADOW_RESOLUTION",
		desc = "Higher gives sharper shadows and costs more frame rate. Needs Volumetric Light on. (Near shadow maps stay at least [shadow] nearMinSize in INI.)",
		type = "slider",
		cvar = "comfyShadowResolution",
		dependency = { "comfyVolume", "1" },
		minval = 1,
		maxval = 3,
		step = 1,
	},
	{
		name = "COMFYATMOSPHERE_SHADOW_SOFTNESS",
		desc = "How soft the edges of shadows are. 0 gives sharp edges; 1 uses the fast 4x4 soft-edge mode. Higher values cost more GPU time.",
		type = "slider",
		cvar = "comfyShadowSoftness",
		dependency = { "comfyVolume", "1" },
		minval = 0,
		maxval = 8,
		step = 1,
		numberLabels = 1,
	},
	{
		name = "COMFYATMOSPHERE_SHADOW_EVERY",
		desc = "The shadow map is drawn again every this many frames. 1 is every frame. Higher costs less frame rate, and the shadows of moving things lag further behind.",
		type = "slider",
		cvar = "comfyShadowEvery",
		dependency = { "comfyVolume", "1" },
		minval = 1,
		maxval = 8,
		step = 1,
		numberLabels = 1,
	},
	{
		-- Yards, [shadow] nearRange: the sharpest of the three shadow maps reaches this far either side of you.
		name = "COMFYATMOSPHERE_SHADOW_NEAR",
		desc = "How far around you, in yards, shadows have the sharpest edges. Higher reaches further, and the edges near you are coarser.",
		type = "slider",
		cvar = "comfyShadowNear",
		dependency = { "comfyVolume", "1" },
		minval = 16,
		maxval = 128,
		step = 8,
		numberLabels = 1,
	},
	{
		name = "COMFYATMOSPHERE_AO_ENABLED",
		desc = "Opt-in screen-space ambient occlusion in crevices and corners. Full-resolution depth pass (8-16 taps per pixel): GPU-heavy; off by default.",
		type = "checkbutton",
		cvar = "comfyAOEnabled",
		dependency = { "comfySunShadows", "1" },
	},
	{
		name = "COMFYATMOSPHERE_AO_STRENGTH",
		desc = "Darkening strength of screen-space ambient occlusion (percent).",
		type = "slider",
		cvar = "comfyAOStrength",
		dependency = { "comfyAOEnabled", "1" },
		minval = 0,
		maxval = 200,
		step = 5,
		numberLabels = 1,
	},
	{
		name = "COMFYATMOSPHERE_AO_RADIUS",
		desc = "Sampling radius in yards.",
		type = "slider",
		cvar = "comfyAORadius",
		dependency = { "comfyAOEnabled", "1" },
		minval = 0.2,
		maxval = 5.0,
		step = 0.1,
		numberLabels = 1,
	},
	{
		name = "COMFYATMOSPHERE_AO_BIAS",
		desc = "Angular bias to reduce self-occlusion artifacts on flat surfaces.",
		type = "slider",
		cvar = "comfyAOBias",
		dependency = { "comfyAOEnabled", "1" },
		minval = 0,
		maxval = 0.5,
		step = 0.01,
		numberLabels = 1,
	},
	{
		name = "COMFYATMOSPHERE_AO_DISTANCE",
		desc = "Maximum distance in yards where ambient occlusion fades out.",
		type = "slider",
		cvar = "comfyAODistance",
		dependency = { "comfyAOEnabled", "1" },
		minval = 5,
		maxval = 150,
		step = 5,
		numberLabels = 1,
	},
	{
		name = "COMFYATMOSPHERE_AO_QUALITY",
		desc = "Sample count: 1 = Low (8 taps), 2 = Medium (12 taps), 3 = High (16 taps).",
		type = "slider",
		cvar = "comfyAOQuality",
		dependency = { "comfyAOEnabled", "1" },
		minval = 1,
		maxval = 3,
		step = 1,
		numberLabels = 1,
	},
	{
		name = "COMFYATMOSPHERE_SHADOW_RANGE",
		desc = "How far away, in yards, world objects cast shadows into the far map. Shorter runs faster.",
		type = "slider",
		cvar = "comfyShadowRange",
		dependency = { "comfyVolume", "1" },
		minval = 100,
		maxval = 400,
		step = 25,
		numberLabels = 1,
	},
	{
		name = "COMFYATMOSPHERE_SHADOW_MID_RANGE",
		desc = "Middle shadow cascade distance in yards (0 = off). Lowering or turning off saves VRAM and shadow draw calls.",
		type = "slider",
		cvar = "comfyShadowMidRange",
		dependency = { "comfyVolume", "1" },
		minval = 0,
		maxval = 150,
		step = 10,
		numberLabels = 1,
	},
	{
		name = "COMFYATMOSPHERE_SHADOW_MIN_TRIANGLES",
		desc = "Models with fewer triangles stay out of the far shadow map past 60 yards. Higher culls small doodads and saves CPU/GPU time.",
		type = "slider",
		cvar = "comfyShadowMinTriangles",
		dependency = { "comfyVolume", "1" },
		minval = 0,
		maxval = 500,
		step = 50,
		numberLabels = 1,
	},
	{
		name = "COMFYATMOSPHERE_SHADOW_FAR_EVERY",
		desc = "Redraw the far shadow map on every Nth frame rebuild. Higher values save significant GPU replay time.",
		type = "slider",
		cvar = "comfyShadowFarEvery",
		dependency = { "comfyVolume", "1" },
		minval = 1,
		maxval = 6,
		step = 1,
		numberLabels = 1,
	},
	{
		name = "COMFYATMOSPHERE_SHADOW_MID_EVERY",
		desc = "Redraw the middle shadow cascade on every Nth frame rebuild (1 to 4). Higher values reduce shadow draw calls.",
		type = "slider",
		cvar = "comfyShadowMidEvery",
		dependency = { "comfyVolume", "1" },
		minval = 1,
		maxval = 4,
		step = 1,
		numberLabels = 1,
	},
	{
		name = "COMFYATMOSPHERE_SHADOW_TERRAIN_LEAVES",
		desc = "Enables soft terrain part-shade on mountains and ridgelines. Ticking off skips an entire terrain depth render pass for higher FPS.",
		type = "checkbutton",
		cvar = "comfyShadowTerrainLeaves",
		dependency = { "comfyVolume", "1" },
	},
	{
		name = "COMFYATMOSPHERE_SHADOW_HORIZON_DEPTH",
		desc = "Maximum distance in yards for far mountain ridgelines to cast shadows. Lower values cull distant background terrain triangles.",
		type = "slider",
		cvar = "comfyShadowHorizonDepth",
		dependency = { "comfyVolume", "1" },
		minval = 700,
		maxval = 1500,
		step = 100,
		numberLabels = 1,
	},
	{
		name = "COMFYATMOSPHERE_RAYS",
		desc = "Rays of light from the sun, through gaps in the trees and clouds.",
		type = "checkbutton",
		cvar = "comfyRays",
	},
	{
		name = "COMFYATMOSPHERE_RAYS_STRENGTH",
		desc = "How bright the rays are.",
		type = "slider",
		cvar = "comfyRaysStrength",
		dependency = { "comfyRays", "1" },
		minval = 0,
		maxval = 100,
		step = 5,
		numberLabels = 1,
	},
	{
		name = "COMFYATMOSPHERE_RAYS_SOFTEN",
		desc = "Higher blurs the light the rays come from, so they hold still behind leaves. Lower gives sharper rays.",
		type = "slider",
		cvar = "comfyRaysSoften",
		dependency = { "comfyRays", "1" },
		minval = 0,
		maxval = 16,
		step = 1,
		numberLabels = 1,
	},
	{
		-- A percentage: comfyatmos.dll divides it by 100 for [rays] smooth.
		name = "COMFYATMOSPHERE_RAYS_SMOOTH",
		desc = "Higher keeps more of the last frame, so the rays change more gently as you move. Too high leaves a trail when you turn quickly.",
		type = "slider",
		cvar = "comfyRaysSmooth",
		dependency = { "comfyRays", "1" },
		minval = 0,
		maxval = 90,
		step = 5,
		numberLabels = 1,
	},
	{
		name = "COMFYATMOSPHERE_RAYS_PASSES",
		desc = "Number of blur passes for sun rays (1 to 3). 1 or 2 runs faster on lower-end GPUs.",
		type = "slider",
		cvar = "comfyRaysPasses",
		dependency = { "comfyRays", "1" },
		minval = 1,
		maxval = 3,
		step = 1,
		numberLabels = 1,
	},
	{
		-- [night] enabled: one-click toggle preserving saved darkness/tint/rain sliders.
		name = "COMFYATMOSPHERE_NIGHT_DARKNESS_ON",
		desc = "Enable dynamic Darker Nights and moonlight tint. Off restores stock night colours while keeping your sliders.",
		type = "checkbutton",
		cvar = "comfyNightDarknessOn",
		dependency = { "comfyVolume", "1" },
	},
	{
		-- No dependency: it scales both the rays and the light.
		name = "COMFYATMOSPHERE_NIGHT_STRENGTH",
		desc = "Sun rays and volumetric light at night. 100 is as strong as by day. 0 is off.",
		type = "slider",
		cvar = "comfyNightStrength",
		minval = 0,
		maxval = 100,
		step = 5,
		numberLabels = 1,
	},
	{
		-- Percent: comfyatmos.dll divides by 100 for [night] darkness. It is drawn with the lamps, from the
		-- volumetric light's depth.
		name = "COMFYATMOSPHERE_NIGHT_DARKNESS",
		desc = "How much darker the world is at night (0-100%). Lamps still light the ground near them. Needs Volumetric Light and Darker Nights on.",
		type = "slider",
		cvar = "comfyNightDarkness",
		dependency = { "comfyVolume", "1", "comfyNightDarknessOn", "1" },
		minval = 0,
		maxval = 100,
		step = 5,
		numberLabels = 1,
	},
	{
		-- Percent: [night] sky share of night darkness and moonlight tint.
		name = "COMFYATMOSPHERE_NIGHT_SKY",
		desc = "Share of Night Darkness and moonlight applied to the sky, moons and stars. 0 keeps the bright night sky.",
		type = "slider",
		cvar = "comfyNightSky",
		dependency = { "comfyVolume", "1", "comfyNightDarknessOn", "1" },
		minval = 0,
		maxval = 100,
		step = 5,
		numberLabels = 1,
	},
	{
		-- Percent: comfyatmos.dll divides by 100 for [night] rain.
		name = "COMFYATMOSPHERE_RAIN_DARKNESS",
		desc = "How much darker again the night is during rain or storms, the sky too. Stacks with cloud Weather Cloud Darkening.",
		type = "slider",
		cvar = "comfyRainDarkness",
		dependency = { "comfyVolume", "1", "comfyNightDarknessOn", "1" },
		minval = 0,
		maxval = 100,
		step = 5,
		numberLabels = 1,
	},
	{
		-- [night] weatherCompat: include WeatherEffective() rain, snow, and sandstorms.
		name = "COMFYATMOSPHERE_NIGHT_WEATHER",
		desc = "Keep night darkness active during server-reported rain, snow and sandstorms (off uses drawn rain streaks only).",
		type = "checkbutton",
		cvar = "comfyNightWeatherCompat",
		dependency = { "comfyVolume", "1", "comfyNightDarknessOn", "1" },
	},
	{
		-- [night] indoors: apply Night Darkness inside buildings and caves too.
		name = "COMFYATMOSPHERE_NIGHT_INDOORS",
		desc = "Apply Darker Nights inside buildings and caves too. Off keeps interiors untouched.",
		type = "checkbutton",
		cvar = "comfyNightIndoors",
		dependency = { "comfyVolume", "1", "comfyNightDarknessOn", "1" },
	},
	{
		name = "COMFYATMOSPHERE_NIGHT_KEEP_SPELLS",
		desc = "Share of daytime spell brightness kept at night (0 keeps the old order; higher draws spell glows over shadows, fog shade, and Night Darkness). Mutually exclusive with Fog on Spells.",
		type = "slider",
		cvar = "comfyNightKeepSpells",
		isEnabled = function()
			local ok, v = pcall(GetCVar, "comfySpellFog");
			return not (ok and v == "1");
		end,
		disabledText = "Disabled: turn off Fog on Spells to use Spell Brightness at Night.",
		minval = 0,
		maxval = 100,
		step = 5,
		numberLabels = 1,
	},
	{
		-- Percent: [night] tint, toward [night] moonColor.
		name = "COMFYATMOSPHERE_MOONLIGHT",
		desc = "Intensity of the moonlight hue tint (0 only darkens). The RGB tint colour itself is [night] moonColor in comfyatmos.ini.",
		type = "slider",
		cvar = "comfyMoonlight",
		dependency = { "comfyVolume", "1", "comfyNightDarknessOn", "1" },
		minval = 0,
		maxval = 100,
		step = 5,
		numberLabels = 1,
	},
	{
		-- [night] dusk: hour the dusk transition starts.
		name = "COMFYATMOSPHERE_NIGHT_DUSK",
		desc = "In-game hour when the transition into night begins.",
		type = "slider",
		cvar = "comfyNightDusk",
		minval = 0,
		maxval = 24,
		step = 1,
		numberLabels = 1,
	},
	{
		-- [night] dawn: hour the dawn transition starts.
		name = "COMFYATMOSPHERE_NIGHT_DAWN",
		desc = "In-game hour when the transition back to day begins.",
		type = "slider",
		cvar = "comfyNightDawn",
		minval = 0,
		maxval = 24,
		step = 1,
		numberLabels = 1,
	},
	{
		-- [night] fade: transition duration in minutes (DLL divides by 60 for hours).
		name = "COMFYATMOSPHERE_NIGHT_FADE",
		desc = "Minutes for smooth dusk and dawn transitions.",
		type = "slider",
		cvar = "comfyNightFade",
		minval = 0,
		maxval = 360,
		step = 15,
		numberLabels = 1,
	},
	{
		-- [colour] enabled: off, the saturation pass does not run at all.
		name = "COMFYATMOSPHERE_COLOR",
		desc = "Day and night saturation. Off costs nothing.",
		type = "checkbutton",
		cvar = "comfyColor",
	},
	{
		-- Percent: [colour] day. The change to Night Saturation follows the game clock, as Night Darkness.
		name = "COMFYATMOSPHERE_DAY_SATURATION",
		desc = "How strong the colours are by day. 100 is the game's own. 0 is grey.",
		type = "slider",
		cvar = "comfyDaySaturation",
		dependency = { "comfyColor", "1" },
		minval = 0,
		maxval = 200,
		step = 5,
		numberLabels = 1,
	},
	{
		-- Percent: [colour] night.
		name = "COMFYATMOSPHERE_NIGHT_SATURATION",
		desc = "How strong the colours are at night. 100 is the game's own. 0 is grey. The change from day is slow, from dusk to full night.",
		type = "slider",
		cvar = "comfyNightSaturation",
		dependency = { "comfyColor", "1" },
		minval = 0,
		maxval = 200,
		step = 5,
		numberLabels = 1,
	},
	{
		-- Percent: [colour] gameGlow (gameglow.cpp). Not under Color Effects: it scales the game's own pass.
		name = "COMFYATMOSPHERE_GAME_GLOW",
		desc = "How strong the game's Full Screen Glow is. 100 is the game's own. 0 is none. Needs Full Screen Glow on.",
		type = "slider",
		cvar = "comfyGameGlow",
		dependency = { "ffxGlow", "1" },
		minval = 0,
		maxval = 200,
		step = 5,
		numberLabels = 1,
	},
	-- Display & Anti-Aliasing controls (AA + native hardware MSAA / Anisotropic / View Distance)
	{
		name = "COMFYATMOSPHERE_AA",
		desc = "Post-process anti-aliasing on the 3D world before UI draws (UI text stays crisp). Off, FXAA (fast), or SMAA (3-pass morphological, sharpest).",
		type = "slider",
		cvar = "comfyAA",
		minval = 0,
		maxval = 2,
		step = 1,
	},
	{
		name = "COMFYATMOSPHERE_AA_QUALITY",
		desc = "Edge search quality for FXAA and SMAA: Low, Medium, or High.",
		type = "slider",
		cvar = "comfyAAQuality",
		notDependency = { "comfyAA", "0" },
		minval = 1,
		maxval = 3,
		step = 1,
	},
	{
		name = "COMFYATMOSPHERE_SHARPEN",
		desc = "Contrast-adaptive sharpening (RCAS) for crisp textures alongside FXAA, SMAA, or MSAA. 0 is off.",
		type = "slider",
		cvar = "comfySharpen",
		minval = 0,
		maxval = 100,
		step = 5,
		numberLabels = 1,
	},
	{
		name = "COMFYATMOSPHERE_MSAA",
		desc = "Hardware Multisample Anti-Aliasing (SetMultisampleFormat): Off (1x), 2x, 4x, or 8x. Click Apply Video below to apply. Note: MSAA > 1x may disable depth-based effects on some drivers/macOS backends.",
		type = "slider",
		cvar = "gxMultisample",
		values = { 1, 2, 4, 8 },
		minval = 1,
		maxval = 4,
		step = 1,
		isEnabled = function()
			return ComfyAtmosphere_MsaaSupported();
		end,
	},
	{
		name = "COMFYATMOSPHERE_ANISO",
		desc = "Hardware Anisotropic Texture Filtering: 1x, 2x, 4x, 8x, or 16x. Keeps ground textures sharp at oblique angles. Click Apply below if needed.",
		type = "slider",
		cvar = "anisotropic",
		values = { 1, 2, 4, 8, 16 },
		minval = 1,
		maxval = 5,
		step = 1,
	},
	{
		name = "COMFYATMOSPHERE_TRILINEAR",
		desc = "Smooth mipmap transitions across ground and architecture.",
		type = "checkbutton",
		cvar = "trilinear",
	},
	{
		name = "COMFYATMOSPHERE_SPECULAR",
		desc = "Hardware specular highlights on armor, water, and terrain.",
		type = "checkbutton",
		cvar = "specular",
	},
	{
		name = "COMFYATMOSPHERE_FFX_GLOW",
		desc = "The game's built-in Full-Screen Glow post-process.",
		type = "checkbutton",
		cvar = "ffxGlow",
	},
	{
		name = "COMFYATMOSPHERE_FAR_CLIP",
		desc = "World view distance (farClip). Higher values show distant mountains and cities.",
		type = "slider",
		cvar = "farClip",
		minval = 177,
		maxval = 1277,
		step = 50,
		numberLabels = 1,
	},
	{
		name = "COMFYATMOSPHERE_WEATHER_DENSITY",
		desc = "Rain and snow particle density: Off, Low, Medium, or High.",
		type = "slider",
		cvar = "weatherDensity",
		minval = 0,
		maxval = 3,
		step = 1,
	},
	{
		name = "COMFYATMOSPHERE_APPLY_VIDEO",
		desc = "Restarts the graphics engine (RestartGx) so Hardware MSAA, Anisotropic Filtering, and Trilinear changes take effect immediately.",
		type = "button",
		cvar = "__applyVideo",
		onClick = function()
			ComfyAtmosphere_ApplyVideo();
		end,
	},
	{
		name = "COMFYATMOSPHERE_CLOUDS",
		desc = "Soft clouds that drift with the wind. Now and then one takes a shape. Every player in one place sees the same sky.",
		type = "checkbutton",
		cvar = "comfyClouds",
	},
	{
		-- Percent: comfyatmos.dll divides it by 100 for [clouds] cover.
		name = "COMFYATMOSPHERE_CLOUD_COVER",
		desc = "How much of the sky the clouds cover, in percent. Rain brings more.",
		type = "slider",
		cvar = "comfyCloudCover",
		dependency = { "comfyClouds", "1", "comfyCloudStyle", "0" },
		minval = 0,
		maxval = 100,
		step = 5,
		numberLabels = 1,
	},
	{
		-- Percent: [clouds] softness.
		name = "COMFYATMOSPHERE_CLOUD_SOFTNESS",
		desc = "How soft the clouds' edges are, in percent.",
		type = "slider",
		cvar = "comfyCloudSoftness",
		dependency = { "comfyClouds", "1", "comfyCloudStyle", "0" },
		minval = 5,
		maxval = 100,
		step = 5,
		numberLabels = 1,
	},
	{
		-- [clouds] puffiness, as a percentage.
		name = "COMFYATMOSPHERE_CLOUD_PUFFINESS",
		desc = "How much the clouds are round, puffy cumulus, in percent. 0 gives smooth sheets and streaks.",
		type = "slider",
		cvar = "comfyCloudPuffiness",
		dependency = { "comfyClouds", "1", "comfyCloudStyle", "0" },
		minval = 0,
		maxval = 100,
		step = 5,
		numberLabels = 1,
	},
	{
		-- [clouds] scale, yards.
		name = "COMFYATMOSPHERE_CLOUD_SCALE",
		desc = "How big the clouds are, in yards across their largest billows. Bigger makes fewer, larger clouds. While the slider moves, the clouds jump.",
		type = "slider",
		cvar = "comfyCloudScale",
		dependency = { "comfyClouds", "1", "comfyCloudStyle", "0" },
		minval = 1000,
		maxval = 8000,
		step = 100,
		numberLabels = 1,
	},
	{
		-- [clouds] layerSoftness, as a percentage.
		name = "COMFYATMOSPHERE_CLOUD_LAYER_SOFTNESS",
		desc = "How much of the clouds' fine detail is smoothed away, in percent. More gives big soft masses with fewer small bits; 0 is fine and broken.",
		type = "slider",
		cvar = "comfyCloudLayerSoftness",
		dependency = { "comfyClouds", "1", "comfyCloudStyle", "0" },
		minval = 0,
		maxval = 100,
		step = 5,
		numberLabels = 1,
	},
	{
		-- [clouds] reshape, as a percentage.
		name = "COMFYATMOSPHERE_CLOUD_RESHAPE",
		desc = "How much the clouds change shape and thin out as they drift, in percent. 0 keeps their shape as they move.",
		type = "slider",
		cvar = "comfyCloudReshape",
		dependency = { "comfyClouds", "1", "comfyCloudStyle", "0" },
		minval = 0,
		maxval = 100,
		step = 5,
		numberLabels = 1,
	},
	{
		-- [clouds] windSpeed, yards a second. Every player at one place must have the same to see the same sky.
		name = "COMFYATMOSPHERE_CLOUD_SPEED",
		desc = "How fast the clouds drift with the wind, in yards a second. While the slider moves, the clouds jump.",
		type = "slider",
		cvar = "comfyCloudSpeed",
		dependency = { "comfyClouds", "1", "comfyCloudStyle", "0" },
		minval = 0,
		maxval = 300,   -- 60 until 2026-10-11 (the owner: "a lot faster")
		step = 5,
		numberLabels = 1,
	},
	{
		-- [clouds] transitionTime, seconds.
		name = "COMFYATMOSPHERE_CLOUD_TRANSITION",
		desc = "How many seconds the clouds take to change between clear and rain, both ways. After twice this time the change is nearly done.",
		type = "slider",
		cvar = "comfyCloudTransition",
		dependency = { "comfyClouds", "1", "comfyCloudStyle", "0" },
		minval = 1,
		maxval = 60,
		step = 1,
		numberLabels = 1,
	},
	{
		-- [clouds] shapesOn: the shaped clouds at all; the sliders under it are theirs.
		name = "COMFYATMOSPHERE_CLOUD_SHAPES_ON",
		desc = "Now and then a cloud takes a shape: a kodo, a whale, a crab. It comes in over the horizon on the wind.",
		type = "checkbutton",
		cvar = "comfyCloudShapesOn",
		dependency = { "comfyClouds", "1" },
	},
	{
		-- [clouds] shapes: the percent chance for each patch of sky in each few minutes.
		name = "COMFYATMOSPHERE_CLOUD_SHAPES",
		desc = "How often a cloud takes a shape: a turtle, a kodo, a fish. 0 never.",
		type = "slider",
		cvar = "comfyCloudShapes",
		dependency = { "comfyClouds", "1", "comfyCloudShapesOn", "1" },
		minval = 0,
		maxval = 100,   -- 50 until 2026-10-11
		step = 1,
		numberLabels = 1,
	},
	{
		-- [clouds] shapeSize, shown as the whole width in yards (the setting is half of it).
		name = "COMFYATMOSPHERE_CLOUD_SHAPE_SIZE",
		desc = "How big a shaped cloud is, in yards across. Bigger shapes also come further apart.",
		type = "slider",
		cvar = "comfyCloudShapeSize",
		dependency = { "comfyClouds", "1", "comfyCloudShapesOn", "1" },
		minval = 1000,
		maxval = 6000,
		step = 100,
		numberLabels = 1,
	},
	{
		-- Percent: [clouds] erode.
		name = "COMFYATMOSPHERE_CLOUD_BILLOWS",
		desc = "How much the billows change a shaped cloud's outline, in percent. More makes a shape harder to see.",
		type = "slider",
		cvar = "comfyCloudShapeBillows",
		dependency = { "comfyClouds", "1", "comfyCloudShapesOn", "1" },
		minval = 0,
		maxval = 100,
		step = 5,
		numberLabels = 1,
	},
	{
		-- Percent: [clouds] clearing.
		name = "COMFYATMOSPHERE_CLOUD_CLEARING",
		desc = "How much the clouds are cleared round a shaped cloud, in percent, so it stands on its own. The gap follows the shape's outline, with a fluffy rim.",
		type = "slider",
		cvar = "comfyCloudClearing",
		dependency = { "comfyClouds", "1", "comfyCloudShapesOn", "1" },
		minval = 0,
		maxval = 100,
		step = 5,
		numberLabels = 1,
	},
	{
		-- [clouds] cutoutWidth, as a percentage.
		name = "COMFYATMOSPHERE_CLOUD_CUTOUT_WIDTH",
		desc = "How far the clear gap round a shaped cloud reaches out from its outline, in percent. 0 hugs the edge.",
		type = "slider",
		cvar = "comfyCloudCutoutWidth",
		dependency = { "comfyClouds", "1", "comfyCloudShapesOn", "1" },
		minval = 0,
		maxval = 100,
		step = 5,
		numberLabels = 1,
	},
	{
		name = "COMFYATMOSPHERE_CLOUD_STYLE",
		desc = "Choose textured Cumulus clouds (0), Stylized 3-Tone clouds (1), or Volumetric clouds (2).",
		type = "slider",
		cvar = "comfyCloudStyle",
		dependency = { "comfyClouds", "1" },
		minval = 0,
		maxval = 2,
		step = 1,
	},
	{
		name = "COMFYATMOSPHERE_CLOUD_DOME",
		desc = "Curves the cloud plane into a dome so clouds near the horizon look rounder instead of stretched flat, in percent.",
		type = "slider",
		cvar = "comfyCloudDome",
		dependency = { "comfyClouds", "1", "comfyCloudStyle", "0" },
		minval = 0,
		maxval = 100,
		step = 5,
		numberLabels = 1,
	},
	{
		name = "COMFYATMOSPHERE_CLOUD_CEL",
		desc = "Applies Breath of the Wild 3-tone painted cel shading bands to Cumulus clouds (always active in BotW 3-Tone style).",
		type = "checkbutton",
		cvar = "comfyCloudCelShading",
		dependency = { "comfyClouds", "1", "comfyCloudStyle", "0" },
	},
	{
		name = "COMFYATMOSPHERE_CLOUD_BAND_SOFT",
		desc = "Softness of the 3-tone cel shading bands, in percent. Lower gives crisper painted bands.",
		type = "slider",
		cvar = "comfyCloudBandSoftness",
		dependency = { "comfyClouds", "1", "comfyCloudStyle", "0", "comfyCloudCelShading", "1" },
		minval = 1,
		maxval = 30,
		step = 1,
		numberLabels = 1,
	},
	{
		name = "COMFYATMOSPHERE_CLOUD_RENDERSCALE",
		desc = "Offscreen render resolution scale for clouds, in percent. Lower cuts GPU shader cost. Available with MSAA off (after Apply Video).",
		type = "slider",
		cvar = "comfyCloudRenderScale",
		dependency = { "comfyClouds", "1" },
		isEnabled = function()
			if GetCurrentMultisampleFormat and GetMultisampleFormats then
				local curFmt = GetCurrentMultisampleFormat();
				if curFmt and curFmt >= 1 then
					local formats = { GetMultisampleFormats() };
					local samples = formats[(curFmt - 1) * 3 + 3];
					if samples then
						return samples <= 1;
					end
				end
			end
			return (tonumber(GetCVar("gxMultisample")) or 1) <= 1;
		end,
		minval = 25,
		maxval = 100,
		step = 5,
		numberLabels = 1,
	},
	{
		name = "COMFYATMOSPHERE_CLOUD_ZONE_PRESETS",
		desc = "Smoothly adapts cloud brightness, speed, and coverage per zone AreaId using [Preset:*] sections in comfyatmos.ini.",
		type = "checkbutton",
		cvar = "comfyCloudZonePresets",
		dependency = { "comfyClouds", "1" },
	},
	{
		name = "COMFYATMOSPHERE_CLOUD_DAY_TRANS",
		desc = "Makes clear daytime clouds softer and more translucent while keeping night and stormy clouds opaque, in percent.",
		type = "slider",
		cvar = "comfyCloudDayTrans",
		dependency = { "comfyClouds", "1", "comfyCloudStyle", "1", "comfyCloudDayEnabled", "1" },
		minval = 0,
		maxval = 90,
		step = 5,
		numberLabels = 1,
	},
	{
		name = "COMFYATMOSPHERE_CLOUD_RAIN_DARKEN",
		desc = "Brightness multiplier during rain, snow, or sandstorms in BotW 3-Tone mode, in percent. Lower makes storm clouds darker.",
		type = "slider",
		cvar = "comfyCloudRainDarken",
		dependency = { "comfyClouds", "1", "comfyCloudStyle", "1" },
		minval = 10,
		maxval = 100,
		step = 5,
		numberLabels = 1,
	},
	{
		name = "COMFYATMOSPHERE_CLOUD_TINT_MIX",
		desc = "How strongly BotW 3-Tone clouds tint toward the live sky gradient color, in percent.",
		type = "slider",
		cvar = "comfyCloudTintMix",
		dependency = { "comfyClouds", "1", "comfyCloudStyle", "1" },
		minval = 0,
		maxval = 150,
		step = 5,
		numberLabels = 1,
	},
	{
		name = "COMFYATMOSPHERE_CLOUD_EVOLVE",
		desc = "How fast BotW 3-Tone procedural clouds morph their shape over time, in percent. 0 drifts without deforming.",
		type = "slider",
		cvar = "comfyCloudEvolve",
		dependency = { "comfyClouds", "1", "comfyCloudStyle", "1" },
		minval = 0,
		maxval = 100,
		step = 2,
		numberLabels = 1,
	},
	{
		name = "COMFYATMOSPHERE_CLOUD_DETAIL",
		desc = "Weight of fine procedural noise octaves in BotW 3-Tone mode, in percent. Higher gives crisper edges and texture.",
		type = "slider",
		cvar = "comfyCloudDetail",
		dependency = { "comfyClouds", "1", "comfyCloudStyle", "1" },
		minval = 0,
		maxval = 300,
		step = 10,
		numberLabels = 1,
	},
	{
		name = "COMFYATMOSPHERE_CLOUD_L2",
		desc = "Enables a second, higher/smaller parallax cloud layer ([cloudsLayer2] in comfyatmos.ini).",
		type = "checkbutton",
		cvar = "comfyCloudLayer2",
		dependency = { "comfyClouds", "1", "comfyCloudStyle", "1" },
	},
	{
		name = "COMFYATMOSPHERE_CLOUD_L2_COVER",
		desc = "Sky coverage of Cloud Layer 2, in percent.",
		type = "slider",
		cvar = "comfyCloudLayer2Cover",
		dependency = { "comfyClouds", "1", "comfyCloudStyle", "1", "comfyCloudLayer2", "1" },
		minval = 0,
		maxval = 100,
		step = 5,
		numberLabels = 1,
	},
	{
		name = "COMFYATMOSPHERE_CLOUD_L3",
		desc = "Enables a third, fastest/closest parallax cloud layer ([cloudsLayer3] in comfyatmos.ini).",
		type = "checkbutton",
		cvar = "comfyCloudLayer3",
		dependency = { "comfyClouds", "1", "comfyCloudStyle", "1" },
	},
	{
		name = "COMFYATMOSPHERE_CLOUD_L3_COVER",
		desc = "Sky coverage of Cloud Layer 3, in percent.",
		type = "slider",
		cvar = "comfyCloudLayer3Cover",
		dependency = { "comfyClouds", "1", "comfyCloudStyle", "1", "comfyCloudLayer3", "1" },
		minval = 0,
		maxval = 100,
		step = 5,
		numberLabels = 1,
	},
	{
		name = "COMFYATMOSPHERE_GRASS",
		desc = "The grass sways in the wind and leans away from your character. Rocks, pebbles, shells and bones stay still.",
		type = "checkbutton",
		cvar = "comfyGrass",
	},
	{
		-- Percent: comfyatmos.dll divides it by 100 for [grass] scale. The parting does not follow it.
		name = "COMFYATMOSPHERE_GRASS_WIND",
		desc = "How strongly the wind sways the grass, in percent. 0 is still.",
		type = "slider",
		cvar = "comfyGrassWind",
		dependency = { "comfyGrass", "1" },
		minval = 0,
		maxval = 500,
		step = 10,
		numberLabels = 1,
	},
	{
		-- Tenths of a yard a second: [grass] speed.
		name = "COMFYATMOSPHERE_GRASS_SPEED",
		desc = "How fast the waves run through the grass, in tenths of a yard a second.",
		type = "slider",
		cvar = "comfyGrassSpeed",
		dependency = { "comfyGrass", "1" },
		minval = 0,
		maxval = 100,
		step = 5,
		numberLabels = 1,
	},
	{
		-- Yards: [grass] wavelength.
		name = "COMFYATMOSPHERE_GRASS_WAVE",
		desc = "Yards from one wave to the next. Small values sway small patches; large values make wide waves.",
		type = "slider",
		cvar = "comfyGrassWaveLength",
		dependency = { "comfyGrass", "1" },
		minval = 4,
		maxval = 60,
		step = 1,
		numberLabels = 1,
	},
	{
		-- Degrees: [grass] directionDeg.
		name = "COMFYATMOSPHERE_GRASS_WIND_DIR",
		desc = "Where the wind blows the grass, in degrees.",
		type = "slider",
		cvar = "comfyGrassWindDir",
		dependency = { "comfyGrass", "1" },
		minval = 0,
		maxval = 360,
		step = 15,
		numberLabels = 1,
	},
	{
		-- Percent of the first wave: [grass] lean.
		name = "COMFYATMOSPHERE_GRASS_LEAN",
		desc = "How far the grass leans down the wind all the time, in percent of its sway.",
		type = "slider",
		cvar = "comfyGrassLean",
		dependency = { "comfyGrass", "1" },
		minval = 0,
		maxval = 100,
		step = 5,
		numberLabels = 1,
	},
	{
		-- Percent: [grass] forceCenter.
		name = "COMFYATMOSPHERE_GRASS_PARTING",
		desc = "How far the grass leans away from your character (forceCenter), in percent. 0 is none. Master toggle is [grass] parting in INI.",
		type = "slider",
		cvar = "comfyGrassParting",
		dependency = { "comfyGrass", "1" },
		minval = 0,
		maxval = 150,
		step = 5,
		numberLabels = 1,
	},
	{
		-- Tenths of a yard: [grass] radius.
		name = "COMFYATMOSPHERE_GRASS_RADIUS",
		desc = "How far round your character the grass parts, in tenths of a yard.",
		type = "slider",
		cvar = "comfyGrassPartingRadius",
		dependency = { "comfyGrass", "1" },
		minval = 5,
		maxval = 60,
		step = 5,
		numberLabels = 1,
	},
	{
		-- The client's own frillDensity, not ours: it works without comfyatmos.dll and is saved by the client. The
		-- ComfyGrass addon put it under World Appearance until 2026-10-06. The client plants
		-- min(frillDensity * 64, 8192) models, so above 128 nothing changes.
		name = "COMFYATMOSPHERE_FOLIAGE_DENSITY",
		desc = "How much grass and ground clutter the world plants. Costs frame rate, not memory.",
		type = "slider",
		cvar = "frillDensity",
		minval = 8,
		maxval = 128,
		step = 8,
		numberLabels = 1,
	},
	{
		-- The panel cannot draw a dropdown, so each number is one view, named here and in comfyatmos.log.
		-- The list is kDebugViews in comfyatmos's cvars.cpp: keep the two in the same order.
		name = "COMFYATMOSPHERE_DEBUG_VIEW",
		desc = "For finding faults. Shows one stage of an effect instead of the game:\n"
			.. "0 off\n"
			.. "1 volumetric light: the glow alone\n"
			.. "2 volumetric light: share of each line in sun\n"
			.. "3 volumetric light: the shadow map\n"
			.. "4 volumetric light: the depth it reads\n"
			.. "5 sun shadows: the shade alone\n"
			.. "6 lamps: the glow alone\n"
			.. "7 lamps: the distance read\n"
			.. "8 lamps: the light on surfaces alone\n"
			.. "9 sun rays: the mask\n"
			.. "10 sun rays: the rays alone\n"
			.. "11 sun rays: the sky kept before the clouds\n"
			.. "12 fog: how much gets through (white = clear)\n"
			.. "13 fog: the sky's light on it alone\n"
			.. "14 fog: where mist collects (low ground, water)\n"
			.. "15 sun shadows: the bodies it finds\n"
			.. "16 water: as drawn, over what lies under it: magenta the far slice, orange untextured draws, cyan terrain past 80 yards\n"
			.. "17 water: the foam alone\n"
			.. "18 water: the wet sand alone\n"
			.. "19 water: what lies under it (red: the far terrain, blue: only sky behind)\n"
			.. "20 water: ripples (red, green) and the wake (blue)\n"
			.. "21 water: the game's own water drawn (red), other liquid (magenta), ours off\n"
			.. "22 water: the height over the water, in contours every 0.1 yards (green above, red below, blue the dry cells)\n"
			.. "23 water: the slope the swash uses (dark to bright up to 0.3, a line every 0.05)\n"
			.. "24 sun shadows: where the shade comes from (red solid, green leaves, blue hills)\n"
			.. "25 sun shadows: shade taken off behind a hill (red solid, green leaves, blue where the check runs)\n"
			.. "26 sun shadows: the hill check's depths (red the solid caster before the hill, green behind it, blue the point behind the hill)\n"
			.. "27 water: the drawn foam (white) over its age (red), the open water's foam (blue)\n"
			.. "28 sun shadows: the water it finds (blue: the water's depth over a bed, grey: none, so the shade falls on what the depth shows)\n"
			.. "29 water: the depth under it (0 to 256 yards, blue to red, a line at 1, 2, 4, 8 ... 256; hatched: the map's depth)\n"
			.. "30 grass: the bend (black still, white the tips; blue where it comes from the texture)\n"
			.. "31 clouds: the shapes (red), the layer (blue)\n"
			.. "32 water: each foam by its source (red the shore, green round objects, blue the wake, yellow open water, white the lip and the ripples)\n"
			.. "33 water: the game's rain splashes left out; its other particles red under the water, green above\n"
			.. "34 sun: dots where the effects take it: yellow the light, red the shadows' sun, blue the other moon, white the sky's own sprites\n"
			.. "35 water: what draws each pixel (grey our water, yellow the shore, red the bed bare under water, cyan foam, green glint, white not a number; dots in their own colour: none of ours)\n"
			.. "36 water: the waves (red the slope, full at 0.2; green the swell's height, half where flat, a yard up full; blue the whitecaps)\n"
			.. "37 water: the mix (red the reflection's share x5, green what gets through to the bed, blue the path under the surface, full at 10 yards)",
		type = "slider",
		cvar = "comfyDebugView",
		minval = 0,
		maxval = 37,
		step = 1,
		numberLabels = 1,
	},
};

-- pcall, because GetCVar raises an error for a CVar that does not exist.
local function HasCVar(name)
	local ok, value = pcall(GetCVar, name);
	return ok and value ~= nil;
end

local function DllLoaded()
	return HasCVar("comfyAtmosphere");
end

local function AddControls()
	if type(GameOptions) ~= "table" or not PIXEL_SHADERS then
		return false;
	end

	for _, category in ipairs(GameOptions) do
		if category.name == COMFYATMOSPHERE_CATEGORY then
			return true;    -- already present
		end
	end

	for index, category in ipairs(GameOptions) do
		if category.name == PIXEL_SHADERS and category.options then
			local options = {};
			for _, option in ipairs(ENTRIES) do
				if not option.values and option.type ~= "button" and HasCVar(option.cvar) then
					table.insert(options, option);
				end
			end
			table.insert(GameOptions, index + 1, { name = COMFYATMOSPHERE_CATEGORY, options = options });
			-- The panel draws its list of pages once, as it loads, which is before this.
			if OptionsFrame_UpdateCategories then
				OptionsFrame_UpdateCategories();
			end
			return true;
		end
	end

	return false;
end

local function Say(text)
	DEFAULT_CHAT_FRAME:AddMessage("|cff88cc88atmos|r: " .. text);
end

-- ---- the time of day (2026-10-07, from comfytime) --------------------------------------------------
--
-- The addon sends "<number> <verb> [value]" in comfyTimeSet: set <hour>, step <steps>, daynight, lock/local <0 or 1>. A new
-- number each time, so the same command twice runs twice; it starts from the clock, so a /reload does not repeat
-- the last number. comfyatmos.dll reads it every frame. It writes "<hour> <state>" into comfyTimeShown in place,
-- which needs the CVar to hold 16 characters, as comfyStats does. State: 0 the server's time ([time] enabled 0),
-- 1 locked, 2 an old comfytime.dll sets it, 3 the addresses did not check out, 4 the computer's local clock.

local TIME_LEN = 16;
local timeNumber = math.floor(GetTime() * 1000);

local function TimeSend(verb, value)
	if not HasCVar("comfyTimeSet") then
		Say("this comfyatmos.dll does not set the time of day.");
		return;
	end
	timeNumber = timeNumber + 1;
	SetCVar("comfyTimeSet", timeNumber .. " " .. verb .. (value and (" " .. value) or ""));
end

-- The hour shown and the state, or nil while the DLL has not written them yet.
local function TimeShown()
	if not HasCVar("comfyTimeShown") then
		return nil;
	end
	local raw = GetCVar("comfyTimeShown") or "";
	if string.len(raw) ~= TIME_LEN then
		-- The game saved it in Config.wtf, and it came back at another length, with no room.
		SetCVar("comfyTimeShown", string.rep(" ", TIME_LEN));
		return nil;
	end
	local _, _, hour, state = string.find(raw, "^%s*([%d%.]+)%s+(%d)");
	if not hour then
		return nil;
	end
	return tonumber(hour), tonumber(state);
end

local function TimeText(hour, live)
	local minutes = math.floor(hour * 60 + (live and 0 or 0.5));
	return string.format("%02d:%02d", math.mod(math.floor(minutes / 60), 24), math.mod(minutes, 60));
end

-- "0" and the server's hour, for Server time. The client counts on from the last hour written, so the DLL writes
-- this one back. GetGameTime gives the server's time also while ours shows.
local function TimeOff()
	local h, m = GetGameTime();
	return "0 " .. string.format("%.4f", h + m / 60);
end

-- A held key steps the time as Ctrl+PageUp does: one step at once, then after 0.35 s one every 0.03 s. With
-- runOnUp the binding gets "up" when the key is let go. A release can be lost (a window over the game), so the
-- repeat also ends after 15 s.
local timeHeld, timeHeldSince, timeLastStep = 0, 0, 0;
local timeRepeat = CreateFrame("Frame");
timeRepeat:Hide();
timeRepeat:SetScript("OnUpdate", function()
	local now = GetTime();
	if timeHeld == 0 or now - timeHeldSince > 15 then
		timeHeld = 0;
		this:Hide();
		return;
	end
	if now - timeHeldSince > 0.35 and now - timeLastStep >= 0.03 then
		TimeSend("step", timeHeld);
		timeLastStep = now;
	end
end);

function ComfyAtmosphere_TimeKey(direction, state)
	if state == "up" then
		if timeHeld == direction then
			timeHeld = 0;
		end
		return;
	end
	TimeSend("step", direction);
	if state == "down" then
		timeHeld, timeHeldSince, timeLastStep = direction, GetTime(), GetTime();
		timeRepeat:Show();
	end
end

function ComfyAtmosphere_DayNight()
	TimeSend("daynight");
end

-- The Time section of the settings window (2026-10-12; the debug panel had these until then). One choice of three:
-- the server's time, the computer's clock, or a fixed hour. The slider and the buttons move the fixed hour, and
-- are dimmed in the other two. The modes are the DLL's states (TimeShown).
local TIME_MODES = {
	{ "Server", "Server time", 0, "The time of day the server sends. All players see the same sky." },
	{ "Computer", "Computer time", 4, "The computer's clock, with its timezone and daylight saving. Only your client shows it." },
	{ "Fixed", "Fixed hour", 1, "The hour set with the slider below. It stays, also after a restart. Only your client shows it." },
};
local timeSection = nil;

local function TimeSectionRefresh()
	if not timeSection then
		return;
	end
	local hour, state = TimeShown();
	local text = timeSection.text;
	if not hour then
		text:SetText("Waiting for comfyatmos.dll");
	elseif state == 0 then
		local h, m = GetGameTime();
		text:SetText("Server time: " .. string.format("%02d:%02d", h, m));
	elseif state == 1 then
		text:SetText("Fixed hour: " .. TimeText(hour));
	elseif state == 4 then
		text:SetText("Computer time: " .. TimeText(hour, true));
	elseif state == 2 then
		text:SetText("comfytime.dll sets the time. Remove it");
	else
		text:SetText("Not set (another WoW.exe?). See the log");
	end
	for _, mode in ipairs(TIME_MODES) do
		getglobal("ComfyAtmosphereTime" .. mode[1]):SetChecked(state == mode[3]);
	end
	-- In the other modes the slider shows the saved hour, which Fixed hour brings back.
	local slider = ComfyAtmosphereTimeHour;
	if hour and not slider.dragging then
		slider.refreshing = true;
		slider:SetValue(hour);
		slider.refreshing = false;
	end
	local fixed = state == 1;
	slider:EnableMouse(fixed);
	slider:SetAlpha(fixed and 1 or 0.4);
	for _, name in ipairs({ "Earlier", "Later", "DayNight" }) do
		local button = getglobal("ComfyAtmosphereTime" .. name);
		if fixed then button:Enable(); else button:Disable(); end
	end
end

-- The section's controls in parent, from y down; returns the y under them.
local function TimeSectionBuild(parent, y, width, tab, controls)
	local text = parent:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall");
	text:SetPoint("TOPLEFT", parent, "TOPLEFT", 4, y - 4);
	text:SetWidth(width - 8);
	text:SetJustifyH("LEFT");
	y = y - 22;

	for _, mode in ipairs(TIME_MODES) do
		local box = CreateFrame("CheckButton", "ComfyAtmosphereTime" .. mode[1], parent, "UICheckButtonTemplate");
		box:SetWidth(26);
		box:SetHeight(26);
		box:SetPoint("TOPLEFT", parent, "TOPLEFT", 0, y);
		getglobal(box:GetName() .. "Text"):SetText(mode[2]);
		box.comfyMode = mode;
		box:SetScript("OnClick", function()
			local _, state = TimeShown();
			local m = this.comfyMode;
			if state ~= m[3] then
				if m[3] == 0 then
					TimeSend("lock", TimeOff());
				elseif m[3] == 1 then
					TimeSend("lock", "1");
				else
					TimeSend("local", "1");
				end
			end
			-- Ticked at once; the next refresh shows what the DLL did.
			for _, other in ipairs(TIME_MODES) do
				getglobal("ComfyAtmosphereTime" .. other[1]):SetChecked(other == m);
			end
		end);
		box:SetScript("OnEnter", function()
			GameTooltip:SetOwner(this, "ANCHOR_RIGHT");
			GameTooltip:SetText(this.comfyMode[2], 1, 1, 1);
			GameTooltip:AddLine(this.comfyMode[4], NORMAL_FONT_COLOR.r, NORMAL_FONT_COLOR.g, NORMAL_FONT_COLOR.b, 1);
			GameTooltip:Show();
		end);
		box:SetScript("OnLeave", function() GameTooltip:Hide(); end);
		if controls then
			table.insert(controls, {
				option = { name = mode[2], desc = mode[4], type = "checkbutton", isTimeControl = true },
				frame = box,
				home = parent,
				homeX = 0,
				homeY = y,
				dx = 0,
				dy = 0,
				height = 30,
				tab = tab,
			});
		end
		y = y - 30;
	end

	-- In quarter hours. The keys and the bindings move it too, so it follows the hour shown.
	local slider = CreateFrame("Slider", "ComfyAtmosphereTimeHour", parent, "OptionsSliderTemplate");
	slider:SetWidth(width - 16);
	slider:SetHeight(17);
	slider:SetPoint("TOPLEFT", parent, "TOPLEFT", 8, y - 16);
	slider:SetMinMaxValues(0, 24);
	slider:SetValueStep(0.25);
	ComfyAtmosphereTimeHourLow:SetText("0");
	ComfyAtmosphereTimeHourHigh:SetText("24");
	ComfyAtmosphereTimeHourText:SetText("Hour");
	slider:SetScript("OnMouseDown", function() this.dragging = true; end);
	slider:SetScript("OnMouseUp", function() this.dragging = false; end);
	slider:SetScript("OnValueChanged", function()
		if this.refreshing then
			return;
		end
		TimeSend("set", string.format("%.4f", this:GetValue()));
	end);
	if controls then
		table.insert(controls, {
			option = { name = "Hour", desc = "Fixed hour of day (0 to 24).", type = "slider", isTimeControl = true },
			frame = slider,
			home = parent,
			homeX = 0,
			homeY = y,
			dx = 8,
			dy = -16,
			height = 50,
			tab = tab,
		});
	end
	y = y - 50;

	-- A step either way ([time] step), and Day/Night.
	local function Button(name, label, w, x, onClick, desc)
		local b = CreateFrame("Button", "ComfyAtmosphereTime" .. name, parent, "UIPanelButtonTemplate");
		b:SetWidth(w);
		b:SetHeight(22);
		b:SetPoint("TOPLEFT", parent, "TOPLEFT", x, y);
		b:SetText(label);
		b:SetScript("OnClick", onClick);
		if controls then
			table.insert(controls, {
				option = { name = label, desc = desc, type = "button", isTimeControl = true },
				frame = b,
				home = parent,
				homeX = x,
				homeY = y,
				dx = 0,
				dy = 0,
				height = 28,
				tab = tab,
			});
		end
	end
	Button("Earlier", "<", 30, 4, function() TimeSend("step", -1); end, "Step the fixed hour earlier.");
	Button("Later", ">", 30, 38, function() TimeSend("step", 1); end, "Step the fixed hour later.");
	Button("DayNight", "Day/Night", 100, 72, function() TimeSend("daynight"); end, "Toggle between day and night hours.");
	y = y - 28;

	timeSection = { text = text };
	local wait = 0;
	parent:SetScript("OnUpdate", function()
		wait = wait - arg1;
		if wait > 0 then
			return;
		end
		wait = 0.1;
		TimeSectionRefresh();
	end);
	return y;
end
-- The end of the Time section.

-- The settings window, /atmos options (2026-09-30). The same controls as the Atmosphere page, from the same
-- ENTRIES, in a window of our own: a client with the old options panel (stock 1.12 and most servers other
-- than Turtle) has no page for them. It uses only what stock 1.12 has: the UIPanelScrollFrameTemplate,
-- UICheckButtonTemplate, OptionsSliderTemplate and UIPanelButtonTemplate templates, and Lua 5.0.
--
-- A control sets its CVar as it moves, as the page does, and comfyatmos.dll reads it at once. There is no
-- Cancel: close the window to keep the values. A control whose `dependency` is not met is greyed and does
-- not move.
--
-- The controls are in sections, one word each across the top, as the ComfyUI bank's filters; the chosen
-- one's controls show below (2026-10-01; until then one long list with each control indented under the one it
-- depends on; buttons along the top and then down the left made the window too wide). Atmosphere Effects, the
-- box for all of them, sits above the sections. A control no section names goes to the last section, so a new
-- one is never lost. Debug View is left out: the debug window has it.
-- Nature, Wind, Zones, Foliage, Land, Daylight, Volumetric Clouds & Natural Water controls (redux port).
-- All use pure Lua 5.0 and gate mutually exclusive systems via isEnabled + disabledText.
do
	local function addOpt(o)
		setglobal(o.name, o.label);
		if o.desc then
			setglobal(o.name .. "_DESC", o.desc);
		end
		table.insert(ENTRIES, {
			name = o.name,
			desc = o.desc,
			type = o.type,
			cvar = o.cvar,
			dependency = o.dependency,
			isEnabled = o.isEnabled,
			disabledText = o.disabledText,
			minval = o.minval,
			maxval = o.maxval,
			step = o.step,
			numberLabels = o.numberLabels,
		});
	end
	local reduxControls = {
		-- Fog / Lamps / Shadows additions
		{ name = "COMFYATMOSPHERE_SPELL_FOG", label = "Fog on Spells", desc = "Apply ground fog to additive spells, flames and smoke. Mutually exclusive with Spell Brightness at Night.", type = "checkbutton", cvar = "comfySpellFog", dependency = { "comfyMist", "1" },
		  isEnabled = function() local ok, v = pcall(GetCVar, "comfyNightKeepSpells"); return not (ok and (tonumber(v) or 0) > 0); end,
		  disabledText = "Disabled: set Spell Brightness at Night to 0 to use Fog on Spells." },
		{ name = "COMFYATMOSPHERE_LAMP_WALLS", label = "Lamp Wall Occlusion", desc = "Block lamp glow through solid walls using the 1-row occlusion pass.", type = "checkbutton", cvar = "comfyLampWalls", dependency = { "comfyLamps", "1" } },
		{ name = "COMFYATMOSPHERE_SHADOW_LOWEST", label = "Lowest Sun Angle", desc = "Minimum sun elevation floor for shadow projection (degrees).", type = "slider", cvar = "comfyShadowLowest", dependency = { "comfySunShadows", "1" }, minval = 0, maxval = 45, step = 1, numberLabels = 1 },
		-- Water additions
		{ name = "COMFYATMOSPHERE_NATURAL_WATER", label = "Natural Sea Waves", desc = "Physically-based animated ocean waves using a 3D wave texture.", type = "checkbutton", cvar = "comfyNaturalWater", dependency = { "comfyWater", "1" } },
		{ name = "COMFYATMOSPHERE_REAL_RIPPLES", label = "Real Wave Ripples", desc = "Live wave-equation ripples and wakes for moving bodies and ships.", type = "checkbutton", cvar = "comfyRealRipples", dependency = { "comfyWater", "1" } },
		{ name = "COMFYATMOSPHERE_UNDERWATER", label = "Underwater Look", desc = "Depth absorption haze and sunlight caustics when the camera is submerged.", type = "checkbutton", cvar = "comfyUnderwater", dependency = { "comfyWater", "1" } },
		{ name = "COMFYATMOSPHERE_UNDERWATER_STRENGTH", label = "Underwater Haze", desc = "Strength of the underwater tint and haze.", type = "slider", cvar = "comfyUnderwaterStrength", dependency = { "comfyWater", "1", "comfyUnderwater", "1" }, minval = 0, maxval = 200, step = 5, numberLabels = 1 },
		{ name = "COMFYATMOSPHERE_UNDERWATER_CAUSTICS", label = "Underwater Sunlight", desc = "Strength of shimmering underwater caustic light.", type = "slider", cvar = "comfyUnderwaterCaustics", dependency = { "comfyWater", "1", "comfyUnderwater", "1" }, minval = 0, maxval = 200, step = 5, numberLabels = 1 },
		-- Volumetric Clouds (style == 2)
		{ name = "COMFYATMOSPHERE_VOL_CLOUD_HEIGHT", label = "Cloud Height", desc = "Volumetric cloud layer thickness.", type = "slider", cvar = "comfyCloudHeight", dependency = { "comfyClouds", "1", "comfyCloudStyle", "2" }, minval = 30, maxval = 300, step = 5, numberLabels = 1 },
		{ name = "COMFYATMOSPHERE_VOL_CLOUD_SOLID", label = "Cloud Opacity", desc = "Volumetric cloud opacity.", type = "slider", cvar = "comfyCloudSolid", dependency = { "comfyClouds", "1", "comfyCloudStyle", "2" }, minval = 0, maxval = 100, step = 5, numberLabels = 1 },
		{ name = "COMFYATMOSPHERE_VOL_CLOUD_BRIGHT", label = "Cloud Brightness", desc = "Volumetric cloud brightness.", type = "slider", cvar = "comfyCloudBright", dependency = { "comfyClouds", "1", "comfyCloudStyle", "2" }, minval = 30, maxval = 200, step = 5, numberLabels = 1 },
		{ name = "COMFYATMOSPHERE_VOL_CLOUD_SHADING", label = "Cloud Shading", desc = "Volumetric cloud self-shading contrast.", type = "slider", cvar = "comfyCloudShading", dependency = { "comfyClouds", "1", "comfyCloudStyle", "2" }, minval = 20, maxval = 250, step = 5, numberLabels = 1 },
		{ name = "COMFYATMOSPHERE_VOL_CLOUD_SKYTINT", label = "Cloud Sky Tint", desc = "How strongly the sky tints volumetric clouds.", type = "slider", cvar = "comfyCloudSkyTint", dependency = { "comfyClouds", "1", "comfyCloudStyle", "2" }, minval = 0, maxval = 100, step = 5, numberLabels = 1 },
		{ name = "COMFYATMOSPHERE_VOL_CLOUD_GLOW", label = "Sun Glow", desc = "Forward-scattering sun glow through volumetric clouds.", type = "slider", cvar = "comfyCloudGlow", dependency = { "comfyClouds", "1", "comfyCloudStyle", "2" }, minval = 0, maxval = 300, step = 5, numberLabels = 1 },
		{ name = "COMFYATMOSPHERE_VOL_CLOUD_FINE", label = "Cloud Fine Detail", desc = "Fine wispy detail strength on volumetric clouds.", type = "slider", cvar = "comfyCloudFine", dependency = { "comfyClouds", "1", "comfyCloudStyle", "2" }, minval = 0, maxval = 200, step = 5, numberLabels = 1 },
		{ name = "COMFYATMOSPHERE_VOL_CLOUD_FADE", label = "Cloud Horizon Fade", desc = "Distance fade toward the horizon for volumetric clouds.", type = "slider", cvar = "comfyCloudFade", dependency = { "comfyClouds", "1", "comfyCloudStyle", "2" }, minval = 0, maxval = 400, step = 10, numberLabels = 1 },
		{ name = "COMFYATMOSPHERE_VOL_CLOUD_DAYCLEAR", label = "Cloud Day Transparency", desc = "Extra transparency on bright clear days.", type = "slider", cvar = "comfyCloudDayClear", dependency = { "comfyClouds", "1", "comfyCloudStyle", "2" }, minval = 0, maxval = 100, step = 5, numberLabels = 1 },
		{ name = "COMFYATMOSPHERE_VOL_CLOUD_STORM", label = "Cloud Storm Darkness", desc = "Darkening of volumetric clouds during storms.", type = "slider", cvar = "comfyCloudStorm", dependency = { "comfyClouds", "1", "comfyCloudStyle", "2" }, minval = 0, maxval = 200, step = 5, numberLabels = 1 },
		-- Climate & Wind
		{ name = "COMFYATMOSPHERE_CLIMATE", label = "Climate", desc = "Regional climate modulation across zones.", type = "checkbutton", cvar = "comfyClimate" },
		{ name = "COMFYATMOSPHERE_CLIMATE_STRENGTH", label = "Climate Strength", desc = "How strongly regional climate shifts effects.", type = "slider", cvar = "comfyClimateStrength", dependency = { "comfyClimate", "1" }, minval = 0, maxval = 200, step = 5, numberLabels = 1 },
		{ name = "COMFYATMOSPHERE_CLIMATE_COAST", label = "Land and Sea Wind", desc = "Shift coastal wind onshore by day and offshore by night.", type = "checkbutton", cvar = "comfyClimateCoast", dependency = { "comfyClimate", "1" } },
		{ name = "COMFYATMOSPHERE_WIND", label = "Shared Wind", desc = "Unified wind system driving foliage, clouds and climate.", type = "checkbutton", cvar = "comfyWind" },
		{ name = "COMFYATMOSPHERE_WIND_STRENGTH", label = "Wind Strength", desc = "Base wind speed percentage.", type = "slider", cvar = "comfyWindStrength", dependency = { "comfyWind", "1" }, minval = 0, maxval = 300, step = 5, numberLabels = 1 },
		{ name = "COMFYATMOSPHERE_WIND_GUSTS", label = "Wind Gusts", desc = "Gust variability strength.", type = "slider", cvar = "comfyWindGusts", dependency = { "comfyWind", "1" }, minval = 0, maxval = 100, step = 5, numberLabels = 1 },
		{ name = "COMFYATMOSPHERE_WIND_STORMS", label = "Storm Wind", desc = "Extra wind strength during rain and storms.", type = "checkbutton", cvar = "comfyWindStorms", dependency = { "comfyWind", "1" } },
		-- Zones
		{ name = "COMFYATMOSPHERE_ZONE_WATER", label = "Zone Water", desc = "Use per-zone water colour and clarity. Mutually exclusive with Split Sea / Lake Colours.", type = "checkbutton", cvar = "comfyZoneWater", dependency = { "comfyWater", "1" },
		  isEnabled = function() local ok, v = pcall(GetCVar, "comfyWaterSplit"); return not (ok and v == "1"); end,
		  disabledText = "Disabled: turn off Split Sea / Lake Colours to use Zone Water." },
		{ name = "COMFYATMOSPHERE_ZONE_WATER_STRENGTH", label = "Zone Water Strength", desc = "Blend strength of per-zone water colours.", type = "slider", cvar = "comfyZoneWaterStrength", dependency = { "comfyWater", "1", "comfyZoneWater", "1" }, minval = 0, maxval = 100, step = 5, numberLabels = 1 },
		{ name = "COMFYATMOSPHERE_ZONE_WAVES", label = "Zone Waves", desc = "Scale wave height per zone (calm ponds, rough coasts).", type = "checkbutton", cvar = "comfyZoneWaves", dependency = { "comfyWater", "1" } },
		{ name = "COMFYATMOSPHERE_ZONE_CLOUDS", label = "Zone Clouds", desc = "Adjust cloud cover, opacity and tint per zone.", type = "checkbutton", cvar = "comfyZoneClouds", dependency = { "comfyClouds", "1" } },
		{ name = "COMFYATMOSPHERE_ZONE_WIND", label = "Zone Wind", desc = "Scale shared wind per zone.", type = "checkbutton", cvar = "comfyZoneWind", dependency = { "comfyWind", "1" } },
		{ name = "COMFYATMOSPHERE_ZONE_GRADE", label = "Zone Colors", desc = "Subtle per-zone day/night colour tint and saturation.", type = "checkbutton", cvar = "comfyZoneGrade" },
		{ name = "COMFYATMOSPHERE_ZONE_GRADE_STRENGTH", label = "Zone Colors Strength", desc = "Strength of per-zone colour grading.", type = "slider", cvar = "comfyZoneGradeStrength", dependency = { "comfyZoneGrade", "1" }, minval = 0, maxval = 150, step = 5, numberLabels = 1 },
		-- Foliage
		{ name = "COMFYATMOSPHERE_TREES", label = "Swaying Trees", desc = "Animate trees, bushes and leaves with the shared wind.", type = "checkbutton", cvar = "comfyTrees" },
		{ name = "COMFYATMOSPHERE_TREE_SWAY", label = "Tree Sway", desc = "Tree bending strength.", type = "slider", cvar = "comfyTreeSway", dependency = { "comfyTrees", "1" }, minval = 0, maxval = 300, step = 5, numberLabels = 1 },
		{ name = "COMFYATMOSPHERE_BUSH_SWAY", label = "Bush Sway", desc = "Bush bending strength.", type = "slider", cvar = "comfyBushSway", dependency = { "comfyTrees", "1" }, minval = 0, maxval = 300, step = 5, numberLabels = 1 },
		{ name = "COMFYATMOSPHERE_LEAF_FLUTTER", label = "Leaf Flutter", desc = "Fine leaf flutter motion.", type = "slider", cvar = "comfyLeafFlutter", dependency = { "comfyTrees", "1" }, minval = 0, maxval = 300, step = 5, numberLabels = 1 },
		{ name = "COMFYATMOSPHERE_LEAF_CONTACT", label = "Leaves Give Way", desc = "Bushes and low leaves push aside as you walk through.", type = "slider", cvar = "comfyLeafContact", dependency = { "comfyTrees", "1" }, minval = 0, maxval = 200, step = 5, numberLabels = 1 },
		{ name = "COMFYATMOSPHERE_LEAVES", label = "Leafier Trees", desc = "Paint finer leaves filling gaps between branches.", type = "checkbutton", cvar = "comfyLeaves", dependency = { "comfyTrees", "1" } },
		{ name = "COMFYATMOSPHERE_LEAF_FILL", label = "Leaf Fill", desc = "How much of the leaf gaps are filled.", type = "slider", cvar = "comfyLeafFill", dependency = { "comfyTrees", "1", "comfyLeaves", "1" }, minval = 0, maxval = 100, step = 5, numberLabels = 1 },
		-- Land & Daylight
		{ name = "COMFYATMOSPHERE_CLOUD_SHADE", label = "Cloud Shadows", desc = "Project moving cloud shadows onto the terrain.", type = "checkbutton", cvar = "comfyCloudShade" },
		{ name = "COMFYATMOSPHERE_CLOUD_SHADE_STRENGTH", label = "Cloud Shadow Strength", desc = "Darkness of cloud shadows on land.", type = "slider", cvar = "comfyCloudShadeStrength", dependency = { "comfyCloudShade", "1" }, minval = 0, maxval = 80, step = 5, numberLabels = 1 },
		{ name = "COMFYATMOSPHERE_FAR_HAZE", label = "Far Haze", desc = "Aerial perspective haze blending distant low terrain into the horizon.", type = "checkbutton", cvar = "comfyFarHaze" },
		{ name = "COMFYATMOSPHERE_FAR_HAZE_STRENGTH", label = "Far Haze Strength", desc = "Density of distant terrain haze.", type = "slider", cvar = "comfyFarHazeStrength", dependency = { "comfyFarHaze", "1" }, minval = 0, maxval = 100, step = 5, numberLabels = 1 },
		{ name = "COMFYATMOSPHERE_WET_GROUND", label = "Wet Ground", desc = "Rain wets terrain with puddles and lamp reflections.", type = "checkbutton", cvar = "comfyWetGround" },
		{ name = "COMFYATMOSPHERE_WETNESS", label = "Wetness", desc = "How wet the ground gets in rain.", type = "slider", cvar = "comfyWetness", dependency = { "comfyWetGround", "1" }, minval = 0, maxval = 150, step = 5, numberLabels = 1 },
		{ name = "COMFYATMOSPHERE_PUDDLES", label = "Puddles", desc = "Coverage of rain puddles.", type = "slider", cvar = "comfyPuddles", dependency = { "comfyWetGround", "1" }, minval = 0, maxval = 100, step = 5, numberLabels = 1 },
		{ name = "COMFYATMOSPHERE_WET_LIGHTS", label = "Wet Reflections", desc = "Strength of lamp reflections in wet ground.", type = "slider", cvar = "comfyWetLights", dependency = { "comfyWetGround", "1" }, minval = 0, maxval = 300, step = 10, numberLabels = 1 },
		{ name = "COMFYATMOSPHERE_DAYLIGHT", label = "Daylight Indoors", desc = "Soft sky light entering rooms through doors and windows by day.", type = "checkbutton", cvar = "comfyDaylight" },
		{ name = "COMFYATMOSPHERE_DAYLIGHT_STRENGTH", label = "Daylight Strength", desc = "Brightness of indoor daylight.", type = "slider", cvar = "comfyDaylightStrength", dependency = { "comfyDaylight", "1" }, minval = 0, maxval = 200, step = 5, numberLabels = 1 },
	};
	for _, o in ipairs(reduxControls) do
		addOpt(o);
	end
end

local WINDOW_VALUE_TEXT = {
	comfyVolumeQuality = { "Low", "Medium", "High" },
	comfySpellQuality = { "Low", "Medium", "High" },
	comfyShadowResolution = { "1024", "2048", "4096" },
	comfyVolumeDownscale = { "Full", "Half", "Third", "Quarter" },
	comfyAA = { "Off", "FXAA", "SMAA" },
	comfyAAQuality = { "Low", "Medium", "High" },
	comfyCloudStyle = { "Cumulus", "Stylized (3-Tone)", "Volumetric" },
	gxMultisample = { "Off (1x)", "2x", "4x", "8x" },
	anisotropic = { "Off (1x)", "2x", "4x", "8x", "16x" },
	weatherDensity = { "Off", "Low", "Medium", "High" },
};

-- Sky #2 controls use the same units as comfyatmos.ini.
for _, setting in ipairs({
	{ "L1Scale", "Scale", "Higher values make the clouds smaller.", 0.1, 20, 0.05 },
	{ "L1Cover", "Coverage", "Fraction of the sky the layer covers.", 0, 1, 0.01 },
	{ "L1Opacity", "Opacity", "How solid the clouds appear.", 0, 2, 0.05 },
	{ "L1Softness", "Edge Softness", "Higher values soften the cloud edges.", 0.01, 0.5, 0.01 },
	{ "L1Horizon", "Horizon Fade", "How much the clouds fade toward the horizon.", 0, 1, 0.01 },
	{ "L1Dome", "Dome Curvature", "Higher values round the cloud dome.", 0, 2, 0.01 },
	{ "L1WindX", "Wind X", "Drift along the X axis in noise units per second.", -1, 1, 0.005 },
	{ "L1WindY", "Wind Y", "Drift along the Y axis in noise units per second.", -1, 1, 0.005 },
	{ "L1Speed", "Layer Speed", "Multiplies drift and shape evolution. 0 freezes this layer.", 0, 10, 0.01 },
	{ "L1Band", "Band Softness", "Lower values sharpen the cel-shading bands.", 0.005, 0.5, 0.005 },
	{ "L2Scale", "Scale", "Higher values make the clouds smaller.", 0.1, 20, 0.05, "comfyCloudLayer2", "1" },
	{ "L2Opacity", "Opacity", "How solid the clouds appear.", 0, 2, 0.05, "comfyCloudLayer2", "1" },
	{ "L2Softness", "Edge Softness", "Higher values soften the cloud edges.", 0.01, 0.5, 0.01, "comfyCloudLayer2", "1" },
	{ "L2Horizon", "Horizon Fade", "How much the clouds fade toward the horizon.", 0, 1, 0.01, "comfyCloudLayer2", "1" },
	{ "L2Dome", "Dome Curvature", "Higher values round the cloud dome.", 0, 2, 0.01, "comfyCloudLayer2", "1" },
	{ "L2WindX", "Wind X", "Drift along the X axis in noise units per second.", -1, 1, 0.005, "comfyCloudLayer2", "1" },
	{ "L2WindY", "Wind Y", "Drift along the Y axis in noise units per second.", -1, 1, 0.005, "comfyCloudLayer2", "1" },
	{ "L2Speed", "Layer Speed", "Multiplies drift and shape evolution. 0 freezes this layer.", 0, 10, 0.01, "comfyCloudLayer2", "1" },
	{ "L2Evolve", "Shape Evolution", "How much the layer changes shape as it moves.", 0, 5, 0.01, "comfyCloudLayer2", "1" },
	{ "L2Detail", "Fine Detail", "Weight of the finer cloud textures.", 0, 5, 0.1, "comfyCloudLayer2", "1" },
	{ "L2Band", "Band Softness", "Lower values sharpen the cel-shading bands.", 0.005, 0.5, 0.005, "comfyCloudLayer2", "1" },
	{ "L2RainCover", "Storm Coverage", "Cloud coverage during storms. Negative values inherit the main weather shift.", -1, 2, 0.01, "comfyCloudLayer2", "1" },
	{ "L2RainOpacity", "Storm Opacity", "Opacity during storms. Negative values inherit the main weather shift.", -1, 2, 0.05, "comfyCloudLayer2", "1" },
	{ "L3Scale", "Scale", "Higher values make the clouds smaller.", 0.1, 20, 0.05, "comfyCloudLayer3", "1" },
	{ "L3Opacity", "Opacity", "How solid the clouds appear.", 0, 2, 0.05, "comfyCloudLayer3", "1" },
	{ "L3Softness", "Edge Softness", "Higher values soften the cloud edges.", 0.01, 0.5, 0.01, "comfyCloudLayer3", "1" },
	{ "L3Horizon", "Horizon Fade", "How much the clouds fade toward the horizon.", 0, 1, 0.01, "comfyCloudLayer3", "1" },
	{ "L3Dome", "Dome Curvature", "Higher values round the cloud dome.", 0, 2, 0.01, "comfyCloudLayer3", "1" },
	{ "L3WindX", "Wind X", "Drift along the X axis in noise units per second.", -1, 1, 0.005, "comfyCloudLayer3", "1" },
	{ "L3WindY", "Wind Y", "Drift along the Y axis in noise units per second.", -1, 1, 0.005, "comfyCloudLayer3", "1" },
	{ "L3Speed", "Layer Speed", "Multiplies drift and shape evolution. 0 freezes this layer.", 0, 10, 0.01, "comfyCloudLayer3", "1" },
	{ "L3Evolve", "Shape Evolution", "How much the layer changes shape as it moves.", 0, 5, 0.01, "comfyCloudLayer3", "1" },
	{ "L3Detail", "Fine Detail", "Weight of the finer cloud textures.", 0, 5, 0.1, "comfyCloudLayer3", "1" },
	{ "L3Band", "Band Softness", "Lower values sharpen the cel-shading bands.", 0.005, 0.5, 0.005, "comfyCloudLayer3", "1" },
	{ "L3RainCover", "Storm Coverage", "Cloud coverage during storms. Negative values inherit the main weather shift.", -1, 2, 0.01, "comfyCloudLayer3", "1" },
	{ "L3RainOpacity", "Storm Opacity", "Opacity during storms. Negative values inherit the main weather shift.", -1, 2, 0.05, "comfyCloudLayer3", "1" },
	{ "Sky2ShapeWind", "Shaped Cloud Speed", "Drift of shaped clouds over Stylized clouds in yards per second.", 0, 500, 1, "comfyCloudShapesOn", "1" },
	{ "Sky2Speed", "Global Cloud Speed", "Multiplies the movement and shape evolution of every Stylized layer. 0 freezes all layers.", 0, 10, 0.01 },
	{ "SunAzimuth", "Sun Azimuth", "Horizontal lighting direction when Follow Game Sun is off.", 0, 360, 1, "comfyCloudDynamicSun", "0" },
	{ "SunElevation", "Sun Elevation", "Lighting height when Follow Game Sun is off.", -90, 90, 1, "comfyCloudDynamicSun", "0" },
	{ "NightBrightness", "Night Brightness", "Cloud brightness at night.", 0, 1, 0.01 },
	{ "ColorGain", "Color Gain", "Color multiplier for cloud vertex, texture factor, and material colors.", 0, 4, 0.05 },
	{ "MinLit", "Minimum Brightness", "Minimum brightness for sampled cloud colors.", 0, 1, 0.01 },
	{ "RainCover", "Storm Coverage", "Target coverage during storms.", 0, 2, 0.01 },
	{ "RainOpacity", "Storm Opacity", "Target opacity during storms.", 0, 2, 0.05 },
	{ "RainBlend", "Storm Blend Speed", "How quickly the clouds transition into and out of storms.", 0.01, 5, 0.01 },
	{ "WeatherThreshold", "Weather Threshold", "Minimum reported weather intensity for storm clouds.", 0, 1, 0.01 },
}) do
    local dependency = { "comfyClouds", "1", "comfyCloudStyle", "1" };
    if setting[7] then
        table.insert(dependency, setting[7]);
        table.insert(dependency, setting[8]);
    end
    local globalName = "COMFYATMOSPHERE_CLOUD_" .. string.upper(setting[1]);
    setglobal(globalName, setting[2]);
    table.insert(ENTRIES, {
        cvar = "comfyCloud" .. setting[1], name = globalName, desc = setting[3],
        notDependency = setting[1] == "ColorGain" and {
            "comfyCloudColorSource", "0", "comfyCloudColorSource", "1",
            "comfyCloudColorSource", "5", "comfyCloudColorSource", "6",
        } or nil,
        type = "slider", minval = setting[4], maxval = setting[5], step = setting[6],
        dependency = dependency,
    });
end
for _, setting in ipairs({
    { "HideOriginal", "Hide Original Clouds", "Hide the game's clouds while atmosphere effects are enabled." },
    { "DynamicSun", "Follow Game Sun", "Use the game's sun direction for Stylized lighting." },
    { "DayEnabled", "Clear-Day Transparency", "Make Stylized clouds more transparent during clear days." },
}) do
    local globalName = "COMFYATMOSPHERE_CLOUD_" .. string.upper(setting[1]);
    setglobal(globalName, setting[2]);
    table.insert(ENTRIES, {
        cvar = "comfyCloud" .. setting[1], name = globalName, desc = setting[3], type = "checkbutton",
        dependency = setting[1] ~= "HideOriginal" and { "comfyClouds", "1", "comfyCloudStyle", "1" } or { "comfyClouds", "1" },
    });
end

COMFYATMOSPHERE_CLOUD_COLORSOURCE = "Color Source";
table.insert(ENTRIES, {
    cvar = "comfyCloudColorSource", name = "COMFYATMOSPHERE_CLOUD_COLORSOURCE",
    desc = "Choose where Stylized mode gets its cloud colors.",
    type = "slider", minval = 0, maxval = 6, step = 1,
    dependency = { "comfyClouds", "1", "comfyCloudStyle", "1" },
});
WINDOW_VALUE_TEXT.comfyCloudColorSource = {
    "Fixed", "Screen", "Cloud Vertices", "Texture Factor", "Material", "Sky Gradient", "Game Lighting",
};

local CLOUD_SHARED = { "comfyClouds", "comfyCloudStyle", "comfyCloudHideOriginal", "comfyCloudRenderScale" };
local CLOUD_GROUPS = {
	{ title = "Cumulus", controls = { "comfyCloudSpeed", "comfyCloudCover", "comfyCloudSoftness", "comfyCloudDome",
	  "comfyCloudCelShading", "comfyCloudBandSoftness", "comfyCloudPuffiness", "comfyCloudScale",
	  "comfyCloudLayerSoftness", "comfyCloudReshape", "comfyCloudTransition" }, style = "0" },
	{ title = "Base Layer", controls = { "comfyCloudSky2Speed", "comfyCloudL1Scale", "comfyCloudL1Cover", "comfyCloudL1Opacity",
	  "comfyCloudL1Softness", "comfyCloudL1Horizon", "comfyCloudL1Dome", "comfyCloudL1WindX",
	  "comfyCloudL1WindY", "comfyCloudL1Speed", "comfyCloudEvolve", "comfyCloudDetail",
	  "comfyCloudL1Band" }, style = "1" },
	{ title = "Lighting", controls = { "comfyCloudColorSource", "comfyCloudDynamicSun", "comfyCloudSunAzimuth", "comfyCloudSunElevation",
	  "comfyCloudNightBrightness", "comfyCloudTintMix", "comfyCloudColorGain", "comfyCloudMinLit" }, style = "1" },
	{ title = "Weather", controls = { "comfyCloudRainCover", "comfyCloudRainOpacity", "comfyCloudRainDarken", "comfyCloudRainBlend",
	  "comfyCloudWeatherThreshold", "comfyCloudDayEnabled", "comfyCloudDayTrans" }, style = "1" },
	{ title = "Shaped Clouds", controls = { "comfyCloudShapesOn", "comfyCloudShapes", "comfyCloudShapeSize", "comfyCloudShapeBillows",
	  "comfyCloudClearing", "comfyCloudCutoutWidth" } },
	{ title = "Zone Presets", controls = { "comfyCloudZonePresets" } },
	{ title = "Volumetric", style = "2", controls = {
	  "comfyCloudHeight", "comfyCloudSolid", "comfyCloudBright", "comfyCloudShading",
	  "comfyCloudSkyTint", "comfyCloudGlow", "comfyCloudFine", "comfyCloudFade",
	  "comfyCloudDayClear", "comfyCloudStorm" } },
};
local CLOUD_LAYERS = {
	{ "comfyCloudLayer2", "comfyCloudL2Scale", "comfyCloudLayer2Cover", "comfyCloudL2Opacity",
	  "comfyCloudL2Softness", "comfyCloudL2Horizon", "comfyCloudL2Dome", "comfyCloudL2WindX",
	  "comfyCloudL2WindY", "comfyCloudL2Speed", "comfyCloudL2Evolve", "comfyCloudL2Detail",
	  "comfyCloudL2Band", "comfyCloudL2RainCover", "comfyCloudL2RainOpacity" },
	{ "comfyCloudLayer3", "comfyCloudL3Scale", "comfyCloudLayer3Cover", "comfyCloudL3Opacity",
	  "comfyCloudL3Softness", "comfyCloudL3Horizon", "comfyCloudL3Dome", "comfyCloudL3WindX",
	  "comfyCloudL3WindY", "comfyCloudL3Speed", "comfyCloudL3Evolve", "comfyCloudL3Detail",
	  "comfyCloudL3Band", "comfyCloudL3RainCover", "comfyCloudL3RainOpacity" },
};

local WINDOW_SECTIONS = {
	{ "Presets", {} },  -- controls of its own (PresetsSectionBuild), synced with the tabs below
	{ "Display", { "comfyAA", "comfyAAQuality", "comfySharpen", "gxMultisample", "anisotropic",
	               "trilinear", "specular", "ffxGlow", "farClip", "weatherDensity", "__applyVideo" } },
	{ "Light", { "comfyVolume", "comfyVolumeStrength", "comfyTyndall", "comfyVolumeQuality", "comfyVolumeSteps", "comfyVolumeDownscale",
	             "comfyVolumeBlur", "comfyVolumeOcclusion", "comfyVolumeSmooth", "comfyVolumeLeafShade",
	             "comfyVolumeDensity", "comfyVolumeDistance", "comfyVolumeDirection" } },
	{ "Fog", { "comfyMist", "comfySpellFog", "comfyMistDensity", "comfyMistHeight", "comfyMistBrightness", "comfyMistSun", "comfyMistToward", "comfyMistHorizon",
	           "comfyMistReach", "comfyMistSky", "comfyMistPatches", "comfyMistLow", "comfyMistWater",
	           "comfyMistMorning", "comfyMistLamps", "comfyMistWind", "comfyMistWindDir" } },
	{ "Lamps", { "comfyLamps", "comfyLampWalls", "comfyLampGlow", "comfyLampDistance", "comfyLampMaxLights", "comfyLampMaxDistance", "comfyLanternLight", "comfyTorchLight", "comfyBrazierLight", "comfyCampfireLight", "comfyCarriedLight", "comfyTerrainLights",
	             "comfyIndoorLamps", "comfyLampsDay", "comfyHeadlights", "comfyHeadlightStrength", "comfyHeadlightAir", "comfyHeadlightLength", "comfyHeadlightAngle", "comfyLighthouses", "comfyLighthouseBeam", "comfyLighthouseBeacon", "comfyLighthouseLength", "comfyLighthouseDistance", "comfyLighthouseWidth", "comfyLighthouseSpread", "comfyLighthouseSpeed", "comfyLighthouseTwoBeams", "comfyLighthouseGlint", "comfyLighthouseFace", "comfyLighthouseFaceTilt", "comfyLighthouseFaceSoft", "comfyLighthouseWaterWidth" } },
	{ "Spells", { "comfySpells", "comfySpellQuality", "comfySpellIntensity", "comfySpellRadius", "comfySpellMaxLights", "comfySpellCasting", "comfySpellProjectiles", "comfySpellTotems", "comfySpellAuras", "comfySpellIncludeBuffs", "comfySpellAirGlow", "comfySpellSurface", "comfySpellWeaponEnchants", "comfySpellGroundAoe" } },
	{ "Shadows", { "comfySunShadows", "comfySunShadowsWorld", "comfySunShadowsTerrain", "comfySunShadowsBuildings", "comfySunShadowsTrees", "comfySunShadowsDoodads", "comfySunShadowsUnits", "comfyShadowLock",
	               "comfyShadowTilt", "comfyShadowRiseFrom", "comfyShadowHighest", "comfyShadowLowest", "comfySunShadowStrength", "comfySunShadowsNight",
	               "comfySunShadowsUnitStrength", "comfyGameTerrainShadows", "comfySunShadowsBody", "comfyShadowOnWater", "comfySunGlide", "comfyTreeShade", "comfyFoliageShadeSize", "comfyFoliageShadeEdge", "comfyFoliageSelfShade", "comfyFoliageCreatureShadow", "comfySunlight", "comfyShadeTint",
	               "comfySunTint", "comfyShadowResolution", "comfyShadowSoftness", "comfyShadowEvery",
	               "comfyShadowNear", "comfyShadowRange", "comfyShadowMidRange", "comfyShadowMinTriangles", "comfyShadowFarEvery",
	               "comfyAOEnabled", "comfyAOStrength", "comfyAORadius", "comfyAOBias", "comfyAODistance", "comfyAOQuality",
	               "comfyShadowMidEvery", "comfyShadowTerrainLeaves", "comfyShadowHorizonDepth" } },
	{ "Sky", { "comfyRays", "comfyRaysStrength", "comfyRaysSoften", "comfyRaysSmooth", "comfyRaysPasses" } },
	{ "Night", { "comfyNightDarknessOn", "comfyNightDarkness", "comfyMoonlight", "comfyNightSky",
	             "comfyRainDarkness", "comfyNightWeatherCompat", "comfyNightIndoors", "comfyNightKeepSpells",
	             "comfyNightStrength", "comfyNightDusk", "comfyNightDawn", "comfyNightFade" } },
	{ "Clouds", {} },
	{ "Nature", { "comfyClimate", "comfyClimateStrength", "comfyClimateCoast",
	              "comfyWind", "comfyWindStrength", "comfyWindGusts", "comfyWindStorms",
	              "comfyZoneWater", "comfyZoneWaterStrength", "comfyZoneWaves", "comfyZoneClouds", "comfyZoneWind", "comfyZoneGrade", "comfyZoneGradeStrength",
	              "comfyTrees", "comfyTreeSway", "comfyBushSway", "comfyLeafFlutter", "comfyLeafContact", "comfyLeaves", "comfyLeafFill",
	              "comfyCloudShade", "comfyCloudShadeStrength", "comfyFarHaze", "comfyFarHazeStrength",
	              "comfyWetGround", "comfyWetness", "comfyPuddles", "comfyWetLights",
	              "comfyDaylight", "comfyDaylightStrength" } },
	{ "Color", { "comfyColor", "comfyDaySaturation", "comfyNightSaturation", "comfyGameGlow" } },
	{ "Grass", { "comfyGrass", "comfyGrassWind", "comfyGrassSpeed", "comfyGrassWaveLength", "comfyGrassWindDir",
	             "comfyGrassLean", "comfyGrassParting", "comfyGrassPartingRadius", "frillDensity" } },
	{ "Water", { "comfyWater", "comfyNaturalWater", "comfyRealRipples", "comfyUnderwater", "comfyUnderwaterStrength", "comfyUnderwaterCaustics",
	             "comfyWaterZoneSaturation", "comfyWaterSplit", "comfyWaterSeaR", "comfyWaterSeaG", "comfyWaterSeaB", "comfyWaterLakeR", "comfyWaterLakeG", "comfyWaterLakeB", "comfyWaterSunset", "comfyWaterBright", "comfyWaterClarity", "comfyWaterReflect", "comfyWaterObjects", "comfyWaterObjectsReach", "comfyWaterBend", "comfyWaterCover", "comfyWaterFoam", "comfyWaterFoamDrawn", "comfyWaterFoamSize", "comfyWaterFoamReach", "comfyWaterFoamEdge", "comfyWaterWakeFoam", "comfyWaterShipWake", "comfyWaterShipForward", "comfyWaterShipDepth", "comfyWaterLakeSwash", "comfyWaterLakeFoam", "comfyWaterLakeWaves", "comfyWaterRain", "comfyWaterObjectFoam", "comfyWaterObjectFoamWidth", "comfyWaterOpenFoam", "comfyWaterOpenFoamAmount", "comfyWaterSwash", "comfyWaterSwashHeight", "comfyWaterSwashLength", "comfyWaterSwashSpeed", "comfyWaterWetSand", "comfyWaterWetSandDistance", "comfyWaterWake", "comfyWaterRippleDepth", "comfyWaterRippleMoving", "comfyWaterRippleSpread", "comfyWaterRippleSpreadMoving", "comfyWaterJumpRipple",
	             "comfyWaterEdge", "comfyWaterEdgeWidth",
	             "comfyWaterGlint", "comfyWaterMoonGlint", "comfyWaterGlintSize",
	             "comfyWaveHeight",
	             "comfyWaveSize" } },
	{ "Time", {} },     -- controls of its own (TimeSectionBuild), not CVars
};
local WINDOW_MASTER = "comfyAtmosphere";
-- Left out of this window: Debug View has the debug window (/atmos debug, the Debug button below).
local WINDOW_LEFT_OUT = { comfyDebugView = true };
-- Resizable settings window (no0bi1 eadaf36): size persisted in ComfyAtmosphereDB.
local WINDOW_WIDTH = 290;
local WINDOW_HEIGHT = 560;
local WINDOW_MIN_WIDTH, WINDOW_MIN_HEIGHT = 246, 360;
local WINDOW_MAX_WIDTH, WINDOW_MAX_HEIGHT = 560, 1000;
local CONTENT_MARGIN = 48;
local CONTENT_WIDTH = WINDOW_WIDTH - CONTENT_MARGIN;
local CHIP_HEIGHT = 20;     -- a section's word, as the ComfyUI bank's filters
local CHIP_GAP = 0;

local window = nil;
local windowControls = {};
local windowRefreshing = false;
local refreshCloudLayout;
local WindowRefresh;
local pendingMsaaFormatIndex = nil;
local msaaFormatSeeded = false;

local VIDEO_RESTART_CVARS = {
	gxMultisample = true,
	anisotropic = true,
	trilinear = true,
	specular = true,
};

local function GetSupportedMsaaList()
	local list = {};
	if not GetMultisampleFormats then
		return list;
	end
	local formats = { GetMultisampleFormats() };
	local n = table.getn(formats);
	local okColor, colorVal = pcall(GetCVar, "gxColorBits");
	local okDepth, depthVal = pcall(GetCVar, "gxDepthBits");
	local targetColor = (okColor and tonumber(colorVal)) or 24;
	local targetDepth = (okDepth and tonumber(depthVal)) or 24;
	local bySamples = {};
	local i = 1;
	local fmtIdx = 1;
	while i + 2 <= n do
		local cBits = formats[i];
		local dBits = formats[i + 1];
		local samples = formats[i + 2];
		if samples and samples >= 1 then
			local exact = (cBits == targetColor and dBits == targetDepth);
			local prev = bySamples[samples];
			if not prev or (exact and not prev.exact) then
				bySamples[samples] = { samples = samples, formatIndex = fmtIdx, exact = exact };
			end
		end
		i = i + 3;
		fmtIdx = fmtIdx + 1;
	end
	for _, entry in pairs(bySamples) do
		table.insert(list, entry);
	end
	table.sort(list, function(a, b) return a.samples < b.samples; end);
	return list;
end

local function ResetMsaaToValue(value)
	pendingMsaaFormatIndex = nil;
	local targetSamples = tonumber(value);
	if targetSamples == 0 then
		targetSamples = 1;
	end
	local matched = false;
	if targetSamples then
		local list = GetSupportedMsaaList();
		for _, entry in ipairs(list) do
			if entry.samples == targetSamples then
				pendingMsaaFormatIndex = entry.formatIndex;
				msaaFormatSeeded = true;
				matched = true;
				break;
			end
		end
	end
	if not matched then
		msaaFormatSeeded = false;
	end
	SetCVar("gxMultisample", value);
end

function ComfyAtmosphere_MsaaSupported()
	return GetMultisampleFormats ~= nil and table.getn(GetSupportedMsaaList()) > 1;
end

-- Coordinate RestartGx with comfyatmos.dll via comfyGxPrepare / comfyGxReady<serial> handshake
-- (paokkerkir 80f28ce) while preserving deferred MSAA apply.
do
	local restart = RestartGx;
	local gxFrame = CreateFrame("Frame");
	gxFrame:Hide();
	local serial = 0;
	local waiting = nil;
	local waited = 0;
	local applying = false;

	local function schedule(action)
		if applying or waiting then
			return;
		end
		if not HasCVar("comfyGxPrepare") then
			applying = true;
			local ok, err = pcall(action);
			applying = false;
			if not ok then
				error(err);
			end
			return;
		end
		repeat
			serial = serial + 1;
			if serial > 1000000 then
				serial = 1;
			end
		until not HasCVar("comfyGxReady" .. serial);
		SetCVar("comfyGxPrepare", tostring(serial));
		waiting = { serial = serial, action = action };
		waited = 0;
		gxFrame:Show();
	end

	gxFrame:SetScript("OnUpdate", function()
		if not waiting then
			gxFrame:Hide();
			return;
		end
		waited = waited + (arg1 or 0);
		local ready = HasCVar("comfyGxReady" .. waiting.serial);
		if not ready and waited < 2.0 then
			return;
		end
		local job = waiting;
		waiting = nil;
		gxFrame:Hide();
		if not ready then
			SetCVar("comfyGxPrepare", "0");
			if DEFAULT_CHAT_FRAME then
				DEFAULT_CHAT_FRAME:AddMessage("|cff88cc88comfyatmosphere|r: Could not prepare the renderer. Graphics restart cancelled.");
			end
			return;
		end
		applying = true;
		local ok, err = pcall(job.action);
		applying = false;
		SetCVar("comfyGxPrepare", "0");
		if not ok then
			error(err);
		end
	end);

	if restart then
		RestartGx = function()
			if applying then
				return;
			end
			schedule(restart);
		end;
	end

	local function applyVideo()
		local list = GetSupportedMsaaList();
		if pendingMsaaFormatIndex then
			for _, entry in ipairs(list) do
				if entry.formatIndex == pendingMsaaFormatIndex then
					if SetMultisampleFormat then
						SetMultisampleFormat(entry.formatIndex);
					end
					SetCVar("gxMultisample", tostring(entry.samples));
					break;
				end
			end
		end
		local msaaText = GetCVar("gxMultisample") or "1";
		if GetCurrentMultisampleFormat and table.getn(list) > 0 then
			local curFmt = pendingMsaaFormatIndex or GetCurrentMultisampleFormat();
			for _, entry in ipairs(list) do
				if entry.formatIndex == curFmt then
					msaaText = tostring(entry.samples);
					break;
				end
			end
		end
		pendingMsaaFormatIndex = nil;
		msaaFormatSeeded = false;
		if restart then
			restart();
		end
		if window then
			WindowRefresh();
		end
		local anisoText = GetCVar("anisotropic") or "1";
		if DEFAULT_CHAT_FRAME then
			DEFAULT_CHAT_FRAME:AddMessage("|cff88cc88comfyatmosphere|r: Applied video settings (MSAA " .. msaaText .. "x, Anisotropic " .. anisoText .. "x).");
		end
	end

	function ComfyAtmosphere_ApplyVideo()
		schedule(applyVideo);
	end
end

local function WindowLabel(option)
	return getglobal(option.name) or option.name;
end

local function ValueToSliderIndex(option, raw)
	if not option.values then
		return raw;
	end
	local best = 1;
	local bestDiff = 1e9;
	for idx = 1, table.getn(option.values) do
		local d = math.abs(option.values[idx] - raw);
		if d < bestDiff then
			bestDiff = d;
			best = idx;
		end
	end
	return best;
end

local function WindowSliderText(control)
	local o = control.option;
	local raw = tonumber(GetCVar(o.cvar)) or (o.values and o.values[1] or o.minval);
	if o.cvar == "gxMultisample" and pendingMsaaFormatIndex then
		local list = GetSupportedMsaaList();
		for _, entry in ipairs(list) do
			if entry.formatIndex == pendingMsaaFormatIndex then
				raw = entry.samples;
				break;
			end
		end
	end
	local idx = ValueToSliderIndex(o, raw);
	local names = WINDOW_VALUE_TEXT[o.cvar];
	local shown = names and names[idx - o.minval + 1] or tostring(raw);
	getglobal(control.frame:GetName() .. "Text"):SetText(WindowLabel(o) .. ": " .. shown);
end

-- Changing Spell Light Quality resets the derived starting values for Max Active Lights and Air Glow.
local function SyncSpellQualityDefaults()
	local quality = GetCVar("comfySpellQuality");
	if quality == "1" then
		SetCVar("comfySpellMaxLights", "4");
		SetCVar("comfySpellAirGlow", "0");
	elseif quality == "2" then
		SetCVar("comfySpellMaxLights", "6");
		SetCVar("comfySpellAirGlow", "0");
	elseif quality == "3" then
		SetCVar("comfySpellMaxLights", "8");
		SetCVar("comfySpellAirGlow", "1");
	end
end

WindowRefresh = function()
	if not window then
		return;
	end
	windowRefreshing = true;
	-- Sync gxMultisample slider to hardware-supported formats on this adapter.
	local msaaList = GetSupportedMsaaList();
	if table.getn(msaaList) > 0 then
		local curFmt = pendingMsaaFormatIndex;
		if not msaaFormatSeeded then
			msaaFormatSeeded = true;
			if not curFmt and GetCurrentMultisampleFormat then
				curFmt = GetCurrentMultisampleFormat();
			end
		end
		for _, control in ipairs(windowControls) do
			if control.option.cvar == "gxMultisample" then
				local vals = {};
				local labels = {};
				local foundCurFmt = false;
				for _, entry in ipairs(msaaList) do
					table.insert(vals, entry.samples);
					table.insert(labels, entry.samples == 1 and "Off (1x)" or (tostring(entry.samples) .. "x"));
					if curFmt and entry.formatIndex == curFmt then
						pendingMsaaFormatIndex = entry.formatIndex;
						foundCurFmt = true;
					end
				end
				if not foundCurFmt then
					pendingMsaaFormatIndex = nil;
				end
				control.option.values = vals;
				control.option.minval = 1;
				control.option.maxval = table.getn(vals);
				WINDOW_VALUE_TEXT.gxMultisample = labels;
				control.frame:SetMinMaxValues(1, control.option.maxval);
				getglobal(control.frame:GetName() .. "Low"):SetText(labels[1] or "1x");
				getglobal(control.frame:GetName() .. "High"):SetText(labels[table.getn(labels)] or "8x");
				break;
			end
		end
	end

	local masterOff = HasCVar(WINDOW_MASTER) and GetCVar(WINDOW_MASTER) ~= "1";
	local optionByCvar = {};
	for _, control in ipairs(windowControls) do
		if control.option and control.option.cvar then
			optionByCvar[control.option.cvar] = control.option;
		end
	end
	local function EvalOption(option, visited)
		if not option then
			return true, nil;
		end
		if option.cvar and visited[option.cvar] then
			return true, nil;
		end
		if option.cvar then
			visited[option.cvar] = true;
		end
		-- All comfy* controls (except the master toggle itself) require comfyAtmosphere == "1".
		if masterOff and option.cvar ~= WINDOW_MASTER and option.cvar and string.sub(option.cvar, 1, 5) == "comfy" then
			return false, "Disabled: Atmosphere Effects is off.";
		end
		-- A dependency is pairs of a CVar and the value it needs; every pair must hold (and parent must itself be enabled).
		if option.dependency then
			for i = 1, table.getn(option.dependency), 2 do
				local depKey = option.dependency[i];
				local depVal = option.dependency[i + 1];
				if not HasCVar(depKey) or GetCVar(depKey) ~= depVal then
					local reason;
					if depKey == "comfyVolume" then
						reason = "Disabled: requires Volumetric Light ON.";
					elseif depKey == "comfyVolumeQuality" then
						reason = "Disabled: set Volumetric Light Quality to High (3) to customize.";
					elseif depKey == "comfyNightDarknessOn" then
						reason = "Disabled: requires Darker Nights ON.";
					elseif depKey == "comfyClouds" then
						reason = "Disabled: requires Clouds ON.";
					elseif depKey == "comfyCloudStyle" then
						reason = "Disabled: only applies to the selected Cloud Style.";
					elseif depKey == "comfySpells" then
						reason = "Disabled: requires Spell Effects ON.";
					elseif depKey == "comfySpellAuras" then
						reason = "Disabled: requires Active Auras ON.";
					elseif depKey == "comfyHeadlights" then
						reason = "Disabled: requires Headlights ON.";
					else
						reason = "Disabled: requires " .. depKey .. " = " .. depVal .. ".";
					end
					return false, reason;
				end
				-- Transitive check: if the parent option itself is disabled or conflicted, grey its children too.
				local parentOpt = optionByCvar[depKey];
				if parentOpt then
					local pEnabled, pReason = EvalOption(parentOpt, visited);
					if not pEnabled then
						return false, pReason or ("Disabled: " .. depKey .. " is inactive.");
					end
				end
			end
		end
		-- A notDependency is pairs of a CVar and a forbidden value; any match disables it.
		if option.notDependency then
			for i = 1, table.getn(option.notDependency), 2 do
				local ndKey = option.notDependency[i];
				if HasCVar(ndKey) and GetCVar(ndKey) == option.notDependency[i + 1] then
					return false, "Disabled: overridden by " .. ndKey .. ".";
				end
			end
		end
		if option.isEnabled and not option.isEnabled() then
			return false, option.disabledText or "Disabled by another setting.";
		end
		return true, nil;
	end
	for _, control in ipairs(windowControls) do
		local option = control.option;
		local enabled, reason = EvalOption(option, {});
		control.disabledReason = reason;
		if control.frame then
			control.frame.comfyDisabledReason = reason;
		end
		if option.type == "button" or option.isTimeControl or option.isOffToggle then
			-- Action button, Time control (refreshed by TimeSectionRefresh), or Off-toggle (synced via OnShow/ComfyAtmosphereSyncDead).
		elseif option.type == "checkbutton" then
			control.frame:SetChecked(GetCVar(option.cvar) == "1");
			local text = getglobal(control.frame:GetName() .. "Text");
			if enabled then
				control.frame:Enable();
				text:SetTextColor(NORMAL_FONT_COLOR.r, NORMAL_FONT_COLOR.g, NORMAL_FONT_COLOR.b);
			else
				control.frame:Disable();
				text:SetTextColor(GRAY_FONT_COLOR.r, GRAY_FONT_COLOR.g, GRAY_FONT_COLOR.b);
			end
		else
			local raw = tonumber(GetCVar(option.cvar)) or (option.values and option.values[1] or option.minval);
			if option.cvar == "gxMultisample" and pendingMsaaFormatIndex then
				for _, entry in ipairs(msaaList) do
					if entry.formatIndex == pendingMsaaFormatIndex then
						raw = entry.samples;
						break;
					end
				end
			end
			control.frame:SetValue(ValueToSliderIndex(option, raw));
			WindowSliderText(control);
			control.frame:EnableMouse(enabled);
			control.frame:SetAlpha(enabled and 1 or 0.4);
			if control.edit then
				if not enabled then
					control.edit:ClearFocus();
				end
				control.edit:EnableMouse(enabled);
				control.edit:SetAlpha(enabled and 1 or 0.4);
				if not control.edit.comfyFocused then
					control.edit:SetText(tostring(raw));
				end
			end
			local fname = control.frame:GetName();
			local lbl = getglobal(fname .. "Text");
			local low = getglobal(fname .. "Low");
			local high = getglobal(fname .. "High");
			if enabled then
				if lbl then lbl:SetTextColor(NORMAL_FONT_COLOR.r, NORMAL_FONT_COLOR.g, NORMAL_FONT_COLOR.b); end
				if low then low:SetTextColor(HIGHLIGHT_FONT_COLOR.r, HIGHLIGHT_FONT_COLOR.g, HIGHLIGHT_FONT_COLOR.b); end
				if high then high:SetTextColor(HIGHLIGHT_FONT_COLOR.r, HIGHLIGHT_FONT_COLOR.g, HIGHLIGHT_FONT_COLOR.b); end
			else
				if lbl then lbl:SetTextColor(GRAY_FONT_COLOR.r, GRAY_FONT_COLOR.g, GRAY_FONT_COLOR.b); end
				if low then low:SetTextColor(GRAY_FONT_COLOR.r, GRAY_FONT_COLOR.g, GRAY_FONT_COLOR.b); end
				if high then high:SetTextColor(GRAY_FONT_COLOR.r, GRAY_FONT_COLOR.g, GRAY_FONT_COLOR.b); end
			end
		end
	end
	windowRefreshing = false;
	if refreshCloudLayout then refreshCloudLayout(); end
end

local function WindowTooltip()
	local option = this.comfyOption;
	GameTooltip:SetOwner(this, "ANCHOR_RIGHT");
	GameTooltip:SetText(WindowLabel(option), 1, 1, 1);
	if option.desc then
		GameTooltip:AddLine(option.desc, NORMAL_FONT_COLOR.r, NORMAL_FONT_COLOR.g, NORMAL_FONT_COLOR.b, 1);
	end
	if option.warning then
		GameTooltip:AddLine(option.warning, RED_FONT_COLOR.r, RED_FONT_COLOR.g, RED_FONT_COLOR.b, 1);
	end
	if this.comfyDisabledReason then
		GameTooltip:AddLine(this.comfyDisabledReason, GRAY_FONT_COLOR.r, GRAY_FONT_COLOR.g, GRAY_FONT_COLOR.b, 1);
	end
	if option.type ~= "checkbutton" and option.type ~= "button" and GetCVarDefault then
		GameTooltip:AddLine("Right-click to reset to the default.", 0.6, 0.6, 0.6, 1);
	end
	GameTooltip:Show();
end

local function WindowTooltipHide()
	GameTooltip:Hide();
end

-- A grey button, as Turtle's options frame draws its Defaults (UIPanelButtonGrayTemplate, patch-9.mpq): the
-- stock disabled button art with white text. Drawn here from the art itself, so a client without Turtle's
-- template gets the same button.
local function GreyButton(button)
	button:SetNormalTexture("Interface\\Buttons\\UI-Panel-Button-Disabled");
	button:GetNormalTexture():SetTexCoord(0, 0.625, 0, 0.6875);
	button:SetPushedTexture("Interface\\Buttons\\UI-Panel-Button-Disabled-Down");
	button:GetPushedTexture():SetTexCoord(0, 0.625, 0, 0.6875);
	button:SetTextColor(1, 1, 1);
end

local zoneEditor = { fields = {} };
local zoneLookEditor = { fields = {}, colours = {} };

local ZONE_LOOK_COLOURS = { "Deep", "Tint", "Absorb", "Day Tint", "Night Tint" };
local ZONE_LOOK_NUMBERS = {
	"Clarity", "Waves", "Cloud Cover", "Cloud Thickness", "Cloud Brightness",
	"Cloud Speed", "Cloud Sky Tint", "Cloud Weather", "Warmth", "Humidity",
	"Fog", "Haze", "Saturation", "Wind",
};

local function ZoneLookBuild(parent, y)
	y = y - 10;
	local header = parent:CreateFontString(nil, "OVERLAY", "GameFontNormalSmall");
	header:SetPoint("TOPLEFT", parent, "TOPLEFT", 6, y);
	header:SetWidth(CONTENT_WIDTH - 12);
	header:SetJustifyH("LEFT");
	header:SetText("Current Zone Look Editor ([Zone:id])");
	y = y - 20;

	local function AddButton(label, callback)
		local button = CreateFrame("Button", nil, parent, "UIPanelButtonTemplate");
		button:SetWidth(CONTENT_WIDTH - 12);
		button:SetHeight(22);
		button:SetPoint("TOPLEFT", parent, "TOPLEFT", 6, y);
		button:SetText(label);
		button:SetScript("OnClick", callback);
		y = y - 26;
		return button;
	end

	AddButton("Load Current Zone Look", function()
		zoneLookEditor.id = nil;
		zoneLookEditor.save:Disable();
		zoneLookEditor.reset:Disable();
		zoneLookEditor.title:SetText("Loading current zone...");
		for i = 1, table.getn(zoneLookEditor.colours) do
			zoneLookEditor.colours[i]:SetText("");
		end
		for i = 1, table.getn(zoneLookEditor.fields) do
			zoneLookEditor.fields[i]:SetText("");
		end
		SlashCmdList["COMFYATMOS"]("zonelook");
	end);

	zoneLookEditor.title = parent:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall");
	zoneLookEditor.title:SetPoint("TOPLEFT", parent, "TOPLEFT", 6, y - 2);
	zoneLookEditor.title:SetWidth(CONTENT_WIDTH - 12);
	zoneLookEditor.title:SetJustifyH("LEFT");
	zoneLookEditor.title:SetText("Select Load Current Zone Look");
	y = y - 22;

	for i, label in ipairs(ZONE_LOOK_COLOURS) do
		local text = parent:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall");
		text:SetPoint("TOPLEFT", parent, "TOPLEFT", 6, y - 4);
		text:SetText(label .. " (hex/none)");
		local field = CreateFrame("EditBox", "ComfyAtmosphereZoneLookColour" .. i, parent, "InputBoxTemplate");
		field:SetWidth(68);
		field:SetHeight(20);
		field:SetPoint("TOPRIGHT", parent, "TOPRIGHT", -8, y);
		field:SetAutoFocus(false);
		field:SetMaxLetters(8);
		field:SetScript("OnEnterPressed", function() this:ClearFocus(); end);
		field:SetScript("OnEscapePressed", function() this:ClearFocus(); end);
		zoneLookEditor.colours[i] = field;
		y = y - 24;
	end

	for i, label in ipairs(ZONE_LOOK_NUMBERS) do
		local text = parent:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall");
		text:SetPoint("TOPLEFT", parent, "TOPLEFT", 6, y - 4);
		text:SetText(label .. " (%)");
		local field = CreateFrame("EditBox", "ComfyAtmosphereZoneLookValue" .. i, parent, "InputBoxTemplate");
		field:SetWidth(52);
		field:SetHeight(20);
		field:SetPoint("TOPRIGHT", parent, "TOPRIGHT", -8, y);
		field:SetAutoFocus(false);
		field:SetMaxLetters(10);
		field:SetScript("OnEnterPressed", function() this:ClearFocus(); end);
		field:SetScript("OnEscapePressed", function() this:ClearFocus(); end);
		zoneLookEditor.fields[i] = field;
		y = y - 24;
	end

	zoneLookEditor.save = AddButton("Save Zone Look to INI", function()
		if not zoneLookEditor.id then
			return;
		end
		local values = { zoneLookEditor.id };
		for i = 1, table.getn(zoneLookEditor.colours) do
			local c = string.gsub(zoneLookEditor.colours[i]:GetText() or "", "%s+", "");
			if c == "" then
				c = "none";
			end
			local isSix = string.len(c) == 6 and string.find(c, "^[0-9a-fA-F]+$");
			if not isSix and string.lower(c) ~= "none" then
				Say("A colour is six hex digits (e.g. 0D2F4A) or none.");
				return;
			end
			table.insert(values, c);
		end
		for i = 1, table.getn(zoneLookEditor.fields) do
			local v = tonumber(zoneLookEditor.fields[i]:GetText());
			if not v or v < 0 then
				Say("Enter a non-negative number in every zone field.");
				return;
			end
			table.insert(values, string.format("%.6g", v));
		end
		SlashCmdList["COMFYATMOS"]("zonelook " .. table.concat(values, " "));
	end);
	zoneLookEditor.save:Disable();

	zoneLookEditor.reset = AddButton("Reset Zone Look to Defaults", function()
		if not zoneLookEditor.id then
			return;
		end
		SlashCmdList["COMFYATMOS"]("zonelook reset " .. zoneLookEditor.id);
	end);
	zoneLookEditor.reset:Disable();

	return y - 8;
end

local function CloudZoneBuild(parent, y)
	local status = parent:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall");
	status:SetPoint("TOPLEFT", parent, "TOPLEFT", 5, y);
	status:SetWidth(CONTENT_WIDTH - 10);
	status:SetJustifyH("LEFT");
	status:SetText("Waiting for cloud diagnostics...");
	local elapsed = 1;
	parent:SetScript("OnUpdate", function()
		elapsed = elapsed + arg1;
		if elapsed >= 0.5 then
			elapsed = 0;
			local text = HasCVar("comfyCloudStatus") and (GetCVar("comfyCloudStatus") or "") or "";
			if HasCVar("comfyCloudStatus") and string.len(text) ~= 160 then
				SetCVar("comfyCloudStatus", string.rep(" ", 160));
			elseif string.find(text, "%S") then
				status:SetText((string.gsub(text, "%s+$", "")));
			end
		end
	end);
	y = y - 56;

	local function AddButton(label, callback)
		local button = CreateFrame("Button", nil, parent, "UIPanelButtonTemplate");
		button:SetWidth(CONTENT_WIDTH - 12);
		button:SetHeight(22);
		button:SetPoint("TOPLEFT", parent, "TOPLEFT", 6, y);
		button:SetText(label);
		button:SetScript("OnClick", callback);
		y = y - 28;
		return button;
	end
	AddButton("Load Current Zone Preset", function()
		zoneEditor.area = nil;
		zoneEditor.save:Disable();
		zoneEditor.title:SetText("Select Load Current Zone Preset");
		for _, field in ipairs(zoneEditor.fields) do
			field:SetText("");
		end
		SlashCmdList["COMFYATMOS"]("zone");
	end);
	zoneEditor.title = parent:CreateFontString(nil, "OVERLAY", "GameFontNormalSmall");
	zoneEditor.title:SetPoint("TOPLEFT", parent, "TOPLEFT", 6, y - 3);
	zoneEditor.title:SetWidth(CONTENT_WIDTH - 12);
	zoneEditor.title:SetJustifyH("LEFT");
	zoneEditor.title:SetText("Select Load Current Zone Preset");
	y = y - 28;
	for i, label in ipairs({ "Speed Multiplier", "Coverage Offset", "Darkening Multiplier", "Sky Tint", "Weather Blend Multiplier" }) do
		local text = parent:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall");
		text:SetPoint("TOPLEFT", parent, "TOPLEFT", 6, y - 4);
		text:SetText(label);
		local field = CreateFrame("EditBox", "ComfyAtmosphereCloudZoneValue" .. i, parent, "InputBoxTemplate");
		field:SetWidth(52);
		field:SetHeight(20);
		field:SetPoint("TOPRIGHT", parent, "TOPRIGHT", -8, y);
		field:SetAutoFocus(false);
		field:SetMaxLetters(12);
		field:SetScript("OnEnterPressed", function() this:ClearFocus(); end);
		field:SetScript("OnEscapePressed", function() this:ClearFocus(); end);
		zoneEditor.fields[i] = field;
		y = y - 25;
	end
	zoneEditor.save = AddButton("Save Zone Preset to INI", function()
		local values = { zoneEditor.area, zoneEditor.revision };
		for _, field in ipairs(zoneEditor.fields) do
			local value = tonumber(field:GetText());
			if not value then
				Say("Enter a number in every preset field.");
				return;
			end
			table.insert(values, string.format("%.8g", value));
		end
		SlashCmdList["COMFYATMOS"]("zone " .. table.concat(values, " "));
	end);
	zoneEditor.save:Disable();
	return y;
end

local function CloudSectionBuild(content, scroll, Add, entryByCvar, tab)
	local function AddControls(cvars, parent, y)
		for _, cvar in ipairs(cvars) do
			local option = entryByCvar[cvar];
			if option and HasCVar(cvar) then
				y = Add(option, parent, 0, y, CONTENT_WIDTH);
				windowControls[table.getn(windowControls)].tab = tab;
			end
		end
		return y;
	end

	local top = AddControls(CLOUD_SHARED, content, -4);
	local groups = {};
	local refresh;
	local function AddGroup(title, style, open)
		local header = CreateFrame("Button", nil, content, "UIPanelButtonTemplate");
		header:SetWidth(CONTENT_WIDTH - 8);
		header:SetHeight(22);
		local group = { title = title, header = header, body = CreateFrame("Frame", nil, content),
			style = style, open = open };
		group.body:SetWidth(CONTENT_WIDTH);
		header:SetScript("OnClick", function()
			group.open = not group.open;
			refresh();
		end);
		table.insert(groups, group);
		return group;
	end

	for _, definition in ipairs(CLOUD_GROUPS) do
		-- Build Extra Layers next to Base Layer. Each layer retains its own enable switch.
		if definition.title == "Lighting" and HasCVar("comfyCloudLayer2") then
			local extra = AddGroup("Extra Layers", "1", false);
			extra.layers = {};
			for _, controls in ipairs(CLOUD_LAYERS) do
				local toggle = controls[1];
				if HasCVar(toggle) then
					local layer = CreateFrame("Frame", nil, extra.body);
					layer:SetWidth(CONTENT_WIDTH);
					local layerTop = AddControls({ toggle }, layer, 0);
					local details = CreateFrame("Frame", nil, layer);
					details:SetWidth(CONTENT_WIDTH);
					details:SetPoint("TOPLEFT", layer, "TOPLEFT", 0, layerTop);
					local settings = {};
					for i = 2, table.getn(controls) do table.insert(settings, controls[i]); end
					local bottom = AddControls(settings, details, 0);
					details:SetHeight(math.max(1, -bottom));
					table.insert(extra.layers, { frame = layer, details = details, toggle = toggle,
						topHeight = -layerTop, detailsHeight = -bottom });
				end
			end
		end
		local group = AddGroup(definition.title, definition.style,
			definition.title == "Cumulus" or definition.title == "Base Layer");
		local y = AddControls(definition.controls, group.body, 0);
		if definition.title == "Shaped Clouds" and HasCVar("comfyCloudSky2ShapeWind") then
			group.stylizedShape = CreateFrame("Frame", nil, group.body);
			group.stylizedShape:SetWidth(CONTENT_WIDTH);
			group.stylizedShape:SetPoint("TOPLEFT", group.body, "TOPLEFT", 0, y);
			group.stylizedShapeHeight = -AddControls({ "comfyCloudSky2ShapeWind" }, group.stylizedShape, 0);
			group.stylizedShape:SetHeight(group.stylizedShapeHeight);
		elseif definition.title == "Zone Presets" and HasCVar("comfyCloudStatus") then
			y = CloudZoneBuild(group.body, y);
		end
		group.height = -y;
	end

	local reset = nil;
	if GetCVarDefault then
		reset = CreateFrame("Button", "ComfyAtmosphereWindowReset" .. tab, content, "UIPanelButtonTemplate");
		reset:SetWidth(120);
		reset:SetHeight(22);
		reset:SetText("Reset this page");
		GreyButton(reset);
		reset.comfyTab = tab;
		reset:SetScript("OnClick", function()
			for _, control in ipairs(windowControls) do
				if not control.isPresetMirror and control.tab == this.comfyTab and control.option.type ~= "button" and control.option.cvar then
					local ok, value = pcall(GetCVarDefault, control.option.cvar);
					if ok and value then
						SetCVar(control.option.cvar, value);
					end
				end
			end
			WindowRefresh();
		end);
		reset:SetScript("OnEnter", function()
			GameTooltip:SetOwner(this, "ANCHOR_RIGHT");
			GameTooltip:SetText("Reset this page", 1, 1, 1);
			GameTooltip:AddLine("Puts every setting on this page back to its default. Other pages are left as they are.",
				NORMAL_FONT_COLOR.r, NORMAL_FONT_COLOR.g, NORMAL_FONT_COLOR.b, 1);
			GameTooltip:Show();
		end);
		reset:SetScript("OnLeave", WindowTooltipHide);
	end

	refresh = function()
		local style = HasCVar("comfyCloudStyle") and GetCVar("comfyCloudStyle") or "0";
		local y = top;
		for _, group in ipairs(groups) do
			local height = group.height or 0;
			if group.layers then
				for _, layer in ipairs(group.layers) do
					local active = GetCVar(layer.toggle) == "1";
					if active then layer.details:Show(); else layer.details:Hide(); end
					layer.frame:ClearAllPoints();
					layer.frame:SetPoint("TOPLEFT", group.body, "TOPLEFT", 0, -height);
					local layerHeight = layer.topHeight + (active and layer.detailsHeight or 0);
					layer.frame:SetHeight(layerHeight);
					height = height + layerHeight;
				end
			elseif group.stylizedShape then
				if style == "1" then
					group.stylizedShape:Show();
					height = height + group.stylizedShapeHeight;
				else
					group.stylizedShape:Hide();
				end
			end
			if height > 0 and (not group.style or style == group.style) then
				group.header:SetPoint("TOPLEFT", content, "TOPLEFT", 4, y);
				group.header:SetText((group.open and "- " or "+ ") .. group.title);
				group.header:Show();
				y = y - 26;
				if group.open then
					group.body:SetPoint("TOPLEFT", content, "TOPLEFT", 0, y);
					group.body:SetHeight(height);
					group.body:Show();
					y = y - height;
				else
					group.body:Hide();
				end
			else
				group.header:Hide();
				group.body:Hide();
			end
		end
		if reset then
			reset:ClearAllPoints();
			reset:SetPoint("TOPLEFT", content, "TOPLEFT", 8, y - 8);
			reset:Show();
			y = y - 34;
		end
		content:SetHeight(-y + 8);
		if content:IsVisible() then
			scroll:UpdateScrollChildRect();
			local bar = getglobal(scroll:GetName() .. "ScrollBar");
			local _, maximum = bar:GetMinMaxValues();
			if bar:GetValue() > maximum then bar:SetValue(maximum); end
		end
	end;
	return refresh;
end

local function WindowBuild()
	window = CreateFrame("Frame", "ComfyAtmosphereWindow", UIParent);
	local savedW = ComfyAtmosphereDB and tonumber(ComfyAtmosphereDB.windowW);
	local savedH = ComfyAtmosphereDB and tonumber(ComfyAtmosphereDB.windowH);
	local initW = savedW and math.min(math.max(savedW, WINDOW_MIN_WIDTH), WINDOW_MAX_WIDTH) or WINDOW_WIDTH;
	local initH = savedH and math.min(math.max(savedH, WINDOW_MIN_HEIGHT), WINDOW_MAX_HEIGHT) or WINDOW_HEIGHT;
	CONTENT_WIDTH = initW - CONTENT_MARGIN;
	window:SetWidth(initW);
	window:SetHeight(initH);
	window:SetResizable(true);
	if window.SetMinResize then
		window:SetMinResize(WINDOW_MIN_WIDTH, WINDOW_MIN_HEIGHT);
	end
	if window.SetMaxResize then
		window:SetMaxResize(WINDOW_MAX_WIDTH, WINDOW_MAX_HEIGHT);
	end
	-- At the left of the screen, so the character and the world in the middle stay in view while a value
	-- is moved (2026-10-01).
	window:SetPoint("LEFT", UIParent, "LEFT", 40, 0);
	window:SetFrameStrata("DIALOG");
	window:SetBackdrop({
		bgFile = "Interface\\DialogFrame\\UI-DialogBox-Background",
		tile = true, tileSize = 32,
		insets = { left = 11, right = 12, top = 12, bottom = 11 },
	});
	window:EnableMouse(true);
	window:SetMovable(true);
	window:RegisterForDrag("LeftButton");
	window:SetScript("OnDragStart", function() this:StartMoving(); end);
	window:SetScript("OnDragStop", function() this:StopMovingOrSizing(); end);
	window:SetScript("OnShow", WindowRefresh);
	table.insert(UISpecialFrames, "ComfyAtmosphereWindow");    -- Escape closes it

	-- The window's border on a frame of its own, above the panels: a frame draws its own backdrop under its
	-- children, so the panels reach under this and it covers their outer edges. It takes no mouse. The title
	-- and the close button go above it.
	local rim = CreateFrame("Frame", "ComfyAtmosphereWindowRim", window);
	rim:SetAllPoints(window);
	rim:SetBackdrop({
		edgeFile = "Interface\\DialogFrame\\UI-DialogBox-Border",
		edgeSize = 32,
		insets = { left = 11, right = 12, top = 12, bottom = 11 },
	});
	rim:SetFrameLevel(window:GetFrameLevel() + 10);

	local header = rim:CreateTexture(nil, "ARTWORK");
	header:SetTexture("Interface\\DialogFrame\\UI-DialogBox-Header");
	header:SetWidth(256);
	header:SetHeight(64);
	header:SetPoint("TOP", window, "TOP", 0, 12);
	local title = rim:CreateFontString(nil, "OVERLAY", "GameFontNormal");
	title:SetPoint("TOP", header, "TOP", 0, -14);
	title:SetText(COMFYATMOSPHERE_CATEGORY);

	local close = CreateFrame("Button", "ComfyAtmosphereWindowClose", window, "UIPanelCloseButton");
	close:SetPoint("TOPRIGHT", window, "TOPRIGHT", -3, -3);
	close:SetFrameLevel(rim:GetFrameLevel() + 1);

	-- The controls in a panel with no border, and the scroll bar in a bordered column of its own along the
	-- panel's right edge, as Turtle's options frame has its scroll bar.
	local function Box(name, parent, edge, alpha)
		local box = CreateFrame("Frame", name, parent);
		box:SetBackdrop({
			bgFile = "Interface\\Tooltips\\UI-Tooltip-Background",
			edgeFile = "Interface\\Tooltips\\UI-Tooltip-Border",
			tile = true, tileSize = 16, edgeSize = edge,
			insets = { left = edge / 4, right = edge / 4, top = edge / 4, bottom = edge / 4 },
		});
		box:SetBackdropColor(0, 0, 0, alpha);
		box:SetBackdropBorderColor(0.6, 0.6, 0.6, 1);
		return box;
	end
	-- The panel's top is set under the section words, once they are laid out.
	local panel = CreateFrame("Frame", "ComfyAtmosphereWindowPanel", window);   -- holds the layout; no border

	-- A bar across the window, as thick as the window's own frame: the top edge of UI-DialogBox-Border, the
	-- third of its eight pieces, stored on its side, so it is drawn a quarter turn round. The visible bar is
	-- the outer 12 of the piece's 32 pixels, so the strip starts 6 above the line. On the window, under its
	-- border, which covers the bar's ends. (The tooltip border's edge, used first, was far thinner.)
	local function Divider()
		local line = window:CreateTexture(nil, "ARTWORK");
		line:SetTexture("Interface\\DialogFrame\\UI-DialogBox-Border");
		line:SetTexCoord(0.25, 0, 0.375, 0, 0.25, 1, 0.375, 1);
		line:SetHeight(32);
		return line;
	end
	-- Above the buttons.
	local lower = Divider();
	lower:SetPoint("TOPLEFT", window, "BOTTOMLEFT", 6, 46);
	lower:SetPoint("TOPRIGHT", window, "BOTTOMRIGHT", -6, 46);
	panel:SetPoint("BOTTOMRIGHT", window, "BOTTOMRIGHT", -6, 37);

	local scroll = CreateFrame("ScrollFrame", "ComfyAtmosphereWindowScroll", panel, "UIPanelScrollFrameTemplate");
	scroll:SetPoint("TOPLEFT", panel, "TOPLEFT", 6, -4);
	scroll:SetPoint("BOTTOMRIGHT", panel, "BOTTOMRIGHT", -30, 4);
	-- The scroll bar's column: the template puts the bar 6 to 22 pixels right of the frame, so the column runs
	-- from 2 right of it to the panel's inner edge.
	local track = Box("ComfyAtmosphereWindowScrollTrack", panel, 12, 0.3);
	track:SetPoint("TOPLEFT", panel, "TOPRIGHT", -28, -3);
	track:SetPoint("BOTTOMRIGHT", panel, "BOTTOMRIGHT", -3, 3);
	scroll:EnableMouseWheel(true);
	scroll:SetScript("OnMouseWheel", function()
		local bar = getglobal(this:GetName() .. "ScrollBar");
		bar:SetValue(bar:GetValue() - arg1 * 40);
	end);

	-- Each CVar's tab: its section, or the last one with CVars (Time, the last, has controls of its own).
	local sectionOf = {};
	for i, section in ipairs(WINDOW_SECTIONS) do
		for _, cvar in ipairs(section[2]) do
			sectionOf[cvar] = i;
		end
	end
	local count = table.getn(WINDOW_SECTIONS);
	local others = count;
	while others > 1 and table.getn(WINDOW_SECTIONS[others][2]) == 0 do
		others = others - 1;
	end

	-- One control, at y in its frame; returns the y under it.
	local controlId = 0;
	local function Add(option, parent, x, y, width)
		controlId = controlId + 1;
		local y0 = y;
		local name = "ComfyAtmosphereWindowControl" .. controlId;
		local control = { option = option };
		if option.type == "button" then
			local btn = CreateFrame("Button", name, parent, "UIPanelButtonTemplate");
			btn:SetWidth(width - 12);
			btn:SetHeight(22);
			btn:SetPoint("TOPLEFT", parent, "TOPLEFT", x + 6, y - 4);
			btn:SetText(WindowLabel(option));
			btn:SetScript("OnClick", function()
				if this.comfyOption and this.comfyOption.onClick then
					this.comfyOption.onClick();
				end
			end);
			control.dx, control.dy, control.height = 6, -4, 34;
			control.frame = btn;
			y = y - 34;
		elseif option.type == "checkbutton" then
			local box = CreateFrame("CheckButton", name, parent, "UICheckButtonTemplate");
			box:SetWidth(26);
			box:SetHeight(26);
			box:SetPoint("TOPLEFT", parent, "TOPLEFT", x, y);
			getglobal(name .. "Text"):SetText(WindowLabel(option));
			box:SetScript("OnClick", function()
				SetCVar(this.comfyOption.cvar, this:GetChecked() and "1" or "0");
				WindowRefresh();
			end);
			control.dx, control.dy, control.height = 0, 0, 30;
			control.frame = box;
			y = y - 30;
		else
			local slider = CreateFrame("Slider", name, parent, "OptionsSliderTemplate");
			slider:SetWidth(width - 16);
			slider:SetHeight(17);
			slider:SetPoint("TOPLEFT", parent, "TOPLEFT", x + 8, y - 16);
			control.dx, control.dy, control.height = 8, -16, 50;
			slider:SetMinMaxValues(option.minval, option.maxval);
			slider:SetValueStep(option.step);
			local names = WINDOW_VALUE_TEXT[option.cvar];
			getglobal(name .. "Low"):SetText(names and names[1] or tostring(option.minval));
			getglobal(name .. "High"):SetText(names and names[table.getn(names)] or tostring(option.maxval));
			slider:SetScript("OnValueChanged", function()
				if windowRefreshing then
					return;
				end
				local o = this.comfyOption;
				local value = o.minval + math.floor((this:GetValue() - o.minval) / o.step + 0.5) * o.step;
				value = tonumber(string.format("%.6g", value)) or value;
				if value == 0 then
					value = 0;
				end
				local outVal = o.values and o.values[value] or value;
				if o.cvar == "gxMultisample" then
					local list = GetSupportedMsaaList();
					local entry = list[value];
					if entry then
						pendingMsaaFormatIndex = entry.formatIndex;
						msaaFormatSeeded = true;
					end
				else
					SetCVar(o.cvar, tostring(outVal));
				end
				if o.cvar == "comfySpellQuality" then
					SyncSpellQualityDefaults();
				end
				WindowSliderText(this.comfyControl);
				WindowRefresh();
			end);
			-- Right-click puts the value back to the default (the ini's, as the Defaults button does, for this one slider).
			slider:SetScript("OnMouseDown", function()
				if arg1 == "RightButton" and GetCVarDefault then
					local o = this.comfyOption;
					local ok, value = pcall(GetCVarDefault, o.cvar);
					if ok and value then
						if o.cvar == "gxMultisample" then
							ResetMsaaToValue(value);
						else
							SetCVar(o.cvar, value);
						end
						if o.cvar == "comfySpellQuality" then
							SyncSpellQualityDefaults();
						end
						if VIDEO_RESTART_CVARS[o.cvar] then
							Say("Reset video setting. Click Apply Video to apply.");
						end
						WindowRefresh();
					end
				end
			end);
			if option.cvar and string.find(option.cvar, "^comfyCloud") and not names then
				slider:SetWidth(width - 86);
				local edit = CreateFrame("EditBox", name .. "Value", parent, "InputBoxTemplate");
				edit:SetWidth(56);
				edit:SetHeight(20);
				edit:SetPoint("LEFT", slider, "RIGHT", 12, 0);
				edit:SetAutoFocus(false);
				edit:SetMaxLetters(12);
				edit:SetScript("OnEditFocusGained", function() this.comfyFocused = true; end);
				edit:SetScript("OnEditFocusLost", function() this.comfyFocused = false; end);
				edit:SetScript("OnEnterPressed", function()
					local value = tonumber(this:GetText());
					if value then
						value = math.max(option.minval, math.min(option.maxval, value));
						SetCVar(option.cvar, string.format("%.6g", value));
					end
					this:ClearFocus();
					WindowRefresh();
				end);
				edit:SetScript("OnEscapePressed", function()
					this:ClearFocus();
					WindowRefresh();
				end);
				control.edit = edit;
			end
			slider.comfyControl = control;
			control.frame = slider;
			y = y - 50;
		end
		control.frame.comfyOption = option;
		control.home, control.homeX, control.homeY = parent, x, y0;
		control.frame:SetScript("OnEnter", WindowTooltip);
		control.frame:SetScript("OnLeave", WindowTooltipHide);
		table.insert(windowControls, control);
		return y;
	end

	-- Atmosphere Effects, at the top, over every section.
	local chipTop = -32;
	local entryByCvar = {};
	for _, option in ipairs(ENTRIES) do
		if option.cvar then
			entryByCvar[option.cvar] = option;
		end
		if option.cvar == WINDOW_MASTER and HasCVar(option.cvar) then
			Add(option, window, 12, chipTop, CONTENT_WIDTH);
			chipTop = chipTop - 26;
		end
	end

	-- Off as ghost and Off in instances (saved in ComfyAtmosphereDB; synced by ComfyAtmosphereSyncDead).
	do
		local function MakeOffBox(name, x, label, field, tip)
			local box = CreateFrame("CheckButton", name, window, "UICheckButtonTemplate");
			box:SetWidth(22);
			box:SetHeight(22);
			box:SetPoint("TOPLEFT", window, "TOPLEFT", x, chipTop);
			local text = getglobal(name .. "Text");
			text:SetFontObject(GameFontNormalSmall);
			text:SetText(label);
			box:SetScript("OnShow", function()
				this:SetChecked(ComfyAtmosphereDB and ComfyAtmosphereDB[field]);
			end);
			box:SetScript("OnClick", function()
				if not ComfyAtmosphereDB then
					ComfyAtmosphereDB = {};
				end
				ComfyAtmosphereDB[field] = this:GetChecked() and true or false;
				ComfyAtmosphereSyncDead(false);
			end);
			box:SetScript("OnEnter", function()
				GameTooltip:SetOwner(this, "ANCHOR_RIGHT");
				GameTooltip:SetText(label, 1, 1, 1);
				GameTooltip:AddLine(tip, NORMAL_FONT_COLOR.r, NORMAL_FONT_COLOR.g, NORMAL_FONT_COLOR.b, 1);
				GameTooltip:Show();
			end);
			box:SetScript("OnLeave", WindowTooltipHide);
			box:SetChecked(ComfyAtmosphereDB and ComfyAtmosphereDB[field]);
			table.insert(windowControls, {
				option = { name = label, desc = tip, type = "checkbutton", isOffToggle = true },
				frame = box,
				home = window,
				homeX = x,
				homeY = chipTop,
				dx = 0,
				dy = 0,
				height = 26,
			});
		end
		MakeOffBox("ComfyAtmosphereWindowOffWhenDead", 16, "Off as ghost", "offWhenDead",
			"Turns every atmosphere effect off while you are a ghost, and back on when you are alive.");
		MakeOffBox("ComfyAtmosphereWindowOffInInstances", 116, "Off in instances", "offInInstances",
			"Turns every atmosphere effect off inside dungeons, raids and battlegrounds.");
		chipTop = chipTop - 24;
	end

	-- Search box above the section tabs.
	local search = CreateFrame("EditBox", "ComfyAtmosphereWindowSearch", window, "InputBoxTemplate");
	search:SetWidth(initW - 48);
	search:SetHeight(20);
	search:SetPoint("TOPLEFT", window, "TOPLEFT", 20, chipTop - 2);
	search:SetAutoFocus(false);
	search:SetMaxLetters(40);
	local searchHint = search:CreateFontString(nil, "OVERLAY", "GameFontDisableSmall");
	searchHint:SetPoint("LEFT", search, "LEFT", 2, 0);
	searchHint:SetText("Search settings");
	search.hint = searchHint;
	chipTop = chipTop - 26;

	-- The sections: a word each, as the ComfyUI bank's filters are (Storage.lua), flowing across and
	-- wrapping. The chosen one has a gold ground of its own: LockHighlight draws what hovering draws.
	local chips = {};
	for t = 1, count do
		local chip = CreateFrame("Button", "ComfyAtmosphereWindowSection" .. t, window);
		chip:SetHeight(CHIP_HEIGHT);
		local text = chip:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall");
		text:SetPoint("CENTER", chip, "CENTER", 0, 0);
		text:SetText(WINDOW_SECTIONS[t][1]);
		chip.text = text;
		local w = text:GetStringWidth() + 10;
		chip:SetWidth(w);
		local sel = chip:CreateTexture(nil, "BACKGROUND");
		sel:SetAllPoints(chip);
		sel:SetTexture(1, 0.82, 0, 0.25);
		sel:Hide();
		chip.sel = sel;
		chip:SetHighlightTexture("Interface\\QuestFrame\\UI-QuestTitleHighlight", "ADD");
		chip.comfyTab = t;
		chips[t] = chip;
	end
	-- Under the section words.
	local upper = Divider();
	local function LayoutChips()
		local x, line = 0, 0;
		local room = window:GetWidth() - 24;
		for t = 1, count do
			local chip = chips[t];
			local w = chip:GetWidth();
			if x > 0 and x + w > room then
				x = 0;
				line = line + 1;
			end
			chip:ClearAllPoints();
			chip:SetPoint("TOPLEFT", window, "TOPLEFT", 12 + x, chipTop - line * (CHIP_HEIGHT + CHIP_GAP));
			x = x + w + CHIP_GAP;
		end
		local bottom = chipTop - (line + 1) * (CHIP_HEIGHT + CHIP_GAP);
		panel:ClearAllPoints();
		panel:SetPoint("TOPLEFT", window, "TOPLEFT", 6, bottom - 2);
		panel:SetPoint("BOTTOMRIGHT", window, "BOTTOMRIGHT", -6, window.comfyBottomOffset or 37);
		upper:ClearAllPoints();
		upper:SetPoint("TOPLEFT", window, "TOPLEFT", 6, bottom + 4);
		upper:SetPoint("TOPRIGHT", window, "TOPRIGHT", -6, bottom + 4);
	end
	LayoutChips();

	-- A frame for each section, in the scroll frame's place while it is chosen.
	local contents, heights = {}, {};
	for t = 1, count do
		local content = CreateFrame("Frame", "ComfyAtmosphereWindowContent" .. t, scroll);
		content:SetWidth(CONTENT_WIDTH);
		content:Hide();
		contents[t] = content;
		heights[t] = -4;
	end
	for _, option in ipairs(ENTRIES) do
		if option.cvar ~= WINDOW_MASTER and not WINDOW_LEFT_OUT[option.cvar] and (option.type == "button" or HasCVar(option.cvar)) then
			local t = sectionOf[option.cvar] or others;
			if WINDOW_SECTIONS[t][1] ~= "Clouds" and WINDOW_SECTIONS[t][1] ~= "Night" and WINDOW_SECTIONS[t][1] ~= "Spells" then
				heights[t] = Add(option, contents[t], 0, heights[t], CONTENT_WIDTH);
				windowControls[table.getn(windowControls)].tab = t;
			end
		end
	end
	for t = 1, count do
		local section = WINDOW_SECTIONS[t];
		if section[1] == "Clouds" then
			refreshCloudLayout = CloudSectionBuild(contents[t], scroll, Add, entryByCvar, t);
		elseif section[1] == "Nature" then
			heights[t] = ZoneLookBuild(contents[t], heights[t]);
		elseif section[1] == "Presets" then
			local parent = contents[t];
			local py = heights[t];

			local hdr1 = parent:CreateFontString(nil, "OVERLAY", "GameFontNormalSmall");
			hdr1:SetPoint("TOPLEFT", parent, "TOPLEFT", 4, py - 2);
			hdr1:SetText("Performance Presets");
			py = py - 18;

			local presets = ComfyAtmosphere_Presets or {};
			local presetCount = table.getn(presets);
			for idx = 1, presetCount do
				local p = presets[idx];
				local btn = CreateFrame("Button", "ComfyAtmospherePresetBtn" .. idx, parent, "UIPanelButtonTemplate");
				local col = math.mod(idx - 1, 2);
				local bx = 4 + col * 96;
				btn:SetWidth(92);
				btn:SetHeight(20);
				btn:SetPoint("TOPLEFT", parent, "TOPLEFT", bx, py);
				btn:SetText(p.label);
				GreyButton(btn);
				btn.comfyPresetKey = p.key;
				btn.comfyPresetTitle = p.label;
				btn.comfyPresetDesc = p.desc or "";
				btn:SetScript("OnClick", function()
					if ComfyAtmosphere_ApplyPreset then
						ComfyAtmosphere_ApplyPreset(this.comfyPresetKey, WindowRefresh);
					end
				end);
				btn:SetScript("OnEnter", function()
					GameTooltip:SetOwner(this, "ANCHOR_RIGHT");
					GameTooltip:SetText(this.comfyPresetTitle .. " Preset", 1, 1, 1);
					GameTooltip:AddLine(this.comfyPresetDesc, NORMAL_FONT_COLOR.r, NORMAL_FONT_COLOR.g, NORMAL_FONT_COLOR.b, 1);
					GameTooltip:Show();
				end);
				btn:SetScript("OnLeave", function() GameTooltip:Hide(); end);
				if col == 1 or idx == presetCount then
					py = py - 24;
				end
			end

			py = py - 4;
			local hdr2 = parent:CreateFontString(nil, "OVERLAY", "GameFontNormalSmall");
			hdr2:SetPoint("TOPLEFT", parent, "TOPLEFT", 4, py);
			hdr2:SetText("Major Systems (Quick Toggles)");
			py = py - 16;

			local toggles = {
				"comfyVolume", "comfySunShadows", "comfyMist", "comfyLamps", "comfySpells",
				"comfyRays", "comfyClouds", "comfyWater", "comfyGrass", "comfyColor",
			};
			for _, cvar in ipairs(toggles) do
				local opt = entryByCvar[cvar];
				if opt and HasCVar(cvar) then
					py = Add(opt, parent, 0, py, CONTENT_WIDTH);
					windowControls[table.getn(windowControls)].isPresetMirror = true;
				end
			end

			py = py - 4;
			local hdr3 = parent:CreateFontString(nil, "OVERLAY", "GameFontNormalSmall");
			hdr3:SetPoint("TOPLEFT", parent, "TOPLEFT", 4, py);
			hdr3:SetText("Quality Balance");
			py = py - 18;

			local sliders = { "comfyAA", "comfyVolumeQuality", "comfyShadowResolution", "comfyWaterObjects" };
			for _, cvar in ipairs(sliders) do
				local opt = entryByCvar[cvar];
				if opt and HasCVar(cvar) then
					py = Add(opt, parent, 0, py, CONTENT_WIDTH);
					windowControls[table.getn(windowControls)].isPresetMirror = true;
				end
			end

			heights[t] = py;
		elseif section[1] == "Night" then
			local parent = contents[t];
			local py = heights[t];

			local function NightHeader(text)
				local hdr = parent:CreateFontString(nil, "OVERLAY", "GameFontNormalSmall");
				hdr:SetPoint("TOPLEFT", parent, "TOPLEFT", 4, py - 2);
				hdr:SetText(text);
				py = py - 16;
			end

			NightHeader("Darker Nights");
			if entryByCvar["comfyNightDarknessOn"] and HasCVar("comfyNightDarknessOn") then
				py = Add(entryByCvar["comfyNightDarknessOn"], parent, 0, py, CONTENT_WIDTH);
				windowControls[table.getn(windowControls)].tab = t;
			end

			local nightPresets = {
				{ "25",  "25%",  "Mild darkness (75% ambient light)." },
				{ "50",  "50%",  "Moderate darkness (close to Darker Nights 50%)." },
				{ "75",  "75%",  "Strong darkness (lamps and torches stand out)." },
				{ "100", "100%", "Maximum darkness (pitch dark away from lamps; sky & lamps stay visible)." },
			};
			for idx = 1, table.getn(nightPresets) do
				local p = nightPresets[idx];
				local btn = CreateFrame("Button", "ComfyAtmosphereNightPresetBtn" .. idx, parent, "UIPanelButtonTemplate");
				btn:SetWidth(45);
				btn:SetHeight(20);
				btn:SetPoint("TOPLEFT", parent, "TOPLEFT", 4 + (idx - 1) * 48, py - 2);
				btn:SetText(p[2]);
				GreyButton(btn);
				btn.comfyNightVal = p[1];
				btn.comfyNightTitle = p[2];
				btn.comfyNightDesc = p[3];
				btn:SetScript("OnClick", function()
					if HasCVar("comfyNightDarknessOn") then
						SetCVar("comfyNightDarknessOn", "1");
					end
					if HasCVar("comfyNightDarkness") then
						SetCVar("comfyNightDarkness", this.comfyNightVal);
					end
					WindowRefresh();
				end);
				btn:SetScript("OnEnter", function()
					GameTooltip:SetOwner(this, "ANCHOR_RIGHT");
					GameTooltip:SetText("Darker Nights: " .. this.comfyNightTitle, 1, 1, 1);
					GameTooltip:AddLine(this.comfyNightDesc, NORMAL_FONT_COLOR.r, NORMAL_FONT_COLOR.g, NORMAL_FONT_COLOR.b, 1);
					GameTooltip:Show();
				end);
				btn:SetScript("OnLeave", function() GameTooltip:Hide(); end);
			end
			py = py - 28;

			NightHeader("Darkness & Tint");
			for _, cvar in ipairs({ "comfyNightDarkness", "comfyMoonlight", "comfyNightSky" }) do
				if entryByCvar[cvar] and HasCVar(cvar) then
					py = Add(entryByCvar[cvar], parent, 0, py, CONTENT_WIDTH);
					windowControls[table.getn(windowControls)].tab = t;
				end
			end

			py = py - 4;
			NightHeader("Weather & Indoors");
			for _, cvar in ipairs({ "comfyRainDarkness", "comfyNightWeatherCompat", "comfyNightIndoors", "comfyNightKeepSpells" }) do
				if entryByCvar[cvar] and HasCVar(cvar) then
					py = Add(entryByCvar[cvar], parent, 0, py, CONTENT_WIDTH);
					windowControls[table.getn(windowControls)].tab = t;
				end
			end

			py = py - 4;
			NightHeader("Day / Night Timing");
			for _, cvar in ipairs({ "comfyNightStrength", "comfyNightDusk", "comfyNightDawn", "comfyNightFade" }) do
				if entryByCvar[cvar] and HasCVar(cvar) then
					py = Add(entryByCvar[cvar], parent, 0, py, CONTENT_WIDTH);
					windowControls[table.getn(windowControls)].tab = t;
				end
			end

			heights[t] = py;
		elseif section[1] == "Spells" then
			local parent = contents[t];
			local py = heights[t];

			local function SpellHeader(text)
				local hdr = parent:CreateFontString(nil, "OVERLAY", "GameFontNormalSmall");
				hdr:SetPoint("TOPLEFT", parent, "TOPLEFT", 4, py - 2);
				hdr:SetText(text);
				py = py - 16;
			end

			SpellHeader("Spell Effects");
			if entryByCvar["comfySpells"] and HasCVar("comfySpells") then
				py = Add(entryByCvar["comfySpells"], parent, 0, py, CONTENT_WIDTH);
				windowControls[table.getn(windowControls)].tab = t;
			end

			py = py - 4;
			SpellHeader("Quality & Range");
			for _, cvar in ipairs({ "comfySpellQuality", "comfySpellIntensity", "comfySpellRadius", "comfySpellMaxLights" }) do
				if entryByCvar[cvar] and HasCVar(cvar) then
					py = Add(entryByCvar[cvar], parent, 0, py, CONTENT_WIDTH);
					windowControls[table.getn(windowControls)].tab = t;
				end
			end

			py = py - 4;
			SpellHeader("Sources & Effects");
			for _, cvar in ipairs({ "comfySpellCasting", "comfySpellProjectiles", "comfySpellTotems", "comfySpellAuras", "comfySpellIncludeBuffs", "comfySpellAirGlow", "comfySpellSurface", "comfySpellWeaponEnchants", "comfySpellGroundAoe" }) do
				if entryByCvar[cvar] and HasCVar(cvar) then
					py = Add(entryByCvar[cvar], parent, 0, py, CONTENT_WIDTH);
					windowControls[table.getn(windowControls)].tab = t;
				end
			end

			heights[t] = py;
		elseif WINDOW_SECTIONS[t][1] == "Time" then
			heights[t] = TimeSectionBuild(contents[t], heights[t], CONTENT_WIDTH, t, windowControls);
		end
	end
	-- A "Reset this page" button at the foot of every page (Clouds manages its own dynamic layout).
	if GetCVarDefault then
		for t = 1, count do
			if WINDOW_SECTIONS[t][1] ~= "Clouds" then
				local reset = CreateFrame("Button", "ComfyAtmosphereWindowReset" .. t, contents[t], "UIPanelButtonTemplate");
				reset:SetWidth(120);
				reset:SetHeight(22);
				reset:SetPoint("TOPLEFT", contents[t], "TOPLEFT", 8, heights[t] - 8);
				reset:SetText("Reset this page");
				GreyButton(reset);
				reset.comfyTab = t;
				reset:SetScript("OnClick", function()
					local tabName = WINDOW_SECTIONS[this.comfyTab][1];
					if tabName == "Time" then
						TimeSend("lock", TimeOff());
						TimeSectionRefresh();
					elseif tabName == "Presets" then
						local resetSpellQuality = false;
						for _, control in ipairs(windowControls) do
							if control.isPresetMirror and control.option.type ~= "button" and control.option.cvar then
								local ok, value = pcall(GetCVarDefault, control.option.cvar);
								if ok and value then
									if control.option.cvar == "gxMultisample" then
										ResetMsaaToValue(value);
									else
										SetCVar(control.option.cvar, value);
									end
									if control.option.cvar == "comfySpellQuality" then
										resetSpellQuality = true;
									end
								end
							end
						end
						if resetSpellQuality then
							SyncSpellQualityDefaults();
						end
					else
						local resetSpellQuality = false;
						local videoRestartNeeded = false;
						for _, control in ipairs(windowControls) do
							if not control.isPresetMirror and control.tab == this.comfyTab and control.option.type ~= "button" and control.option.cvar then
								local ok, value = pcall(GetCVarDefault, control.option.cvar);
								if ok and value then
									if control.option.cvar == "gxMultisample" then
										ResetMsaaToValue(value);
									else
										SetCVar(control.option.cvar, value);
									end
									if control.option.cvar == "comfySpellQuality" then
										resetSpellQuality = true;
									end
									if VIDEO_RESTART_CVARS[control.option.cvar] then
										videoRestartNeeded = true;
									end
								end
							end
						end
						if resetSpellQuality then
							SyncSpellQualityDefaults();
						end
						if videoRestartNeeded then
							Say("Reset video settings. Click Apply Video to apply.");
						end
					end
					WindowRefresh();
				end);
				reset:SetScript("OnEnter", function()
					GameTooltip:SetOwner(this, "ANCHOR_RIGHT");
					GameTooltip:SetText("Reset this page", 1, 1, 1);
					if WINDOW_SECTIONS[this.comfyTab][1] == "Time" then
						GameTooltip:AddLine("Switch back to Server time.",
							NORMAL_FONT_COLOR.r, NORMAL_FONT_COLOR.g, NORMAL_FONT_COLOR.b, 1);
					else
						GameTooltip:AddLine("Puts every setting on this page back to its default. Other pages are left as they are.",
							NORMAL_FONT_COLOR.r, NORMAL_FONT_COLOR.g, NORMAL_FONT_COLOR.b, 1);
					end
					GameTooltip:Show();
				end);
				reset:SetScript("OnLeave", WindowTooltipHide);
				heights[t] = heights[t] - 34;
			end
		end
	end
	for t = 1, count do
		contents[t]:SetHeight(-heights[t] + 8);
	end

	local cloudFooter;
	if HasCVar("comfyCloudSky2Speed") and HasCVar("comfyTune") then
		cloudFooter = CreateFrame("Frame", nil, window);
		cloudFooter:SetWidth(CONTENT_WIDTH);
		cloudFooter:SetHeight(26);
		cloudFooter:SetPoint("BOTTOM", window, "BOTTOM", 0, 40);
		Add({ name = "Save Clouds", type = "button", onClick = function()
			SlashCmdList["COMFYATMOS"]("cloud save");
		end }, cloudFooter, 0, 0, CONTENT_WIDTH / 2);
		Add({ name = "Discard Changes", type = "button", onClick = function()
			SlashCmdList["COMFYATMOS"]("cloud discard");
		end }, cloudFooter, CONTENT_WIDTH / 2, 0, CONTENT_WIDTH / 2);
	end

	local function Choose(t)
		local showFooter = cloudFooter and WINDOW_SECTIONS[t][1] == "Clouds";
		if cloudFooter then
			if showFooter then cloudFooter:Show(); else cloudFooter:Hide(); end
		end
		window.comfyBottomOffset = showFooter and 68 or 37;
		panel:SetPoint("BOTTOMRIGHT", window, "BOTTOMRIGHT", -6, window.comfyBottomOffset);
		for k = 1, count do
			contents[k]:Hide();
			if k == t then
				chips[k].sel:Show();
				chips[k].text:SetTextColor(1, 1, 1);
			else
				chips[k].sel:Hide();
				chips[k].text:SetTextColor(0.7, 0.7, 0.7);
			end
		end
		contents[t]:Show();
		scroll:SetScrollChild(contents[t]);
		if refreshCloudLayout then refreshCloudLayout(); end
		scroll:UpdateScrollChildRect();
		getglobal(scroll:GetName() .. "ScrollBar"):SetValue(0);
		window.comfyTab = t;
	end
	Choose(window.comfyTab or 1);

	-- Search results frame: reparents matching non-master settings temporarily while searching.
	local results = CreateFrame("Frame", "ComfyAtmosphereWindowResults", scroll);
	results:SetWidth(CONTENT_WIDTH);
	results:Hide();
	local searching = false;
	local function Place(control, parent, x, y)
		local f = control.frame;
		f:SetParent(parent);
		f:ClearAllPoints();
		f:SetPoint("TOPLEFT", parent, "TOPLEFT", x + control.dx, y + control.dy);
		f:SetFrameLevel(parent:GetFrameLevel() + 1);
		if control.edit then
			control.edit:SetParent(parent);
			control.edit:SetFrameLevel(parent:GetFrameLevel() + 1);
		end
	end
	local function SearchApply()
		local raw = search:GetText() or "";
		local text = string.lower(raw);
		search.hint:SetText(raw == "" and "Search settings" or "");
		if text == "" then
			if searching then
				searching = false;
				for _, control in ipairs(windowControls) do
					if not control.isPresetMirror and ((control.option.cvar and control.option.cvar ~= WINDOW_MASTER) or control.option.isTimeControl or control.option.isOffToggle) then
						Place(control, control.home, control.homeX, control.homeY);
					end
				end
				results:Hide();
				Choose(window.comfyTab or 1);
			end
			return;
		end
		searching = true;
		for k = 1, count do
			contents[k]:Hide();
			chips[k].sel:Hide();
			chips[k].text:SetTextColor(0.7, 0.7, 0.7);
		end
		local y = -4;
		for _, control in ipairs(windowControls) do
			local option = control.option;
			if not control.isPresetMirror and ((option.cvar and option.cvar ~= WINDOW_MASTER) or option.isTimeControl or option.isOffToggle) then
				local hay = string.lower(WindowLabel(option) .. " " .. (option.desc or ""));
				if string.find(hay, text, 1, true) then
					Place(control, results, 0, y);
					control.frame:Show();
					if control.edit then control.edit:Show(); end
					y = y - control.height;
				else
					Place(control, control.home, control.homeX, control.homeY);
				end
			end
		end
		results:SetHeight(-y + 8);
		results:Show();
		scroll:SetScrollChild(results);
		scroll:UpdateScrollChildRect();
		getglobal(scroll:GetName() .. "ScrollBar"):SetValue(0);
	end
	search:SetScript("OnTextChanged", SearchApply);
	search:SetScript("OnEscapePressed", function()
		if this:GetText() ~= "" then
			this:SetText("");
		end
		this:ClearFocus();
	end);
	search:SetScript("OnEnterPressed", function() this:ClearFocus(); end);
	for t = 1, count do
		chips[t]:SetScript("OnClick", function()
			local tab = this.comfyTab;
			if searching then
				search:SetText("");
				SearchApply();
			end
			Choose(tab);
		end);
	end

	-- The values comfyatmos.dll registered the CVars with, which are comfyatmos.ini's. GetCVarDefault is
	-- not in every 1.12 client, so the button is only there where it is.
	if GetCVarDefault then
		local defaults = CreateFrame("Button", "ComfyAtmosphereWindowDefaults", window, "UIPanelButtonTemplate");
		defaults:SetWidth(72);
		defaults:SetHeight(22);
		defaults:SetPoint("BOTTOMLEFT", window, "BOTTOMLEFT", 14, 12);
		defaults:SetText(DEFAULTS or "Defaults");
		GreyButton(defaults);
		defaults:SetScript("OnClick", function()
			local resetSpellQuality = false;
			for _, control in ipairs(windowControls) do
				if not control.isPresetMirror and control.option.type ~= "button" and control.option.cvar and string.sub(control.option.cvar, 1, 5) == "comfy" then
					local ok, value = pcall(GetCVarDefault, control.option.cvar);
					if ok and value then
						SetCVar(control.option.cvar, value);
						if control.option.cvar == "comfySpellQuality" then
							resetSpellQuality = true;
						end
					end
				end
			end
			if resetSpellQuality then
				SyncSpellQualityDefaults();
			end
			WindowRefresh();
		end);
	end
	-- The debug panel (/atmos debug), between the two.
	local debug = CreateFrame("Button", "ComfyAtmosphereWindowDebug", window, "UIPanelButtonTemplate");
	debug:SetWidth(72);
	debug:SetHeight(22);
	debug:SetPoint("BOTTOM", window, "BOTTOM", 0, 12);
	debug:SetText("Debug");
	GreyButton(debug);
	debug:SetScript("OnClick", function() ComfyAtmosphere_DebugToggle(); end);
	local done = CreateFrame("Button", "ComfyAtmosphereWindowDone", window, "UIPanelButtonTemplate");
	done:SetWidth(72);
	done:SetHeight(22);
	done:SetPoint("BOTTOMRIGHT", window, "BOTTOMRIGHT", -14, 12);
	done:SetText(CLOSE or "Close");
	done:SetScript("OnClick", function() window:Hide(); end);

	-- Resizing (no0bi1 eadaf36): bottom-right grip, size saved in ComfyAtmosphereDB.
	local function WindowLayout()
		local winW = window:GetWidth();
		local cw = winW - CONTENT_MARGIN;
		CONTENT_WIDTH = cw;
		search:SetWidth(winW - 48);
		for t = 1, count do
			contents[t]:SetWidth(cw);
		end
		results:SetWidth(cw);
		for _, control in ipairs(windowControls) do
			if control.option and control.option.type ~= "checkbutton" and control.option.type ~= "button" and control.frame then
				control.frame:SetWidth(control.edit and (cw - 86) or (cw - 16));
			end
		end
		LayoutChips();
		scroll:UpdateScrollChildRect();
	end
	window:SetScript("OnSizeChanged", WindowLayout);
	local grip = CreateFrame("Button", "ComfyAtmosphereWindowGrip", window);
	grip:SetWidth(18);
	grip:SetHeight(18);
	grip:SetPoint("BOTTOMRIGHT", window, "BOTTOMRIGHT", -8, 8);
	grip:SetFrameLevel(rim:GetFrameLevel() + 2);
	grip:SetNormalTexture("Interface\\ChatFrame\\UI-ChatIM-SizeGrabber-Up");
	grip:SetPushedTexture("Interface\\ChatFrame\\UI-ChatIM-SizeGrabber-Down");
	grip:SetHighlightTexture("Interface\\ChatFrame\\UI-ChatIM-SizeGrabber-Highlight");
	grip:SetScript("OnMouseDown", function() window:StartSizing("BOTTOMRIGHT"); end);
	grip:SetScript("OnMouseUp", function()
		window:StopMovingOrSizing();
		if not ComfyAtmosphereDB then
			ComfyAtmosphereDB = {};
		end
		ComfyAtmosphereDB.windowW = window:GetWidth();
		ComfyAtmosphereDB.windowH = window:GetHeight();
	end);
	grip:SetScript("OnEnter", function()
		GameTooltip:SetOwner(this, "ANCHOR_RIGHT");
		GameTooltip:SetText("Drag to resize", 1, 1, 1);
		GameTooltip:Show();
	end);
	grip:SetScript("OnLeave", WindowTooltipHide);

	-- ShaguTweaks' dark mode darkens the frames there when it loads, and this window is built later, on the
	-- first /atmos options: it asks for the same. Nothing happens without ShaguTweaks or with dark mode off.
	if ShaguTweaks and ShaguTweaks.DarkenFrame then
		ShaguTweaks.DarkenFrame(window);
	end

	window:Hide();
end

local function WindowToggle()
	if not DllLoaded() then
		DEFAULT_CHAT_FRAME:AddMessage("|cff88cc88atmos|r: comfyatmos.dll is not loaded, so there are no settings to show.");
		return;
	end
	if not window then
		WindowBuild();
	end
	if window:IsShown() then
		window:Hide();
	else
		window:Show();
	end
end

-- /atmos: read and set any comfyatmos.ini value (tune.cpp in comfyatmos.dll). /atmos options is the window
-- above and stays in the addon. The command goes to the DLL in
-- the CVar comfyTune as "<number> <text>"; the DLL answers by registering comfyTuneReply<number>, the
-- count of lines, and comfyTuneReply<number>_1 and on, the lines. CVars stay registered until the
-- client closes, /reload included, so each command takes the next number that has no answer yet.
local tuneNumber = 0;
local tuneWaiting = nil;
local tuneUntil = 0;
-- Commands given while one waits for its answer, sent in order as the answers come (2026-10-04). They were
-- refused ("still waiting for the last answer"): a macro or a test sending several at once lost some, and a
-- test's sun elevation went missing that way.
local tuneQueue = {};
local TuneSend;

-- Notices: lines the DLL starts on its own (the benchmark's start and end, F12), as comfyNotice1, comfyNotice2
-- and on. Those already registered when the addon loads were printed before a /reload, so they are skipped.
local noticeNext = 1;
while HasCVar("comfyNotice" .. noticeNext) do
	noticeNext = noticeNext + 1;
end
local noticeFrame = CreateFrame("Frame");
local noticeWait = 0;
noticeFrame:SetScript("OnUpdate", function()
	noticeWait = noticeWait - arg1;
	if noticeWait > 0 then
		return;
	end
	noticeWait = 0.5;
	local updates = {};
	while HasCVar("comfyNotice" .. noticeNext) do
		local reply = GetCVar("comfyNotice" .. noticeNext);
		local _, _, cvar, before, after = string.find(reply, "^ini%-cvar (comfy%w+) (%S+) (%S+)$");
		if cvar then
			updates[cvar] = { before, after };
		else
			Say(reply);
		end
		noticeNext = noticeNext + 1;
	end
	local synced = false;
	for cvar, values in pairs(updates) do
		if HasCVar(cvar) and GetCVar(cvar) == values[1] then
			SetCVar(cvar, values[2]);
			synced = true;
		end
	end
	if synced then
		WindowRefresh();
	end
end);

local tuneFrame = CreateFrame("Frame");
tuneFrame:Hide();
tuneFrame:SetScript("OnUpdate", function()
	if not tuneWaiting then
		this:Hide();
		return;
	end
	local count = HasCVar("comfyTuneReply" .. tuneWaiting) and tonumber(GetCVar("comfyTuneReply" .. tuneWaiting));
	if count then
		local restoreClouds = false;
		for i = 1, count do
			local name = "comfyTuneReply" .. tuneWaiting .. "_" .. i;
			if HasCVar(name) then
				local reply = GetCVar(name);
				local _, _, cvar, value = string.find(reply, "^cloud%-cvar (comfyCloud%w*) ([%d.e+%-]+)$");
				local _, _, area, revision, fields, name = string.find(reply, "^cloud%-zone (%d+) (%d+) ([%d.e+%-]+ [%d.e+%-]+ [%d.e+%-]+ [%d.e+%-]+ [%d.e+%-]+) (.+)$");
				local _, _, zlId, zlRest = string.find(reply, "^zone%-look (%d+) (.+)$");
				if reply == "cloud-zone-saved" and zoneEditor.save then
					zoneEditor.save:Disable();
					table.insert(tuneQueue, "zone");
				elseif reply == "zone-look-saved" and zoneLookEditor.save then
					zoneLookEditor.save:Disable();
					zoneLookEditor.reset:Disable();
					table.insert(tuneQueue, "zonelook");
				elseif zlId and zoneLookEditor.save then
					local tokens = {};
					for tok in string.gfind(zlRest, "%S+") do
						table.insert(tokens, tok);
					end
					if table.getn(tokens) >= 19 then
						zoneLookEditor.id = zlId;
						local zname = {};
						for ti = 20, table.getn(tokens) do
							table.insert(zname, tokens[ti]);
						end
						zoneLookEditor.title:SetText("Editing " .. table.concat(zname, " ") .. " (Zone " .. zlId .. ")");
						for ci = 1, 5 do
							zoneLookEditor.colours[ci]:SetText(tokens[ci]);
						end
						for ni = 1, 14 do
							zoneLookEditor.fields[ni]:SetText(tokens[5 + ni]);
						end
						zoneLookEditor.save:Enable();
						zoneLookEditor.reset:Enable();
					else
						Say(reply);
					end
				elseif area and zoneEditor.save then
					zoneEditor.area = area;
					zoneEditor.revision = revision;
					zoneEditor.title:SetText("Editing " .. name .. " (shared by its assigned areas)");
					local index = 1;
					for value in string.gfind(fields, "%S+") do
						zoneEditor.fields[index]:SetText(value);
						index = index + 1;
					end
					zoneEditor.save:Enable();
				elseif cvar and HasCVar(cvar) then
					SetCVar(cvar, value);
					restoreClouds = true;
				else
					Say(reply);
				end
			end
		end
		if restoreClouds then
			WindowRefresh();
		end
	elseif GetTime() < tuneUntil then
		return;
	else
		Say("no answer from comfyatmos.dll.");
	end
	tuneWaiting = nil;
	SetCVar("comfyTune", "");
	if table.getn(tuneQueue) > 0 then
		TuneSend(table.remove(tuneQueue, 1));
		return;
	end
	this:Hide();
end);

TuneSend = function(msg)
	repeat
		tuneNumber = tuneNumber + 1;
	until not HasCVar("comfyTuneReply" .. tuneNumber);
	tuneWaiting = tuneNumber;
	tuneUntil = GetTime() + 3;
	SetCVar("comfyTune", tuneNumber .. " " .. (msg or ""));
	tuneFrame:Show();
end;

-- True while an /atmos command waits for its answer or others wait behind it (2026-10-09): the test tool's
-- ComfyTest sends a run of them without a pause and waits on this before its next line.
function ComfyAtmosphere_TuneBusy()
	return tuneWaiting ~= nil or table.getn(tuneQueue) > 0;
end

SLASH_COMFYATMOS1 = "/atmos";
-- /atmos stats: comfyatmos.dll's figures on screen, for finding faults. The DLL writes them into the CVar
-- comfyStats once a second as name=value; pairs, padded with spaces, and this lays them out in sections.
-- /atmos debug: a panel of buttons for finding faults (probe, stats, debug view, trace, benchmark), and the time
-- of day.
-- Every action can be put on a key in Key Bindings > ComfyAtmosphere (Bindings.xml), with no key bound at first.
-- comfyatmos.dll's own keys (F11, F12, Ctrl+PageUp and the rest) are read past the game's key bindings, so they
-- are off unless the debug panel's Developer keys box is ticked (2026-10-07).

BINDING_HEADER_COMFYATMOSPHERE           = "ComfyAtmosphere";
BINDING_NAME_COMFYATMOSPHERE_PROBE       = "Probe (log one frame)";
BINDING_NAME_COMFYATMOSPHERE_STATS       = "Show or hide the stats";
BINDING_NAME_COMFYATMOSPHERE_DEBUG       = "Show or hide the debug panel";
BINDING_NAME_COMFYATMOSPHERE_RELOAD      = "Read comfyatmos.ini again";
BINDING_NAME_COMFYATMOSPHERE_RAYS        = "Sun rays on or off";
BINDING_NAME_COMFYATMOSPHERE_VOLUME      = "Volumetric light on or off";
BINDING_NAME_COMFYATMOSPHERE_BENCH       = "Run the benchmark";
BINDING_NAME_COMFYATMOSPHERE_TIME_LATER  = "Time of day later";
BINDING_NAME_COMFYATMOSPHERE_TIME_EARLIER = "Time of day earlier";
BINDING_NAME_COMFYATMOSPHERE_DAYNIGHT    = "Day or night";

-- The debug views, as kDebugViews in comfyatmos's cvars.cpp and the Debug View slider's tooltip above: keep
-- the three in the same order. The first is view 0.
local DEBUG_VIEWS = {
	"off",
	"volumetric light: the glow alone",
	"volumetric light: share of each line in sun",
	"volumetric light: the shadow map",
	"volumetric light: the depth it reads",
	"sun shadows: the shade alone",
	"lamps: the glow alone",
	"lamps: the distance read",
	"lamps: the light on surfaces alone",
	"sun rays: the mask",
	"sun rays: the rays alone",
	"sun rays: the sky kept before the clouds",
	"fog: how much gets through (white = clear)",
	"fog: the sky's light on it alone",
	"fog: where mist collects (low ground, water)",
	"sun shadows: the bodies it finds",
	"water: as drawn, over what lies under it: magenta the far slice, orange untextured draws, cyan terrain past 80 yards",
	"water: the foam alone",
	"water: the wet sand alone",
	"water: what lies under it (red: the far terrain, blue: only sky behind)",
	"water: ripples (red, green) and the wake (blue)",
	"water: the game's own water drawn (red), other liquid (magenta), ours off",
	"water: the height over the water, in contours every 0.1 yards (green above, red below, blue the dry cells)",
	"water: the slope the swash uses (dark to bright up to 0.3, a line every 0.05)",
	"sun shadows: where the shade comes from (red solid, green leaves, blue hills)",
	"sun shadows: shade taken off behind a hill (red solid, green leaves, blue where the check runs)",
	"sun shadows: the hill check's depths (red the solid caster before the hill, green behind it, blue the point behind the hill)",
	"water: the drawn foam (white) over its age (red), the open water's foam (blue)",
	"sun shadows: the water it finds (blue: the water's depth over a bed, grey: none, so the shade falls on what the depth shows)",
	"water: the depth under it (0 to 256 yards, blue to red, a line at 1, 2, 4, 8 ... 256; hatched: the map's depth)",
	"grass: the bend (black still, white the tips; blue where it comes from the texture)",
	"clouds: the shapes (red), the layer (blue)",
	"water: each foam by its source (red the shore, green round objects, blue the wake, yellow open water, white the lip and the ripples)",
	"water: the game's rain splashes left out; its other particles red under the water, green above",
	"sun: dots where the effects take it: yellow the light, red the shadows' sun, blue the other moon, white the sky's own sprites",
	"water: what draws each pixel (grey our water, yellow the shore, red the bed bare under water, cyan foam, green glint, white not a number; dots in their own colour: none of ours)",
	"water: the waves (red the slope, full at 0.2; green the swell's height, half where flat, a yard up full; blue the whitecaps)",
	"water: the mix (red the reflection's share x5, green what gets through to the bed, blue the path under the surface, full at 10 yards)",
};

local PANEL_BACKDROP = {
	bgFile = "Interface\\Tooltips\\UI-Tooltip-Background",
	edgeFile = "Interface\\Tooltips\\UI-Tooltip-Border",
	tile = true, tileSize = 16, edgeSize = 16,
	insets = { left = 4, right = 4, top = 4, bottom = 4 },
};

-- A small panel that can be dragged, with a title and a close button.
local function PanelMake(name, title, width, x, y)
	local f = CreateFrame("Frame", name, UIParent);
	f:SetWidth(width);
	f:SetHeight(100);
	f:SetPoint("TOPLEFT", UIParent, "TOPLEFT", x, y);
	f:SetBackdrop(PANEL_BACKDROP);
	f:SetBackdropColor(0, 0, 0, 0.75);
	f:SetBackdropBorderColor(0.6, 0.6, 0.6, 1);
	f:SetFrameStrata("MEDIUM");
	f:EnableMouse(true);
	f:SetMovable(true);
	f:RegisterForDrag("LeftButton");
	f:SetScript("OnDragStart", function() this:StartMoving(); end);
	f:SetScript("OnDragStop", function() this:StopMovingOrSizing(); end);
	local t = f:CreateFontString(nil, "OVERLAY", "GameFontNormal");
	t:SetPoint("TOPLEFT", f, "TOPLEFT", 12, -10);
	t:SetText(title);
	local close = CreateFrame("Button", name .. "Close", f, "UIPanelCloseButton");
	close:SetPoint("TOPRIGHT", f, "TOPRIGHT", 0, 0);
	f:Hide();
	return f;
end

-- ---- the stats panel ------------------------------------------------------------------------------

local STATS_ROWS = 40;
local statsFrame = nil;
local statsLastRealZone, statsLastZone, statsLastSubZone = nil, nil, nil;
local statsMapDirty = true;

local function StatsParse(raw)
	local v = {};
	for k, val in string.gfind(raw, "([^;=]+)=([^;]*)") do
		v[k] = val;
	end
	return v;
end

-- The rows to show: { header } or { label, value, warn }.
local function StatsRows(v)
	local rows = {};
	local function G(k)
		return v[k] or "?";
	end
	local function Head(text)
		table.insert(rows, { text });
	end
	local function Row(label, value, warn)
		table.insert(rows, { label, value, warn });
	end

	Head("Position");
	local zone = GetRealZoneText() or "";
	local rawZone = GetZoneText() or "";
	local sub = GetSubZoneText() or "";
	Row("Zone", (sub ~= "" and sub ~= zone) and (zone .. ", " .. sub) or zone);
	if zone ~= statsLastRealZone or rawZone ~= statsLastZone or sub ~= statsLastSubZone then
		statsLastRealZone = zone;
		statsLastZone = rawZone;
		statsLastSubZone = sub;
		statsMapDirty = true;
	end
	if statsMapDirty and not (WorldMapFrame and WorldMapFrame:IsVisible()) then
		SetMapToCurrentZone();
		statsMapDirty = false;
	end
	local mx, my = GetPlayerMapPosition("player");
	if mx and my and (mx > 0 or my > 0) then
		Row("Map", string.format("%.1f, %.1f", mx * 100, my * 100));
	end
	if v.pos == "1" then
		Row("World", G("x") .. ", " .. G("y") .. ", " .. G("z") .. ((v.map and v.map ~= "") and ("  (" .. v.map .. ")") or ""));
	end
	-- The DLL's indoor test (MapIndoors): the answer, and the step that decided it.
	Row("Inside building", v["in"] == "1" and "true" or (v["in"] == "0" and "false" or "?"));
	local _, _, building, reason = string.find(G("inwhy"), "^(.-): (.*)$");
	if building then
		Row("Building", building);
		Row("Why", reason);
	else
		Row("Why", G("inwhy"));
	end

	Head("Frame");
	Row("Frame rate", G("fps") .. " fps");

	-- The sun three ways, in degrees (azimuth, elevation): what the sky shows (or the clock, before the sky
	-- is seen), the glided sun that the light, the rays, the water and the fog use, and the held sun the
	-- shadow maps are drawn with.
	Head("Sun");
	Row("Game time", G("gametime"));
	Row("Measured (" .. G("sunsrc") .. ")", G("sunmaz") .. ", " .. G("sunmel"));
	Row("Glided (light, water)", G("sungaz") .. ", " .. G("sungel"));
	if v.sunheld == "1" then
		Row("Held (shadows)", G("sunhaz") .. ", " .. G("sunhel"));
		local ago = tonumber(v.sunstepago) or -1;
		Row("Shadow steps", G("sunsteps") .. " in the last second, the last " ..
			(ago >= 0 and string.format("%.1f s ago", ago) or "never") .. "  (step " .. G("sunstep") .. " deg)",
			(tonumber(v.sunsteps) or 0) > 0);
	else
		Row("Held (shadows)", "not drawn yet");
	end

	Head("Shadow casters");
	Row("Held", G("held") .. "  (" .. G("models") .. " models, " .. G("fixed") .. " buildings)");
	Row("Moving", G("moving"));
	Row("Drawn into the map", G("drawn"));
	Row("Recorded a frame", G("rec") .. " of " .. G("seen") .. " draws");
	Row("Turned away a frame", "depth writes off " .. G("zw") .. ", blended " .. G("blend") .. ", dynamic " .. G("dyn"));

	Head("Last second");
	Row("Added", G("added"));
	Row("Dropped", G("dropped") .. "  (aged " .. G("dage") .. ", in view " .. G("dview") .. ", overwritten " .. G("dover") .. ")");

	Head("Within 40 yards of you");
	Row("Added", G("nadd"));
	Row("Dropped", G("ndrop"), (tonumber(v.ndrop) or 0) > 0);
	if v.nwhy and v.nwhy ~= "" then
		Row("Why", v.nwhy);
	end
	Row("Refused (map files)", G("nref"));

	Head("Fog");
	if v.fog == "1" then
		Row("Density", G("fogd") .. " a yard  (x" .. G("morning") .. " at this hour)");
		local ground = G("ground");
		if (tonumber(v.notile) or 0) > 0 then
			ground = ground .. "  (" .. v.notile .. " cells without a tile)";
		end
		Row("Ground", ground);
		Row("Wet cells", G("wet"));
		Row("Patches", v.patches == "1" and "on" or "off");
	else
		Row("Fog", v.fog and "off" or "?");
	end
	return rows;
end

local function StatsBuild()
	local f = PanelMake("ComfyAtmosphereStats", "Atmosphere stats", 420, 20, -120);
	f.labels, f.values = {}, {};
	for i = 1, STATS_ROWS do
		local label = f:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall");
		label:SetPoint("TOPLEFT", f, "TOPLEFT", 14, -26 - (i - 1) * 13);
		label:SetJustifyH("LEFT");
		local value = f:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall");
		value:SetPoint("TOPLEFT", f, "TOPLEFT", 140, -26 - (i - 1) * 13);
		value:SetWidth(270);
		value:SetJustifyH("LEFT");
		f.labels[i], f.values[i] = label, value;
	end
	local wait = 0;
	f:RegisterEvent("ZONE_CHANGED");
	f:RegisterEvent("ZONE_CHANGED_INDOORS");
	f:RegisterEvent("ZONE_CHANGED_NEW_AREA");
	f:SetScript("OnEvent", function()
		statsMapDirty = true;
	end);
	f:SetScript("OnShow", function()
		statsMapDirty = true;
	end);
	f:SetScript("OnUpdate", function()
		wait = wait - arg1;
		if wait > 0 then
			return;
		end
		wait = 0.25;
		local raw = string.gsub(GetCVar("comfyStats") or "", "%s+$", "");
		local rows;
		if raw == "" then
			rows = { { "Waiting for comfyatmos.dll (a second)..." } };
		else
			rows = StatsRows(StatsParse(raw));
		end
		local n = table.getn(rows);
		for i = 1, STATS_ROWS do
			local r = rows[i];
			local label, value = this.labels[i], this.values[i];
			if not r or i > n then
				label:SetText("");
				value:SetText("");
			elseif r[2] == nil then
				label:SetText(r[1]);
				label:SetTextColor(1, 0.82, 0);          -- a section: gold
				value:SetText("");
			else
				label:SetText(r[1]);
				label:SetTextColor(0.7, 0.7, 0.7);
				value:SetText(r[2]);
				if r[3] then
					value:SetTextColor(1, 0.5, 0.25);    -- worth a look: orange
				else
					value:SetTextColor(1, 1, 1);
				end
			end
		end
		this:SetHeight(26 + math.min(n, STATS_ROWS) * 13 + 12);
	end);
	return f;
end

function ComfyAtmosphere_StatsToggle()
	if not HasCVar("comfyStats") then
		Say("this comfyatmos.dll has no stats.");
		return;
	end
	if not statsFrame then
		statsFrame = StatsBuild();
	end
	if statsFrame:IsShown() then
		statsFrame:Hide();
	else
		-- The DLL writes into the CVar's own string, so it must hold 1000 characters (kStatsLen in cvars.cpp). The game saves it in
		-- Config.wtf, and at the next start it came back empty, with no room: it is set again here.
		SetCVar("comfyStats", string.rep(" ", 1000));
		statsFrame:Show();
	end
end

function ComfyAtmosphere_Command(command)
	SlashCmdList["COMFYATMOS"](command);
end

-- ---- the debug panel ------------------------------------------------------------------------------

local debugFrame = nil;
local traceOn = false;

function ComfyAtmosphere_Probe()
	SlashCmdList["COMFYATMOS"]("probe");
end

local function DebugButton(f, name, text, width, x, y, onClick)
	local b = CreateFrame("Button", "ComfyAtmosphereDebug" .. name, f, "UIPanelButtonTemplate");
	b:SetWidth(width);
	b:SetHeight(22);
	b:SetPoint("TOPLEFT", f, "TOPLEFT", x, y);
	b:SetText(text);
	b:SetScript("OnClick", onClick);
	return b;
end

local function DebugViewNow()
	local v = tonumber(GetCVar("comfyDebugView") or "0") or 0;
	return math.max(0, math.min(v, table.getn(DEBUG_VIEWS) - 1));
end

local function DebugRefresh()
	if not debugFrame then
		return;
	end
	local v = DebugViewNow();
	debugFrame.view:SetText("View " .. v .. ": " .. DEBUG_VIEWS[v + 1]);
	ComfyAtmosphereDebugTrace:SetText(traceOn and "Trace: on" or "Trace: off");

	if HasCVar("comfyHotkeys") then
		ComfyAtmosphereDebugHotkeys:SetChecked(GetCVar("comfyHotkeys") == "1");
	end
end

local function DebugViewStep(step)
	local count = table.getn(DEBUG_VIEWS);
	SetCVar("comfyDebugView", math.mod(DebugViewNow() + step + count, count));
	DebugRefresh();
end

local function DebugBuild()
	local f = PanelMake("ComfyAtmosphereDebug", "Atmosphere debug", 300, 400, -120);
	DebugButton(f, "Probe", "Probe", 132, 12, -30, function() ComfyAtmosphere_Probe(); end);
	DebugButton(f, "Stats", "Stats", 132, 152, -30, function() ComfyAtmosphere_StatsToggle(); end);
	DebugButton(f, "Bench", "Benchmark", 132, 12, -56, function() SlashCmdList["COMFYATMOS"]("bench"); end);
	DebugButton(f, "Trace", "Trace: off", 132, 152, -56, function()
		-- The next probe also traces 180 frames, line by line. The game runs slowly while it does.
		traceOn = not traceOn;
		SlashCmdList["COMFYATMOS"]("general.trace " .. (traceOn and "1" or "0"));
		DebugRefresh();
	end);
	local heading = f:CreateFontString(nil, "OVERLAY", "GameFontNormalSmall");
	heading:SetPoint("TOPLEFT", f, "TOPLEFT", 14, -88);
	heading:SetText("Debug view");
	DebugButton(f, "Prev", "<", 30, 12, -102, function() DebugViewStep(-1); end);
	DebugButton(f, "Next", ">", 30, 254, -102, function() DebugViewStep(1); end);
	local view = f:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall");
	view:SetPoint("TOPLEFT", f, "TOPLEFT", 48, -102);
	view:SetWidth(200);
	view:SetHeight(22);
	view:SetJustifyH("CENTER");
	f.view = view;

	-- comfyatmos.dll's own keys, read past the game's key bindings ([general] hotkeys). A control CVar, so the
	-- game keeps it in Config.wtf.
	local hotkeys = CreateFrame("CheckButton", "ComfyAtmosphereDebugHotkeys", f, "UICheckButtonTemplate");
	hotkeys:SetPoint("TOPLEFT", f, "TOPLEFT", 10, -134);
	hotkeys:SetWidth(24);
	hotkeys:SetHeight(24);
	ComfyAtmosphereDebugHotkeysText:SetText("Developer keys (F11, F12, Ctrl+PageUp)");
	hotkeys:SetScript("OnClick", function()
		if not HasCVar("comfyHotkeys") then
			Say("this comfyatmos.dll has no Developer keys switch: its keys are always on.");
			return;
		end
		SetCVar("comfyHotkeys", this:GetChecked() and "1" or "0");
	end);
	f:SetHeight(170);

	local wait = 0;
	f:SetScript("OnUpdate", function()
		wait = wait - arg1;
		if wait > 0 then
			return;
		end
		wait = 0.1;
		DebugRefresh();
	end);
	return f;
end

function ComfyAtmosphere_DebugToggle()
	if not DllLoaded() then
		Say("comfyatmos.dll is not loaded.");
		return;
	end
	if not debugFrame then
		debugFrame = DebugBuild();
	end
	if debugFrame:IsShown() then
		debugFrame:Hide();
	else
		debugFrame:Show();
		DebugRefresh();
	end
end

SlashCmdList["COMFYATMOS"] = function(msg)
	local command = string.lower((string.gsub(msg or "", "^%s*(.-)%s*$", "%1")));
	-- /atmos alone opens the settings window, as /atmos options does (2026-10-14, the owner); /atmos help lists the
	-- commands.
	if command == "" or command == "options" then
		WindowToggle();
		return;
	end
	if command == "stats" then
		ComfyAtmosphere_StatsToggle();
		return;
	end
	if command == "debug" then
		ComfyAtmosphere_DebugToggle();
		return;
	end
	if command == "help" then
		Say("/atmos: the settings window. /atmos debug: buttons for finding faults. /atmos stats: figures on screen.");
	end
	if not HasCVar("comfyTune") then
		Say("this comfyatmos.dll has no /atmos. It needs the version from 2026-09-29 or later.");
		return;
	end
	if tuneWaiting then
		table.insert(tuneQueue, msg or "");
		return;
	end
	TuneSend(msg);
end;

-- The round shadow the game draws under each character and creature. The CVar shadowLOD ("Unit shadow
-- LOD", default 1) turns it off at 0; showShadow, which looks like the switch, is a console command that
-- does not (both measured 2026-09-29). It is off while the sun shadows draw, which is while Volumetric
-- Light and Sun Shadows are both ticked, and at the game's default otherwise.
--
-- At logout it goes back to the default, so the client does not save the 0 to Config.wtf: with the mod
-- removed, the round shadow comes back. VARIABLES_LOADED turns it off again at the next login.
local unitShadowOff = nil;

local function SyncUnitShadow(logout)
	if not HasCVar("shadowLOD") then
		return;
	end
	local off = not logout and GetCVar("comfyVolume") == "1" and HasCVar("comfySunShadows")
		and GetCVar("comfySunShadows") == "1"
		and (not HasCVar("comfySunShadowsUnits") or GetCVar("comfySunShadowsUnits") == "1")
		and (not HasCVar("comfyAtmosphere") or GetCVar("comfyAtmosphere") == "1");
	if off == unitShadowOff then
		return;
	end
	unitShadowOff = off;
	local val = off and "0" or (GetCVarDefault and GetCVarDefault("shadowLOD") or "1");
	SetCVar("shadowLOD", val);
end

-- Terrain shadows (the CVar mapShadows): the terrain's baked shadow disagrees with ours, so while effects are on
-- it is held at 0 unless Game Terrain Shadows is ticked. Restored on logout / off.
local mapShadowsSaved = nil;
local mapShadowsApplied = false;

local function SyncMapShadows(logout)
	if not ConsoleExec then
		return;
	end
	local now = GetCVar("mapShadows");
	if now == nil then
		return;
	end
	local on = not logout and (not HasCVar("comfyAtmosphere") or GetCVar("comfyAtmosphere") == "1")
		and not (HasCVar("comfyGameTerrainShadows") and GetCVar("comfyGameTerrainShadows") == "1");
	if on then
		if now ~= "0" or not mapShadowsApplied then
			if mapShadowsSaved == nil and now ~= "0" then
				mapShadowsSaved = now;
			end
			mapShadowsApplied = true;
			ConsoleExec("mapShadows 0");
		end
	elseif mapShadowsApplied then
		ConsoleExec("mapShadows " .. (mapShadowsSaved or now or "0"));
		mapShadowsSaved = nil;
		mapShadowsApplied = false;
	end
end

-- Off as ghost / Off in instances: saved in ComfyAtmosphereDB. deadForced is true only while this code holds
-- comfyAtmosphere at 0, so a master toggled off manually is never turned back on.
local deadForced = false;
local INSTANCE_ZONES = {};
for _, zone in ipairs({
	"Ragefire Chasm", "Wailing Caverns", "The Deadmines", "Shadowfang Keep", "Blackfathom Deeps",
	"The Stockade", "Gnomeregan", "Razorfen Kraul", "Razorfen Downs", "Scarlet Monastery", "Uldaman",
	"Zul'Farrak", "Maraudon", "The Temple of Atal'Hakkar", "Blackrock Depths", "Blackrock Spire",
	"Dire Maul", "Scholomance", "Stratholme", "Molten Core", "Blackwing Lair", "Onyxia's Lair",
	"Zul'Gurub", "Ruins of Ahn'Qiraj", "Ahn'Qiraj", "Temple of Ahn'Qiraj", "Naxxramas",
	"Warsong Gulch", "Arathi Basin", "Alterac Valley",
	"Stormwind Vault", "Hateforge Quarry", "Dragonmaw Retreat", "Lower Karazhan Halls", "Karazhan",
	"Gilneas City", "Crescent Grove", "The Black Morass", "Emerald Sanctum", "Tower of Karazhan",
	"Karazhan Crypt", "Stormwrought Ruins", "Glittermurk Mines", "Timbermaw Hold",
}) do
	INSTANCE_ZONES[zone] = true;
end

local function InInstance()
	if IsInInstance then
		local inside = IsInInstance();
		return inside and inside ~= 0 and true or false;
	end
	return INSTANCE_ZONES[GetRealZoneText() or ""] and true or false;
end

function ComfyAtmosphereSyncDead(logout)
	if not HasCVar("comfyAtmosphere") then
		return;
	end
	local db = ComfyAtmosphereDB;
	local want = not logout and db and ((db.offWhenDead and UnitIsGhost("player"))
		or (db.offInInstances and InInstance())) and true or false;
	if want and not deadForced then
		if GetCVar("comfyAtmosphere") == "1" then
			deadForced = true;
			SetCVar("comfyAtmosphere", "0");
			if WindowRefresh then
				WindowRefresh();
			end
		end
	elseif not want and deadForced then
		deadForced = false;
		SetCVar("comfyAtmosphere", "1");
		if WindowRefresh then
			WindowRefresh();
		end
	end
end

local syncFrame = CreateFrame("Frame");
syncFrame:Hide();
local syncWait = 0;
syncFrame:SetScript("OnUpdate", function()
	syncWait = syncWait - arg1;
	if syncWait > 0 then
		return;
	end
	syncWait = 0.5;
	SyncUnitShadow(false);
	SyncMapShadows(false);
	ComfyAtmosphereSyncDead(false);
end);

-- The minimap button (2026-10-17, the owner). Left-click opens the settings window, as /atmos does.
-- Right-click opens a menu: the settings window, the debug panel, the stats and the probe. Drag moves
-- the button around the minimap's edge, and ComfyAtmosphereDB.minimapAngle keeps the place, in degrees
-- from the right, counter-clockwise. The button is made only when the DLL is loaded, as the page is.
local MINIMAP_RADIUS = 80;
local minimapButton = nil;
local MinimapButtonApply;

local function MinimapButtonPlace()
	local angle = math.rad(ComfyAtmosphereDB.minimapAngle);
	minimapButton:ClearAllPoints();
	minimapButton:SetPoint("CENTER", Minimap, "CENTER",
		MINIMAP_RADIUS * math.cos(angle), MINIMAP_RADIUS * math.sin(angle));
end

-- This client may lack UIDropDownMenu_CreateInfo (the 1.12 menu takes a plain table).
local function MenuInfo()
	if UIDropDownMenu_CreateInfo then
		return UIDropDownMenu_CreateInfo();
	end
	return {};
end

-- A page in the ClassicAPI (or any Interface Options style) panel, for clients without the Video >
-- Atmosphere page: a button that opens the settings window and a minimap button toggle.
local function AddOptionsPage()
	local panel = CreateFrame("Frame", "ComfyAtmosphereOptionsPanel", UIParent);
	panel.name = "ComfyAtmosphere";
	local title = panel:CreateFontString(nil, "ARTWORK", "GameFontNormalLarge");
	title:SetPoint("TOPLEFT", panel, "TOPLEFT", 16, -16);
	title:SetText("ComfyAtmosphere");
	local text = panel:CreateFontString(nil, "ARTWORK", "GameFontHighlight");
	text:SetPoint("TOPLEFT", title, "BOTTOMLEFT", 0, -8);
	text:SetText("Fog, light, shadow, water and grass settings. Also /atmos.");
	local button = CreateFrame("Button", "ComfyAtmosphereOptionsOpen", panel, "UIPanelButtonTemplate");
	button:SetWidth(180);
	button:SetHeight(24);
	button:SetPoint("TOPLEFT", text, "BOTTOMLEFT", 0, -12);
	button:SetText("Open settings");
	button:SetScript("OnClick", function()
		if not window or not window:IsShown() then
			WindowToggle();
		end
	end);
	-- A toggle for the minimap button; ComfyAtmosphereDB.minimapHidden keeps the choice.
	local ok, check = pcall(CreateFrame, "CheckButton", "ComfyAtmosphereOptionsMinimap", panel, "OptionsCheckButtonTemplate");
	if ok and check then
		check:SetPoint("TOPLEFT", button, "BOTTOMLEFT", 0, -12);
		local label = getglobal("ComfyAtmosphereOptionsMinimapText");
		if label then
			label:SetText("Show minimap button");
		end
		check:SetScript("OnShow", function()
			this:SetChecked(not (ComfyAtmosphereDB and ComfyAtmosphereDB.minimapHidden));
		end);
		check:SetScript("OnClick", function()
			if not ComfyAtmosphereDB then
				ComfyAtmosphereDB = {};
			end
			ComfyAtmosphereDB.minimapHidden = not this:GetChecked() and true or nil;
			MinimapButtonApply();
		end);
	end
	if InterfaceOptions_AddCategory then
		InterfaceOptions_AddCategory(panel);
		return true;
	elseif Settings and Settings.RegisterCanvasLayoutCategory and Settings.RegisterAddOnCategory then
		Settings.RegisterAddOnCategory(Settings.RegisterCanvasLayoutCategory(panel, panel.name));
		return true;
	end
	return false;
end

local function MinimapMenuInit()
	local entries = {
		{ "Options", WindowToggle, window and window:IsShown() },
		{ "Debug", ComfyAtmosphere_DebugToggle, debugFrame and debugFrame:IsShown() },
		{ "Stats", ComfyAtmosphere_StatsToggle, statsFrame and statsFrame:IsShown() },
		{ "Probe", ComfyAtmosphere_Probe },
	};
	-- Every row keeps the room for a tick, Probe and the title too: the client moves the text of a row
	-- with notCheckable 27 pixels to the left, out of line with the others.
	local info = MenuInfo();
	info.text = "Atmosphere";
	info.isTitle = 1;
	UIDropDownMenu_AddButton(info);
	for _, entry in ipairs(entries) do
		info = MenuInfo();
		info.text = entry[1];
		info.func = entry[2];
		info.checked = entry[3] and 1 or nil;
		UIDropDownMenu_AddButton(info);
	end
end

local function MinimapButtonBuild()
	if minimapButton then
		return;
	end
	if not ComfyAtmosphereDB then
		ComfyAtmosphereDB = {};
	end
	if not ComfyAtmosphereDB.minimapAngle then
		ComfyAtmosphereDB.minimapAngle = 200;
	end

	local b = CreateFrame("Button", "ComfyAtmosphereMinimapButton", Minimap);
	minimapButton = b;
	b:SetWidth(31);
	b:SetHeight(31);
	b:SetFrameStrata("MEDIUM");
	b:SetFrameLevel(8);
	b:SetHighlightTexture("Interface\\Minimap\\UI-Minimap-ZoomButton-Highlight");
	local icon = b:CreateTexture(nil, "BACKGROUND");
	icon:SetTexture("Interface\\Icons\\Spell_Nature_MoonGlow");
	icon:SetWidth(20);
	icon:SetHeight(20);
	icon:SetPoint("TOPLEFT", b, "TOPLEFT", 7, -5);
	local border = b:CreateTexture(nil, "OVERLAY");
	border:SetTexture("Interface\\Minimap\\MiniMap-TrackingBorder");
	border:SetWidth(53);
	border:SetHeight(53);
	border:SetPoint("TOPLEFT", b, "TOPLEFT", 0, 0);

	local menu = nil;
	if UIDropDownMenu_Initialize and ToggleDropDownMenu then
		menu = CreateFrame("Frame", "ComfyAtmosphereMinimapMenu", UIParent, "UIDropDownMenuTemplate");
		UIDropDownMenu_Initialize(menu, MinimapMenuInit, "MENU");
	end

	b:RegisterForClicks("LeftButtonUp", "RightButtonUp");
	b:RegisterForDrag("LeftButton");
	b:SetScript("OnClick", function()
		GameTooltip:Hide();
		if arg1 == "RightButton" and menu then
			ToggleDropDownMenu(1, nil, menu, "cursor");
		else
			if CloseDropDownMenus then
				CloseDropDownMenus();
			end
			WindowToggle();
		end
	end);
	b:SetScript("OnDragStart", function()
		GameTooltip:Hide();
		this:SetScript("OnUpdate", function()
			local mx, my = Minimap:GetCenter();
			local px, py = GetCursorPosition();
			local scale = Minimap:GetEffectiveScale();
			ComfyAtmosphereDB.minimapAngle = math.deg(math.atan2(py / scale - my, px / scale - mx));
			MinimapButtonPlace();
		end);
	end);
	b:SetScript("OnDragStop", function()
		this:SetScript("OnUpdate", nil);
	end);
	b:SetScript("OnEnter", function()
		GameTooltip:SetOwner(this, "ANCHOR_LEFT");
		GameTooltip:SetText("Atmosphere", 1, 1, 1);
		GameTooltip:AddLine("Click: settings", NORMAL_FONT_COLOR.r, NORMAL_FONT_COLOR.g, NORMAL_FONT_COLOR.b);
		GameTooltip:AddLine("Right-click: options, debug, stats, probe",
			NORMAL_FONT_COLOR.r, NORMAL_FONT_COLOR.g, NORMAL_FONT_COLOR.b);
		GameTooltip:AddLine("Drag: move", NORMAL_FONT_COLOR.r, NORMAL_FONT_COLOR.g, NORMAL_FONT_COLOR.b);
		GameTooltip:Show();
	end);
	b:SetScript("OnLeave", function() GameTooltip:Hide(); end);

	MinimapButtonPlace();
	MinimapButtonApply();
end

-- Shows or hides the button as ComfyAtmosphereDB.minimapHidden says.
MinimapButtonApply = function()
	if not minimapButton then
		return;
	end
	if ComfyAtmosphereDB and ComfyAtmosphereDB.minimapHidden then
		GameTooltip:Hide();
		minimapButton:Hide();
	else
		minimapButton:Show();
	end
end

local frame = CreateFrame("Frame");
frame:RegisterEvent("VARIABLES_LOADED");
frame:RegisterEvent("PLAYER_ENTERING_WORLD");
frame:RegisterEvent("PLAYER_LOGOUT");
frame:SetScript("OnEvent", function()
	if event == "VARIABLES_LOADED" then
		if ComfyAtmosphere_InitPresetDefaults then
			ComfyAtmosphere_InitPresetDefaults();
		end
	end
	if not DllLoaded() then
		return;
	end
	if event == "PLAYER_LOGOUT" then
		syncFrame:Hide();
		ComfyAtmosphereSyncDead(true);
		SyncUnitShadow(true);
		SyncMapShadows(true);
		if HasCVar("comfyTimeSet") then
			SetCVar("comfyTimeSet", "");
		end
		return;
	end
	if event == "PLAYER_ENTERING_WORLD" then
		if HasCVar("comfyGxPrepare") then
			SetCVar("comfyGxPrepare", "0");
		end
		SyncUnitShadow(false);
		return;
	end
	if HasCVar("comfyGxPrepare") then
		SetCVar("comfyGxPrepare", "0");
	end
	if not AddControls() and not AddOptionsPage() then
		DEFAULT_CHAT_FRAME:AddMessage(
			"|cff88cc88comfyatmosphere|r: this client's options panel has no page for the settings. "
			.. "Type /atmos to open them.");
	end
	SyncMapShadows(false);
	MinimapButtonBuild();
	syncFrame:Show();
end);

-- Send the local player's active cast/channel name to comfyatmos.dll (comfyCast) so shared
-- spell textures (e.g. warlock drains) can pick the right dynamic light hue.
local castHintFrame = CreateFrame("Frame");
castHintFrame:RegisterEvent("SPELLCAST_START");
castHintFrame:RegisterEvent("SPELLCAST_STOP");
castHintFrame:RegisterEvent("SPELLCAST_FAILED");
castHintFrame:RegisterEvent("SPELLCAST_INTERRUPTED");
castHintFrame:RegisterEvent("SPELLCAST_CHANNEL_START");
castHintFrame:RegisterEvent("SPELLCAST_CHANNEL_STOP");
castHintFrame:SetScript("OnEvent", function()
	if not HasCVar("comfyCast") then
		return;
	end
	if event == "SPELLCAST_START" and arg1 and arg1 ~= "" then
		pcall(SetCVar, "comfyCast", tostring(arg1));
	elseif event == "SPELLCAST_CHANNEL_START" then
		local _, cls = UnitClass("player");
		if cls == "PRIEST" then
			pcall(SetCVar, "comfyCast", "Mind Flay");
		elseif cls == "MAGE" then
			pcall(SetCVar, "comfyCast", "Arcane Missiles");
		elseif cls == "WARLOCK" then
			pcall(SetCVar, "comfyCast", "channel:warlock");
		end
	elseif event == "SPELLCAST_STOP" or event == "SPELLCAST_FAILED" or event == "SPELLCAST_INTERRUPTED" or event == "SPELLCAST_CHANNEL_STOP" then
		pcall(SetCVar, "comfyCast", "");
	end
end);
