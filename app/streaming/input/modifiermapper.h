#pragma once

#include <cstdint>

class ModifierMapper
{
public:
    enum Target : int
    {
        Default = 0,
        Ctrl = 1,
        Alt = 2,
        Meta = 3,
        Disabled = 4,
    };

    struct Config
    {
        int leftCtrl = Default;
        int rightCtrl = Default;
        int leftAlt = Default;
        int rightAlt = Default;
        int leftGui = Default;
        int rightGui = Default;
    };

    ModifierMapper() = default;
    explicit ModifierMapper(const Config& config);

    void setConfig(const Config& config);
    const Config& config() const { return m_Config; }

    // Maps an SDL scancode for modifier keys (L/R Ctrl, Alt/Option, Gui/Command).
    // Returns SDL_SCANCODE_UNKNOWN if the key is explicitly disabled.
    // Non-modifier scancodes are returned unchanged.
    int mapScancode(int scancode) const;

    // Maps an SDL_Keymod bitmask into a Limelight modifier bitmask
    // (MODIFIER_SHIFT | MODIFIER_CTRL | MODIFIER_ALT | MODIFIER_META).
    // When captureSystemKeys is false, MODIFIER_META is suppressed.
    char mapModifiers(uint16_t sdlMod, bool captureSystemKeys) const;

private:
    static int resolveTarget(int target, int originalTarget);
    static int targetToScancode(int target, bool isRight);
    static char targetToLimelightMod(int target, bool captureSystemKeys);

    Config m_Config;
};
