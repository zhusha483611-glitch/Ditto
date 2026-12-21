class CString;
#include "../src/ActionEnums.h"

static_assert(ActionEnums::EXPORT_TO_QR_CODE == 34);
static_assert(ActionEnums::PASTE_SCRIPT == 94);
static_assert(ActionEnums::PASTE_SCRIPT + 1 == ActionEnums::MOVE_CLIP_LAST);
static_assert(ActionEnums::LAST_ACTION == 141);
