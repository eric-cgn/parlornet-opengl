/* ParlorNet Play for Mac OS 9: the program's resources. */
#include "Processes.r"
#include "Dialogs.r"
#include "Types.r"
#include "version.h"

/* The core draws into textures it makes itself, so the program wants room: 40 MB preferred, 24 MB at the least. */
resource 'SIZE' (-1) {
    reserved, acceptSuspendResumeEvents, reserved, cannotBackground, doesActivateOnFGSwitch, backgroundAndForeground,
    getFrontClicks, ignoreChildDiedEvents, is32BitCompatible, isHighLevelEventAware, onlyLocalHLEvents,
    notStationeryAware, dontUseTextEditServices, reserved, reserved, reserved,
    40 * 1024 * 1024,
    24 * 1024 * 1024
};

resource 'vers' (1) {
    0x00, 0x00, release, 0x00, verUS, PN_VERSION, PN_VERSION " for Mac OS 9"
};

/* A message that ends the program: the words come from ParamText */
resource 'DITL' (128) {
    {
        {100, 270, 120, 330}, Button { enabled, "OK" };
        {12, 70, 94, 330}, StaticText { disabled, "^0" };
    }
};
resource 'ALRT' (128) {
    {60, 60, 190, 400}, 128, { OK, visible, silent, OK, visible, silent, OK, visible, silent, OK, visible, silent },
    alertPositionMainScreen
};

/* About ParlorNet Play */
resource 'DITL' (129) {
    {
        {196, 310, 216, 370}, Button { enabled, "OK" };
        {12, 70, 30, 370}, StaticText { disabled, "^0" };
        {36, 70, 190, 370}, StaticText { disabled, "^1" };
    }
};
resource 'ALRT' (129) {
    {60, 60, 286, 440}, 129, { OK, visible, silent, OK, visible, silent, OK, visible, silent, OK, visible, silent },
    alertPositionMainScreen
};

/* The parlor to connect to */
resource 'DITL' (130) {
    {
        {128, 250, 148, 320}, Button { enabled, "Connect" };
        {128, 170, 148, 240}, Button { enabled, "Cancel" };
        {12, 20, 30, 320}, StaticText { disabled, "Address of the parlor:" };
        {36, 20, 54, 320}, EditText { enabled, "" };
        {62, 20, 118, 320}, StaticText { disabled, "A name or a number, such as example.org or 192.168.1.20. If the parlor's port is not 6501, add it after a colon." };
    }
};
resource 'DLOG' (130) {
    {60, 60, 216, 400}, dBoxProc, visible, noGoAway, 0x0, 130, "", alertPositionMainScreen
};
