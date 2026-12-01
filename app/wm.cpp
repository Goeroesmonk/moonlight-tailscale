#include <QtGlobal>
#include <QDir>
#include <QFile>

#include <string.h>

#include "utils.h"

#include "SDL_compat.h"





#define VALUE_SET 0x01
#define VALUE_TRUE 0x02

bool WMUtils::isRunningX11()
{
    return false;
}

bool WMUtils::isRunningNvidiaProprietaryDriverX11()
{
    return false;
}

bool WMUtils::supportsDesktopGLWithEGL()
{
    // Assume it does if we can't check ourselves
    return true;
}

bool WMUtils::isRunningWayland()
{
    return false;
}

bool WMUtils::isRunningWindowManager()
{
    // Windows and macOS are always running a window manager
    return true;
}

bool WMUtils::isRunningDesktopEnvironment()
{
    bool value;
    if (Utils::getEnvironmentVariableOverride("HAS_DESKTOP_ENVIRONMENT", &value)) {
        return value;
    }

    // Windows and macOS are always running a desktop environment
    return true;
}

bool WMUtils::hasDisplayUsableBounds()
{
    static SDL_atomic_t hasDisplayUsableBounds;

    // If the value is not set yet, populate it now.
    int val = SDL_AtomicGet(&hasDisplayUsableBounds);
    if (!(val & VALUE_SET)) {
        int numDisplays = SDL_GetNumVideoDisplays();
        bool hasUsableBounds = false;

        for (int i = 0; i < numDisplays; i++) {
            SDL_Rect displayBounds;
            SDL_Rect usableBounds;

            if (SDL_GetDisplayBounds(i, &displayBounds) != 0) {
                SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                            "SDL_GetDisplayBounds(%d) failed: %s",
                            i, SDL_GetError());
                continue;
            }

            if (SDL_GetDisplayUsableBounds(i, &usableBounds) != 0) {
                SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                            "SDL_GetDisplayUsableBounds(%d) failed: %s",
                            i, SDL_GetError());
                continue;
            }

            // If at least one display has usable bounds that differ from the
            // complete bounds, we assume that usable bounds are accurate.
            if (!SDL_RectEquals(&displayBounds, &usableBounds)) {
                hasUsableBounds = true;
                break;
            }
        }

        // Populate the value to return and have for next time.
        // This can race with another thread populating the same data,
        // but that's no big deal.
        val = VALUE_SET | (hasUsableBounds ? VALUE_TRUE : 0);
        SDL_AtomicSet(&hasDisplayUsableBounds, val);
    }

    return !!(val & VALUE_TRUE);
}

bool WMUtils::isGpuSlow()
{
    bool ret;

    if (!Utils::getEnvironmentVariableOverride("GL_IS_SLOW", &ret)) {
        ret = false;
    }

    return ret;
}

QString WMUtils::getDrmCardOverride()
{

    return QString();
}
