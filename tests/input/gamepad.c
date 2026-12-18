#include <SDL3/SDL.h>

// CLOVE_TEST_INPUT=gamepad: five virtual joysticks, plugged in through SDL's
// virtual joystick driver. Two are there before the engine starts its
// joysticks, as pads plugged in before the game are; the other three come
// after love_load and before the first frame, which grows the engine's list
// past the four it has room for at first. They go through the same driver
// interface as real ones, so the engine opens them, reads them and rumbles
// them as it would a pad on a cable.
// tests/fh/test_gamepad.fh checks each number here:
//
//   name                     VID:PID    kind      motors  plugged in  held from the start
//   CLove test stick         0000:0000  joystick  yes     at start    button 2
//   CLove test DualSense     054C:0CE6  gamepad   yes     at start    south  ("a", cross)
//   CLove test Xbox Series   045E:0B12  gamepad   yes     after load  north  ("y", Y)
//   CLove test Switch Pro    057E:2009  gamepad   no      after load  east   ("b", labelled A)
//   CLove test stick 2       0000:0000  joystick  no      after load  button 3
//
// SDL maps the virtual gamepads' raw buttons one to one, south first. The
// DualSense gets the order DirectInput reports a PlayStation pad in instead
// (square, cross, circle, triangle), so that its cross is raw button 1 and
// reading a gamepad button by its raw number would read the wrong one.
//
// A rumble is the one thing a script does to a pad that the fixture hears,
// so that is how the test drives the pads:
//
//   - A gamepad with motors reports the last rumble SDL handed its driver on
//     its right stick: the low-frequency motor (0..65535) halved on raw axis
//     2, the high-frequency one on raw axis 3. When a rumble stops (SDL hands
//     the driver 0 and 0, at the script's word or because its time is up),
//     it reports on raw axis 0 how many milliseconds the rumble lasted by
//     SDL's clock. So the script reads back, through love.joystick.getAxis(),
//     what reached the pad and for how long.
//   - The DualSense lets go of its button when its rumble stops.
//   - A pad told to rumble both motors at full, setVibration(id, 1, 1, ...),
//     is unplugged.

typedef struct {
    const char *name;
    Uint16 type;
    Uint16 vendor;
    Uint16 product;
    bool motors;
    bool at_start;       // plugged in before the engine starts its joysticks
    int held;            // a raw button
    bool lets_go;        // of it when its rumble stops
    const char *mapping; // SDL's mapping after the GUID and name; NULL: SDL's own
    SDL_JoystickID id;
    SDL_Gamepad *gamepad;   // the fixture's own reference, for a gamepad
    SDL_Joystick *joystick; // and to its joystick
    Uint16 low, high;       // the motors, as the driver last set them
    Uint64 since_ms;        // when they last changed to a rumble
} TestPad;

