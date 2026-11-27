// Editor-only translation unit (a firmware build compiles nothing from it).
#ifdef DEKI_EDITOR

// The Time of Day in the editor: it lights the scene for the hour set, so
// the sky and the scene's light change as the hour is dragged, without
// pressing Play.

#include "../TimeOfDayComponent.h"

#include <deki-editor/CustomEditor.h>
#include <deki-editor/EditorRegistry.h>

namespace DekiSky
{
namespace
{

class TimeOfDayCustomEditor : public DekiEditor::CustomEditor
{
public:
    const char* GetComponentName() const override { return "TimeOfDayComponent"; }

    void OnEditorUpdate(Deki::Component* comp) override { static_cast<TimeOfDayComponent*>(comp)->LightScene(); }
};

}  // namespace

REGISTER_EDITOR(TimeOfDayCustomEditor)

}  // namespace DekiSky

#endif  // DEKI_EDITOR
