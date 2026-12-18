#include <SDL3/SDL.h>

// CLOVE_TEST_INPUT=gamepad: four virtual joysticks, plugged in through SDL's
// virtual joystick driver after love_load and before the first frame. They go
// through the same driver interface as real ones, so the engine opens them,
// reads them and rumbles them as it would a pad on a cable.
// tests/fh/test_gamepad.fh checks each number here:
//
//   name                     VID:PID     kind      motors  held from the start
//   CLove test DualSense     054C:0CE6   gamepad   yes     south   ("a", cross)
//   CLove test Xbox Series   045E:0B12   gamepad   yes     north   ("y", Y)
//   CLove test Switch Pro    057E:2009   gamepad   no      east    ("b", labelled A)
//   CLove test stick         0000:0000   joystick  yes     button 2
//
// SDL maps the virtual gamepads' raw buttons one to one, south first. The
// DualSense gets the order DirectInput reports a PlayStation pad in instead
// (square, cross, circle, triangle), so that its cross is raw button 1 and
// reading a gamepad button by its raw number would read the wrong one.
//
// A gamepad with motors reports the last rumble SDL handed its driver on its
// right stick: the low-frequency motor (0..65535) halved on raw axis 2, the
// high-frequency one on raw axis 3. So the script reads back, through
// love.joystick.getAxis(), exactly what reached the pad.
//
// The plain stick is unplugged when it is told to rumble: that is the one
// thing a script can do to it that the fixture hears, and it lets the script
// choose when, so that the test can wait for it.

typedef struct {
    const char *name;
    Uint16 type;
    Uint16 vendor;
    Uint16 product;
    bool motors;
    int held;            // a raw button
    const char *mapping; // SDL's mapping after the GUID and name; NULL: SDL's own
    SDL_JoystickID id;
    SDL_Joystick *joystick; // the fixture's own reference
} TestPad;

enum {
    PAD_AXES = 6, // left and right stick, two triggers
    PAD_BUTTONS = SDL_GAMEPAD_BUTTON_DPAD_RIGHT + 1,
    STICK_AXES = 2,
    STICK_BUTTONS = 4,
    STICK_HELD = 2,
    DINPUT_CROSS = 1,
    GUID_TEXT = 33,       // what SDL_GUIDToString() needs
    RUMBLE_LOW_AXIS = 2,  // right stick x
    RUMBLE_HIGH_AXIS = 3, // right stick y
};

static const char dinput_order[] =
    "a:b1,b:b2,x:b0,y:b3,back:b4,guide:b5,start:b6,leftstick:b7,rightstick:b8,"
    "leftshoulder:b9,rightshoulder:b10,dpup:b11,dpdown:b12,dpleft:b13,dpright:b14,"
    "leftx:a0,lefty:a1,rightx:a2,righty:a3,lefttrigger:a4,righttrigger:a5,";

// USB vendor and product ids, as SDL_GetGamepadTypeFromVIDPID() knows them.
enum {
    SONY = 0x054C,
    DUALSENSE = 0x0CE6,
    MICROSOFT = 0x045E,
    XBOX_SERIES = 0x0B12,
    NINTENDO = 0x057E,
    SWITCH_PRO = 0x2009,
};

static TestPad pads[] = {
    {"CLove test DualSense", SDL_JOYSTICK_TYPE_GAMEPAD, SONY, DUALSENSE, true, DINPUT_CROSS,
     dinput_order},
    {"CLove test Xbox Series", SDL_JOYSTICK_TYPE_GAMEPAD, MICROSOFT, XBOX_SERIES, true,
     SDL_GAMEPAD_BUTTON_NORTH},
    {"CLove test Switch Pro", SDL_JOYSTICK_TYPE_GAMEPAD, NINTENDO, SWITCH_PRO, false,
     SDL_GAMEPAD_BUTTON_EAST},
    {"CLove test stick", SDL_JOYSTICK_TYPE_ARCADE_STICK, 0, 0, true, STICK_HELD},
};

