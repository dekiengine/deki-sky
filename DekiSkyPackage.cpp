// Package entry point for deki-sky.
#include "DekiSkyAPI.h"
#include <deki/interop/Plugin.h>

extern void DekiSkyRegisterComponents();
extern int DekiSkyGetAutoComponentCount();
extern const Deki::ComponentMeta* DekiSkyGetAutoComponentMeta(int index);

#ifdef DEKI_EDITOR

static bool s_SkyRegistered = false;

extern "C"
{
    DEKI_SKY_API int DekiSkyEnsureRegistered()
    {
        if (s_SkyRegistered)
        {
            return ::DekiSkyGetAutoComponentCount();
        }
        s_SkyRegistered = true;
        ::DekiSkyRegisterComponents();
        return ::DekiSkyGetAutoComponentCount();
    }

    DEKI_PLUGIN_API const char* DekiPluginGetName()
    {
        return "Deki Sky Package";
    }
    DEKI_PLUGIN_API const char* DekiPluginGetVersion()
    {
#ifdef DEKI_PACKAGE_VERSION
        return DEKI_PACKAGE_VERSION;
#else
        return "0.0.0-dev";
#endif
    }
    DEKI_PLUGIN_API int DekiPluginInit()
    {
        return 0;
    }
    DEKI_PLUGIN_API void DekiPluginShutdown()
    {
        s_SkyRegistered = false;
    }
    DEKI_PLUGIN_API int DekiPluginGetComponentCount()
    {
        return ::DekiSkyGetAutoComponentCount();
    }
    DEKI_PLUGIN_API const Deki::ComponentMeta* DekiPluginGetComponentMeta(int index)
    {
        return ::DekiSkyGetAutoComponentMeta(index);
    }
    DEKI_PLUGIN_API void DekiPluginRegisterComponents()
    {
        DekiSkyEnsureRegistered();
    }
}  // extern "C"

#endif  // DEKI_EDITOR
