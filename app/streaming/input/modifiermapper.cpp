#include "modifiermapper.h"

#include <Limelight.h>
#include "SDL_compat.h"

ModifierMapper::ModifierMapper(const Config& config)
    : m_Config(config)
{
}

void ModifierMapper::setConfig(const Config& config)
{
    m_Config = config;
}

int ModifierMapper::resolveTarget(int target, int originalTarget)
{
    return (target == Default) ? originalTarget : target;
}

int ModifierMapper::targetToScancode(int target, bool isRight)
{
    switch (target) {
    case Ctrl:
        return isRight ? SDL_SCANCODE_RCTRL : SDL_SCANCODE_LCTRL;
    case Alt:
        return isRight ? SDL_SCANCODE_RALT : SDL_SCANCODE_LALT;
    case Meta:
        return isRight ? SDL_SCANCODE_RGUI : SDL_SCANCODE_LGUI;
    case Disabled:
        return SDL_SCANCODE_UNKNOWN;
    default:
        return SDL_SCANCODE_UNKNOWN;
    }
}

char ModifierMapper::targetToLimelightMod(int target, bool captureSystemKeys)
{
    switch (target) {
    case Ctrl:
        return MODIFIER_CTRL;
    case Alt:
        return MODIFIER_ALT;
    case Meta:
        return captureSystemKeys ? MODIFIER_META : 0;
    default:
        return 0;
    }
}

int ModifierMapper::mapScancode(int scancode) const
{
    switch (scancode) {
    case SDL_SCANCODE_LCTRL:
        return targetToScancode(resolveTarget(m_Config.leftCtrl, Ctrl), false);
    case SDL_SCANCODE_RCTRL:
        return targetToScancode(resolveTarget(m_Config.rightCtrl, Ctrl), true);
    case SDL_SCANCODE_LALT:
        return targetToScancode(resolveTarget(m_Config.leftAlt, Alt), false);
    case SDL_SCANCODE_RALT:
        return targetToScancode(resolveTarget(m_Config.rightAlt, Alt), true);
    case SDL_SCANCODE_LGUI:
        return targetToScancode(resolveTarget(m_Config.leftGui, Meta), false);
    case SDL_SCANCODE_RGUI:
        return targetToScancode(resolveTarget(m_Config.rightGui, Meta), true);
    default:
        return scancode;
    }
}

char ModifierMapper::mapModifiers(uint16_t sdlMod, bool captureSystemKeys) const
{
    char modifiers = 0;

    if (sdlMod & KMOD_SHIFT) {
        modifiers |= MODIFIER_SHIFT;
    }

    if (sdlMod & KMOD_LCTRL) {
        modifiers |= targetToLimelightMod(resolveTarget(m_Config.leftCtrl, Ctrl), captureSystemKeys);
    }
    if (sdlMod & KMOD_RCTRL) {
        modifiers |= targetToLimelightMod(resolveTarget(m_Config.rightCtrl, Ctrl), captureSystemKeys);
    }
    if (sdlMod & KMOD_LALT) {
        modifiers |= targetToLimelightMod(resolveTarget(m_Config.leftAlt, Alt), captureSystemKeys);
    }
    if (sdlMod & KMOD_RALT) {
        modifiers |= targetToLimelightMod(resolveTarget(m_Config.rightAlt, Alt), captureSystemKeys);
    }
    if (sdlMod & KMOD_LGUI) {
        modifiers |= targetToLimelightMod(resolveTarget(m_Config.leftGui, Meta), captureSystemKeys);
    }
    if (sdlMod & KMOD_RGUI) {
        modifiers |= targetToLimelightMod(resolveTarget(m_Config.rightGui, Meta), captureSystemKeys);
    }

    return modifiers;
}
