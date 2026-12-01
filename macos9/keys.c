/* Mac OS 9 platform: keys. See logic.h. */
#include "../core/platform.h"
#include "logic.h"

/* The virtual key codes of the keys that have no character of their own to go by. */
#define VK_RETURN 0x24
#define VK_TAB 0x30
#define VK_DELETE 0x33
#define VK_ESCAPE 0x35
#define VK_KEYPAD_ENTER 0x4C
#define VK_HOME 0x73
#define VK_PAGE_UP 0x74
#define VK_FORWARD_DELETE 0x75
#define VK_END 0x77
#define VK_PAGE_DOWN 0x79
#define VK_LEFT 0x7B
#define VK_RIGHT 0x7C
#define VK_DOWN 0x7D
#define VK_UP 0x7E

int pm_key(int ch, int vk, int mods, int *pn_mods) {
    int m = 0;
    if (mods & PM_SHIFT) m |= PN_SHIFT;
    if (mods & PM_CONTROL) m |= PN_CTRL;
    if (mods & PM_OPTION) m |= PN_ALT;
    if (mods & PM_CMD) m |= PN_CMD;
    *pn_mods = m;
    switch (vk) {
    case VK_RETURN: case VK_KEYPAD_ENTER: return PN_K_ENTER;
    case VK_ESCAPE: return PN_K_ESC;
    case VK_TAB: return PN_K_TAB;
    case VK_DELETE: return PN_K_BACK;
    case VK_FORWARD_DELETE: return PN_K_DEL;
    case VK_LEFT: return PN_K_LEFT;
    case VK_RIGHT: return PN_K_RIGHT;
    case VK_UP: return PN_K_UP;
    case VK_DOWN: return PN_K_DOWN;
    case VK_PAGE_UP: return PN_K_PGUP;
    case VK_PAGE_DOWN: return PN_K_PGDN;
    case VK_HOME: return PN_K_HOME;
    case VK_END: return PN_K_END;
    default: break;
    }
    /* A printable character goes through as it is. Anything else, such as a symbol made with the Option key, is not
     * a key the core takes. */
    if (ch >= 32 && ch < 127) return ch;
    return 0;
}
