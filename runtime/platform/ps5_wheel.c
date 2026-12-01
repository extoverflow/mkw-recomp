// PS5 stand-in for input/wheel.c (tools/build/build.py's PS5_WITHOUT: a racing wheel is a joystick, and the console has
// none; its controllers are gamepads). input.c, ov_input.c and the menu's Controls page call these whether or not a
// wheel is there, so each answers as wheel.c does with no joystick open: no wheel, nothing read, no force feedback, no
// calibration. MKW_WHEEL and the wheel rows are inert on the console.
#include <string.h>

#include "input/wheel.h"

int wheel_is(SDL_Gamepad *g) { (void)g; return 0; }

void wheel_read(SDL_Gamepad *g, int player, uint64_t *buttons, int32_t sl[2]) {
    (void)g, (void)player, (void)buttons, (void)sl;   // the gamepad mapping's own reading stands
}

int wheel_claims_button(SDL_Gamepad *g, int button) { (void)g, (void)button; return 0; }

void wheel_state(WheelState *out) { memset(out, 0, sizeof *out); }

int wheel_drifting(void) { return 0; }

int wheel_lock_degrees(void) { return 0; }

void wheel_buttons_in_use(int out[5]) {
    for (int i = 0; i < 5; i++) out[i] = -1;
}

void wheel_set_ffb(int on) { (void)on; }

void wheel_set_ffb_name(const char *name) { (void)name; }

void wheel_calibrating(int on) { (void)on; }