enum {
    PAD_AXES = 6, // left and right stick, two triggers
    PAD_BUTTONS = SDL_GAMEPAD_BUTTON_DPAD_RIGHT + 1,
    STICK_AXES = 2,
    STICK_BUTTONS = 4,
    DINPUT_CROSS = 1,
    GUID_TEXT = 33,       // what SDL_GUIDToString() needs
    RUMBLE_MS_AXIS = 0,   // left stick x
    RUMBLE_LOW_AXIS = 2,  // right stick x
    RUMBLE_HIGH_AXIS = 3, // right stick y
    UNPLUG_DELAY_MS = 1,  // from the rumble call, on SDL's timer thread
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

enum { STICK_HELD = 2, STICK_2_HELD = 3 };

static TestPad pads[] = {
    {"CLove test stick", SDL_JOYSTICK_TYPE_ARCADE_STICK, 0, 0, true, true, STICK_HELD},
    {"CLove test DualSense", SDL_JOYSTICK_TYPE_GAMEPAD, SONY, DUALSENSE, true, true, DINPUT_CROSS,
     true, dinput_order},
    {"CLove test Xbox Series", SDL_JOYSTICK_TYPE_GAMEPAD, MICROSOFT, XBOX_SERIES, true, false,
     SDL_GAMEPAD_BUTTON_NORTH},
    {"CLove test Switch Pro", SDL_JOYSTICK_TYPE_GAMEPAD, NINTENDO, SWITCH_PRO, false, false,
     SDL_GAMEPAD_BUTTON_EAST},
    {"CLove test stick 2", SDL_JOYSTICK_TYPE_ARCADE_STICK, 0, 0, false, false, STICK_2_HELD},
};

static bool is_gamepad(const TestPad *pad) { return pad->type == SDL_JOYSTICK_TYPE_GAMEPAD; }

// SDL's timer thread: the pad goes away as an unplugged one does.
static Uint32 SDLCALL unplug(void *userdata, SDL_TimerID timer, Uint32 interval) {
    (void)timer;
    (void)interval;
    TestPad *pad = userdata;
    if (!SDL_DetachVirtualJoystick(pad->id)) {
        SDL_Log("CLOVE_TEST_INPUT=gamepad: %s did not unplug: %s", pad->name, SDL_GetError());
    }
    if (pad->gamepad) {
        SDL_CloseGamepad(pad->gamepad);
    } else {
        SDL_CloseJoystick(pad->joystick);
    }
    return 0; // once
}

// The rumble that just stopped: how long it lasted, and the DualSense's
// button.
static bool report_stop(TestPad *pad) {
    Uint64 lasted_ms = SDL_min(SDL_GetTicks() - pad->since_ms, SDL_JOYSTICK_AXIS_MAX);
    bool ok = SDL_SetJoystickVirtualAxis(pad->joystick, RUMBLE_MS_AXIS, (Sint16)lasted_ms);
    if (pad->lets_go) {
        ok = ok && SDL_SetJoystickVirtualButton(pad->joystick, pad->held, false);
    }
    return ok;
}

// Called by SDL_RumbleJoystick() and SDL's update with the joysticks locked,
// and again every two seconds with the same strengths while a rumble lasts.
// The axes and buttons set here are read on SDL's next update, at the end of
// the frame.
static bool SDLCALL rumble(void *userdata, Uint16 low, Uint16 high) {
    TestPad *pad = userdata;
    if (low == SDL_MAX_UINT16 && high == SDL_MAX_UINT16) {
        return SDL_AddTimer(UNPLUG_DELAY_MS, unplug, pad) != 0;
    }
    if (!is_gamepad(pad)) {
        return true;
    }
    bool was_on = pad->low || pad->high;
    bool changed = low != pad->low || high != pad->high;
    pad->low = low;
    pad->high = high;
    if (changed && (low || high)) {
        pad->since_ms = SDL_GetTicks();
    }
    bool ok = SDL_SetJoystickVirtualAxis(pad->joystick, RUMBLE_LOW_AXIS, (Sint16)(low / 2)) &&
              SDL_SetJoystickVirtualAxis(pad->joystick, RUMBLE_HIGH_AXIS, (Sint16)(high / 2));
    if (ok && was_on && !low && !high) {
        ok = report_stop(pad);
    }
    return ok;
}

static bool open_pad(TestPad *pad) {
    // Opened as a gamepad here, before the engine sees it: SDL makes gamepad
    // button events only for a joystick that is open as one, and the held
    // button is pressed at the first update, which may come before the
    // engine opens it.
    if (is_gamepad(pad)) {
        pad->gamepad = SDL_OpenGamepad(pad->id);
        pad->joystick = pad->gamepad ? SDL_GetGamepadJoystick(pad->gamepad) : NULL;
    } else {
        pad->joystick = SDL_OpenJoystick(pad->id);
    }
    return pad->joystick != NULL;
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
    if (!mapped || !open_pad(pad) ||
        !SDL_SetJoystickVirtualButton(pad->joystick, pad->held, true)) {
        SDL_Log("CLOVE_TEST_INPUT=gamepad: %s: %s", pad->name, SDL_GetError());
        return false;
    }
    return true;
}

static bool plug_in_all(bool at_start) {
    for (size_t i = 0; i < SDL_arraysize(pads); i++) {
        if (pads[i].at_start == at_start && !plug_in(&pads[i])) {
            return false;
        }
    }
    return true;
}

// Before the engine starts its joysticks (joystick_init()), which then finds
// these two there.
bool clove_test_gamepad_at_start(void) {
    // A hidden window never has the keyboard focus, and SDL drops a press
    // made while no window of the app has it, unless told otherwise.
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    // SDL counts how often a subsystem was started: the engine's start
    // after this one is no second start.
    if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD)) {
        SDL_Log("CLOVE_TEST_INPUT=gamepad: %s", SDL_GetError());
        return false;
    }
    return plug_in_all(true);
}

// After love_load, before the first frame.
bool clove_test_gamepad(void) { return plug_in_all(false); }
