// Editor-only translation unit (a firmware build compiles nothing from it).
#ifdef DEKI_EDITOR

// The Night Glow in the editor: its Mesh shows for the hour set, so a lamp's
// light comes and goes as the Time of Day's hour is dragged, without
// pressing Play.

#include "../NightGlowComponent.h"

#include <deki-editor/CustomEditor.h>
#include <deki-editor/EditorRegistry.h>

namespace DekiSky
{
namespace
{

class NightGlowCustomEditor : public DekiEditor::CustomEditor
{
public:
    const char* GetComponentName() const override { return "NightGlowComponent"; }

    void OnEditorUpdate(Deki::Component* comp) override { static_cast<NightGlowComponent*>(comp)->RuntimeUpdate(0.0f); }
};

}  // namespace

REGISTER_EDITOR(NightGlowCustomEditor)

}  // namespace DekiSky

#endif  // DEKI_EDITOR
