/*---------------------------------------------------------*\
| KeyboardPatterns.cpp                                      |
\*---------------------------------------------------------*/

#include "KeyboardPatterns.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <unordered_map>
#include <unordered_set>

namespace ambi
{

static std::string LowerAscii(const std::string& text)
{
    std::string out = text;

    for(char& c : out)
    {
        c = (char)std::tolower((unsigned char)c);
    }

    return out;
}

static int ClampByte(double v)
{
    int i = (int)std::floor(v + 0.5);

    if(i < 0)
    {
        return 0;
    }

    if(i > 255)
    {
        return 255;
    }

    return i;
}

static double Clamp01(double v)
{
    return std::max(0.0, std::min(1.0, v));
}

static double PosMod(double x, double m)
{
    double r = std::fmod(x, m);
    return r < 0.0 ? r + m : r;
}

static RGBi LerpRgb(const RGBi& c1, const RGBi& c2, double t)
{
    t = Clamp01(t);

    RGBi out;
    out.r = ClampByte(c1.r + (c2.r - c1.r) * t);
    out.g = ClampByte(c1.g + (c2.g - c1.g) * t);
    out.b = ClampByte(c1.b + (c2.b - c1.b) * t);
    return out;
}

static RGBi AdaptiveCoolColor(const RGBi& base_rgb, double row)
{
    int peak = std::max(base_rgb.r, std::max(base_rgb.g, base_rgb.b));

    if(peak <= 0)
    {
        return { 0, 0, 0 };
    }

    double br        = peak / 255.0;
    double t         = Clamp01(row / 5.0);
    double blue_bias = Clamp01((base_rgb.b - std::max(base_rgb.r, base_rgb.g)) / 255.0);

    double g0 = 245.0 - 115.0 * t;
    double b0 = 255.0;
    double g1 = 255.0 - 35.0 * t;
    double b1 = 155.0 + 80.0 * t;

    RGBi out;
    out.r = 0;
    out.g = ClampByte(br * (g0 + (g1 - g0) * blue_bias));
    out.b = ClampByte(br * (b0 + (b1 - b0) * blue_bias));
    return out;
}

const char* KeyboardPatternCode(KeyboardPattern pattern)
{
    switch(pattern)
    {
        case KeyboardPattern::DiagonalAmbi:     return "diagonal_ambi";
        case KeyboardPattern::VerticalAmbi:     return "vertical_ambi";
        case KeyboardPattern::WhiteCyanStripes: return "white_cyan_stripes";
        case KeyboardPattern::CyberpunkStripes: return "cyberpunk_stripes";
        case KeyboardPattern::Synthwave:        return "synthwave";
        case KeyboardPattern::IceFire:          return "ice_fire";
        case KeyboardPattern::GamingZones:      return "gaming_zones";
        case KeyboardPattern::OceanAurora:      return "ocean_aurora";
        case KeyboardPattern::MatrixRain:       return "matrix_rain";
        default:                                return "none";
    }
}

KeyboardPattern KeyboardPatternFromCode(const std::string& code)
{
    std::string lower = LowerAscii(code);

    if(lower == "diagonal_ambi")      return KeyboardPattern::DiagonalAmbi;
    if(lower == "vertical_ambi")      return KeyboardPattern::VerticalAmbi;
    if(lower == "white_cyan_stripes") return KeyboardPattern::WhiteCyanStripes;
    if(lower == "cyberpunk_stripes")  return KeyboardPattern::CyberpunkStripes;
    if(lower == "synthwave")          return KeyboardPattern::Synthwave;
    if(lower == "ice_fire")           return KeyboardPattern::IceFire;
    if(lower == "gaming_zones")       return KeyboardPattern::GamingZones;
    if(lower == "ocean_aurora")       return KeyboardPattern::OceanAurora;
    if(lower == "matrix_rain")        return KeyboardPattern::MatrixRain;

    return KeyboardPattern::None;
}

bool LookupAnsiKeyCoord(const std::string& led_name, double& cx, double& row)
{
    struct Coord
    {
        double cx;
        double row;
    };

    static const std::unordered_map<std::string, Coord> table = {
        /* Row 0: Function row */
        { "key: escape",          {  0.50,  0.0 } },
        { "key: f1",              {  2.50,  0.0 } },
        { "key: f2",              {  3.50,  0.0 } },
        { "key: f3",              {  4.50,  0.0 } },
        { "key: f4",              {  5.50,  0.0 } },
        { "key: f5",              {  7.00,  0.0 } },
        { "key: f6",              {  8.00,  0.0 } },
        { "key: f7",              {  9.00,  0.0 } },
        { "key: f8",              { 10.00,  0.0 } },
        { "key: f9",              { 11.50,  0.0 } },
        { "key: f10",             { 12.50,  0.0 } },
        { "key: f11",             { 13.50,  0.0 } },
        { "key: f12",             { 14.50,  0.0 } },
        { "key: print screen",    { 15.75,  0.0 } },
        { "key: scroll lock",     { 16.75,  0.0 } },
        { "key: pause/break",     { 17.75,  0.0 } },

        /* Row 1: Number row + Nav + Numpad top */
        { "key: `",               {  0.50,  1.0 } },
        { "key: 1",               {  1.50,  1.0 } },
        { "key: 2",               {  2.50,  1.0 } },
        { "key: 3",               {  3.50,  1.0 } },
        { "key: 4",               {  4.50,  1.0 } },
        { "key: 5",               {  5.50,  1.0 } },
        { "key: 6",               {  6.50,  1.0 } },
        { "key: 7",               {  7.50,  1.0 } },
        { "key: 8",               {  8.50,  1.0 } },
        { "key: 9",               {  9.50,  1.0 } },
        { "key: 0",               { 10.50,  1.0 } },
        { "key: -",               { 11.50,  1.0 } },
        { "key: =",               { 12.50,  1.0 } },
        { "key: backspace",       { 14.00,  1.0 } },
        { "key: insert",          { 15.75,  1.0 } },
        { "key: home",            { 16.75,  1.0 } },
        { "key: page up",         { 17.75,  1.0 } },
        { "key: num lock",        { 19.00,  1.0 } },
        { "key: number pad /",    { 20.00,  1.0 } },
        { "key: number pad *",    { 21.00,  1.0 } },
        { "key: number pad -",    { 22.00,  1.0 } },

        /* Row 2: QWERTY + Nav + Numpad 7-9/+ */
        { "key: tab",             {  0.75,  2.0 } },
        { "key: q",               {  2.00,  2.0 } },
        { "key: w",               {  3.00,  2.0 } },
        { "key: e",               {  4.00,  2.0 } },
        { "key: r",               {  5.00,  2.0 } },
        { "key: t",               {  6.00,  2.0 } },
        { "key: y",               {  7.00,  2.0 } },
        { "key: u",               {  8.00,  2.0 } },
        { "key: i",               {  9.00,  2.0 } },
        { "key: o",               { 10.00,  2.0 } },
        { "key: p",               { 11.00,  2.0 } },
        { "key: [",               { 12.00,  2.0 } },
        { "key: ]",               { 13.00,  2.0 } },
        { "key: \\ (ansi)",       { 14.25,  2.0 } },
        { "key: \\",              { 14.25,  2.0 } },
        { "key: delete",          { 15.75,  2.0 } },
        { "key: end",             { 16.75,  2.0 } },
        { "key: page down",       { 17.75,  2.0 } },
        { "key: number pad 7",    { 19.00,  2.0 } },
        { "key: number pad 8",    { 20.00,  2.0 } },
        { "key: number pad 9",    { 21.00,  2.0 } },
        { "key: number pad +",    { 22.00,  2.0 } },

        /* Row 3: ASDF + Numpad 4-6 */
        { "key: caps lock",       {  0.875, 3.0 } },
        { "key: a",               {  2.25,  3.0 } },
        { "key: s",               {  3.25,  3.0 } },
        { "key: d",               {  4.25,  3.0 } },
        { "key: f",               {  5.25,  3.0 } },
        { "key: g",               {  6.25,  3.0 } },
        { "key: h",               {  7.25,  3.0 } },
        { "key: j",               {  8.25,  3.0 } },
        { "key: k",               {  9.25,  3.0 } },
        { "key: l",               { 10.25,  3.0 } },
        { "key: ;",               { 11.25,  3.0 } },
        { "key: '",               { 12.25,  3.0 } },
        { "key: enter (iso)",     { 13.875, 3.0 } },
        { "key: enter",           { 13.875, 3.0 } },
        { "key: number pad 4",    { 19.00,  3.0 } },
        { "key: number pad 5",    { 20.00,  3.0 } },
        { "key: number pad 6",    { 21.00,  3.0 } },

        /* Row 4: ZXCV + Up + Numpad 1-3/Enter */
        { "key: left shift",      {  1.125, 4.0 } },
        { "key: z",               {  2.75,  4.0 } },
        { "key: x",               {  3.75,  4.0 } },
        { "key: c",               {  4.75,  4.0 } },
        { "key: v",               {  5.75,  4.0 } },
        { "key: b",               {  6.75,  4.0 } },
        { "key: n",               {  7.75,  4.0 } },
        { "key: m",               {  8.75,  4.0 } },
        { "key: ,",               {  9.75,  4.0 } },
        { "key: .",               { 10.75,  4.0 } },
        { "key: /",               { 11.75,  4.0 } },
        { "key: right shift",     { 13.625, 4.0 } },
        { "key: up arrow",        { 16.75,  4.0 } },
        { "key: number pad 1",    { 19.00,  4.0 } },
        { "key: number pad 2",    { 20.00,  4.0 } },
        { "key: number pad 3",    { 21.00,  4.0 } },
        { "key: number pad enter",{ 22.00,  4.0 } },

        /* Row 5: Bottom row + Arrows + Numpad 0/. */
        { "key: left control",    {  0.625, 5.0 } },
        { "key: left windows",    {  1.875, 5.0 } },
        { "key: left alt",        {  3.125, 5.0 } },
        { "key: space",           {  6.875, 5.0 } },
        { "key: right alt",       { 10.625, 5.0 } },
        { "key: right fn",        { 11.875, 5.0 } },
        { "key: right function",  { 11.875, 5.0 } },
        { "key: menu",            { 13.125, 5.0 } },
        { "key: right control",   { 14.375, 5.0 } },
        { "key: left arrow",      { 15.75,  5.0 } },
        { "key: down arrow",      { 16.75,  5.0 } },
        { "key: right arrow",     { 17.75,  5.0 } },
        { "key: number pad 0",    { 19.50,  5.0 } },
        { "key: number pad .",    { 21.00,  5.0 } },
    };

    auto it = table.find(LowerAscii(led_name));

    if(it == table.end())
    {
        return false;
    }

    cx  = it->second.cx;
    row = it->second.row;
    return true;
}

RGBi EvaluateKeyboardPattern(KeyboardPattern pattern,
                             const std::string& led_name,
                             double cx,
                             double row,
                             const RGBi& base_rgb,
                             double brightness)
{
    if(pattern == KeyboardPattern::None)
    {
        return base_rgb;
    }

    double d     = cx - 0.50 * row;
    double t_row = Clamp01(row / 5.0);

    if(pattern == KeyboardPattern::DiagonalAmbi)
    {
        bool is_cool = PosMod(d - 3.70, 4.0) < 2.0;
        return is_cool ? AdaptiveCoolColor(base_rgb, row) : base_rgb;
    }

    if(pattern == KeyboardPattern::VerticalAmbi)
    {
        bool is_cool = PosMod(cx - 4.35, 4.55) < 2.65;
        return is_cool ? AdaptiveCoolColor(base_rgb, row) : base_rgb;
    }

    /*-----------------------------------------------------*\
    | Static patterns respect display-off (base_rgb == 0)   |
    | and the Max brightness slider                         |
    \*-----------------------------------------------------*/
    if((base_rgb.r == 0 && base_rgb.g == 0 && base_rgb.b == 0) || brightness <= 0.0)
    {
        return { 0, 0, 0 };
    }

    RGBi c = base_rgb;

    switch(pattern)
    {
        case KeyboardPattern::WhiteCyanStripes:
        {
            bool is_cool = PosMod(d - 3.70, 4.0) < 2.0;
            c = is_cool ? LerpRgb({ 0, 240, 255 }, { 0, 145, 255 }, t_row)
                        : RGBi{ 255, 255, 255 };
            break;
        }

        case KeyboardPattern::CyberpunkStripes:
        {
            bool is_cool = PosMod(d - 3.70, 4.0) < 2.0;
            c = is_cool ? LerpRgb({ 0, 255, 240 }, { 0, 110, 255 }, t_row)
                        : LerpRgb({ 255, 0, 175 }, { 155, 0, 255 }, t_row);
            break;
        }

        case KeyboardPattern::Synthwave:
        {
            double phase = PosMod(d - 3.70, 8.0);
            if(phase < 2.0)
            {
                c = LerpRgb({ 0, 250, 255 }, { 0, 170, 255 }, t_row);
            }
            else if(phase < 4.0)
            {
                c = LerpRgb({ 255, 165, 0 }, { 255, 75, 0 }, t_row);
            }
            else if(phase < 6.0)
            {
                c = LerpRgb({ 0, 110, 255 }, { 0, 45, 255 }, t_row);
            }
            else
            {
                c = LerpRgb({ 255, 20, 150 }, { 210, 0, 255 }, t_row);
            }
            break;
        }

        case KeyboardPattern::IceFire:
        {
            if(d < 3.70)
            {
                double u = Clamp01((d + 1.5) / 5.2);
                if(u < 0.55)
                {
                    c = LerpRgb({ 255, 25, 0 }, { 255, 110, 0 }, u / 0.55);
                }
                else
                {
                    c = LerpRgb({ 255, 110, 0 }, { 255, 200, 0 }, (u - 0.55) / 0.45);
                }
            }
            else
            {
                double u = Clamp01((d - 3.70) / 17.5);
                if(u < 0.22)
                {
                    c = LerpRgb({ 0, 255, 255 }, { 0, 210, 255 }, u / 0.22);
                }
                else if(u < 0.65)
                {
                    c = LerpRgb({ 0, 210, 255 }, { 0, 70, 255 }, (u - 0.22) / 0.43);
                }
                else
                {
                    c = LerpRgb({ 0, 70, 255 }, { 0, 225, 205 }, (u - 0.65) / 0.35);
                }
            }
            break;
        }

        case KeyboardPattern::GamingZones:
        {
            static const std::unordered_set<std::string> wasd_arrows = {
                "key: escape", "key: w", "key: a", "key: s", "key: d",
                "key: up arrow", "key: down arrow", "key: left arrow", "key: right arrow",
            };
            static const std::unordered_set<std::string> modifiers = {
                "key: `", "key: tab", "key: caps lock", "key: left shift", "key: left control",
                "key: left windows", "key: left alt", "key: backspace", "key: enter (iso)", "key: enter",
                "key: right shift", "key: right alt", "key: right fn", "key: right function",
                "key: menu", "key: right control",
                "key: f1", "key: f2", "key: f9", "key: f10", "key: f11", "key: f12",
                "key: print screen", "key: scroll lock", "key: pause/break",
                "key: insert", "key: home", "key: page up", "key: delete", "key: end", "key: page down",
            };
            static const std::unordered_set<std::string> numpad_accent = {
                "key: num lock", "key: number pad enter", "key: number pad +",
            };

            std::string key = LowerAscii(led_name);

            if(wasd_arrows.count(key))
            {
                c = { 255, 45, 0 };
            }
            else if(modifiers.count(key))
            {
                c = { 0, 80, 255 };
            }
            else if(numpad_accent.count(key))
            {
                c = { 0, 255, 165 };
            }
            else if(cx >= 18.25)
            {
                c = { 0, 165, 255 };
            }
            else
            {
                c = LerpRgb({ 0, 250, 215 }, { 0, 195, 255 }, t_row);
            }
            break;
        }

        case KeyboardPattern::OceanAurora:
        {
            double phase = PosMod(cx * 0.14 - row * 0.08, 1.0);
            if(phase < 0.33)
            {
                c = LerpRgb({ 0, 50, 255 }, { 0, 245, 255 }, phase / 0.33);
            }
            else if(phase < 0.66)
            {
                c = LerpRgb({ 0, 245, 255 }, { 0, 255, 120 }, (phase - 0.33) / 0.33);
            }
            else
            {
                c = LerpRgb({ 0, 255, 120 }, { 0, 50, 255 }, (phase - 0.66) / 0.34);
            }
            break;
        }

        case KeyboardPattern::MatrixRain:
        {
            static const RGBi palette[6] = {
                { 0, 255, 220 },
                { 0, 255,  95 },
                { 0, 220,  65 },
                { 0, 175,  50 },
                { 0, 140,  45 },
                { 0, 190, 115 },
            };

            int col_idx = (int)std::floor(cx * 1.15 + 0.5);
            int row_i   = (int)std::floor(row + 0.5);
            int head    = ((col_idx * 7 + 3) % 6 + 6) % 6;
            int dist    = ((head - row_i) % 6 + 6) % 6;
            c = palette[dist];
            break;
        }

        default:
            break;
    }

    double br = Clamp01(brightness);
    if(br < 1.0)
    {
        c.r = ClampByte(c.r * br);
        c.g = ClampByte(c.g * br);
        c.b = ClampByte(c.b * br);
    }

    return c;
}

}
