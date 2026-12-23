/*---------------------------------------------------------*\
| KeyboardPatterns.h                                        |
|                                                           |
|   Per-key colour patterns for keyboards (stripes, split,  |
|   gaming zones, zero-red aurora & matrix rain). Designed  |
|   so degraded red-channel LEDs on the XPG Summoner        |
|   (F3, F4, 4, 5, R, T, G, B, I) always land on R == 0     |
|   bands, hiding hardware red-LED failures cleanly.        |
|                                                           |
|   Nothing in this file touches Windows, Qt or OpenRGB.    |
\*---------------------------------------------------------*/

#pragma once

#include <string>

#include "ColorMath.h"

namespace ambi
{

enum class KeyboardPattern
{
    None             = 0,
    DiagonalAmbi     = 1,
    VerticalAmbi     = 2,
    WhiteCyanStripes = 3,
    CyberpunkStripes = 4,
    Synthwave        = 5,
    IceFire          = 6,
    GamingZones      = 7,
    OceanAurora      = 8,
    MatrixRain       = 9,
    Count            = 10,
};

const char*     KeyboardPatternCode(KeyboardPattern pattern);
KeyboardPattern KeyboardPatternFromCode(const std::string& code);

/*---------------------------------------------------------*\
| Physical 1u ANSI keycap centre (cx, row) for an OpenRGB   |
| LED name (case-insensitive). Returns false if unknown.    |
\*---------------------------------------------------------*/
bool            LookupAnsiKeyCoord(const std::string& led_name, double& cx, double& row);

/*---------------------------------------------------------*\
| Compute the RGB colour for one key under `pattern`.       |
| * Adaptive presets (DiagonalAmbi, VerticalAmbi) combine   |
|   live `base_rgb` on healthy stripes with R == 0 cyan/    |
|   blue stripes whose brightness tracks `base_rgb`.        |
| * Static presets output fixed vibrant colours scaled by   |
|   `brightness`, and turn off when `base_rgb` is (0,0,0)   |
|   so "Turn off with display" blanks the keyboard cleanly. |
\*---------------------------------------------------------*/
RGBi            EvaluateKeyboardPattern(KeyboardPattern pattern,
                                        const std::string& led_name,
                                        double cx,
                                        double row,
                                        const RGBi& base_rgb,
                                        double brightness = 1.0);

}