static bool is_gamepad(const TestPad *pad) { return pad->type == SDL_JOYSTICK_TYPE_GAMEPAD; }

// SDL's timer thread: the stick goes away as an unplugged one does.
static Uint32 SDLCALL unplug(void *userdata, SDL_TimerID timer, Uint32 interval) {
    (void)timer;
    (void)interval;
    TestPad *pad = userdata;
    if (!SDL_DetachVirtualJoystick(pad->id)) {
        SDL_Log("CLOVE_TEST_INPUT=gamepad: %s did not unplug: %s", pad->name, SDL_GetError());
    }
    SDL_CloseJoystick(pad->joystick);
    return 0; // once
}

// Called by SDL_RumbleJoystick() with the joysticks locked; the axes are
// read on SDL's next update, at the end of the frame.
static bool SDLCALL rumble(void *userdata, Uint16 low, Uint16 high) {
    TestPad *pad = userdata;
    if (!is_gamepad(pad)) {
        const Uint32 soon_ms = 1;
        return low == 0 && high == 0 ? true : SDL_AddTimer(soon_ms, unplug, pad) != 0;
    }
    return SDL_SetJoystickVirtualAxis(pad->joystick, RUMBLE_LOW_AXIS, (Sint16)(low / 2)) &&
           SDL_SetJoystickVirtualAxis(pad->joystick, RUMBLE_HIGH_AXIS, (Sint16)(high / 2));
}

static SDL_Joystick *open_pad(const TestPad *pad) {
    // Opened as a gamepad here, before the engine sees it: SDL makes gamepad
    // button events only for a joystick that is open as one, and the held
    // button is pressed at the first update, before the engine opens it.
    if (is_gamepad(pad)) {
        SDL_Gamepad *gamepad = SDL_OpenGamepad(pad->id);
        return gamepad ? SDL_GetGamepadJoystick(gamepad) : NULL;
    }
    return SDL_OpenJoystick(pad->id);
}

// Replaces the mapping SDL made up when the pad was plugged in; it is used
// from the first time the pad is opened as a gamepad.
static bool remap(const TestPad *pad) {
    char guid[GUID_TEXT];
    SDL_GUIDToString(SDL_GetJoystickGUIDForID(pad->id), guid, (int)sizeof(guid));
    char *mapping = NULL;
    if (SDL_asprintf(&mapping, "%s,%s,%s", guid, pad->name, pad->mapping) < 0) {
        return false;
    }
    bool ok = SDL_AddGamepadMapping(mapping) >= 0;
    SDL_free(mapping);
    return ok;
}

static bool plug_in(TestPad *pad) {
    SDL_VirtualJoystickDesc desc;
    SDL_INIT_INTERFACE(&desc);
    desc.type = pad->type;
    desc.vendor_id = pad->vendor;
    desc.product_id = pad->product;
    desc.naxes = is_gamepad(pad) ? PAD_AXES : STICK_AXES;
    desc.nbuttons = is_gamepad(pad) ? PAD_BUTTONS : STICK_BUTTONS;
    desc.nhats = is_gamepad(pad) ? 0 : 1;
    desc.name = pad->name;
    desc.userdata = pad;
    desc.Rumble = pad->motors ? rumble : NULL;

    pad->id = SDL_AttachVirtualJoystick(&desc);
    bool mapped = pad->id && (!pad->mapping || remap(pad));
    pad->joystick = mapped ? open_pad(pad) : NULL;
    if (!pad->joystick || !SDL_SetJoystickVirtualButton(pad->joystick, pad->held, true)) {
        SDL_Log("CLOVE_TEST_INPUT=gamepad: %s: %s", pad->name, SDL_GetError());
        return false;
    }
    return true;
}

bool clove_test_gamepad(void) {
    // A hidden window never has the keyboard focus, and SDL drops a press
    // made while no window of the app has it, unless told otherwise.
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    for (size_t i = 0; i < SDL_arraysize(pads); i++) {
        if (!plug_in(&pads[i])) {
            return false;
        }
    }
    return true;
}
