unreleased:
========================
* added: warn on startup if the previous session did not close normally.
* added: keep the three latest FH script errors in the save directory.
  Set c.game_version in config.fh to identify the build in each report.
* added: love_touchreleased(t) now reports whether the system canceled the
	touch in t[7]. A normal lift reports false. Backgrounding cancels any
	fingers still held. Press, move and polling keep their original fields.
* added: love.system.openURL(url) opens a web page in the player's browser, or
	a page of the App Store in the App Store. https only; a hidden run
	prints the address and opens nothing.
* added: love.store, one-time purchases on iOS through StoreKit 2: names and
	prices from the App Store, buy, restore, and what is owned, also without
	a network. love_store(e) hears of purchases, approvals that come later
	and refunds. Elsewhere there is no store and every call answers false;
	CLOVE_STORE=<mode> pretends one, to build a shop without Apple.
* added: love.image.releasePixels(image) frees the pixels an image keeps in
	memory beside its texture. A game that only draws its pictures held
	every one twice.
* added: love.model.unload(file) gives back the memory of a GLB file loaded
	beside the scene's own. Until now each one stayed until the scene went.
* fixed: on Apple's OpenGL every texture of a 3D model kept a second copy of
	its picture in the process's memory.
* added: iOS apps carry a privacy manifest (PrivacyInfo.xcprivacy), and
	build_ios.sh ends with a check of the built app for what App Store
	Connect refuses at upload (platform/ios/check_app.py).
* changed: SDL's HIDAPI is off on iOS, so an app no longer links
	CoreBluetooth. It only drove Steam Controllers there, and CLove never
	switched that on; other gamepads work through Apple's GameController.
* added: build_ios.sh --cmake passes an argument on to CMake, and JOBS sets
	how many files it compiles at once.

version 0.8.0 24.12.2026:
========================
* fixed: love.filesystem.saveDocument(), which the 2D editor saves levels
	with, always failed in a clove.exe cross-built with MinGW-w64: its C
	library refuses fopen()'s "x" mode. A native MSYS2 build was right.
* added: ready-made programs for each release. release.yml, started by hand,
	builds and tests clove for Linux and macOS (both arm64 and amd64) and
	Windows, and tools/package_release.sh packs each with the licences.
* changed: re-synced the vendored FH (src/3rdparty/FH) with upstream, its
	release 1.0.rc7. Only the version and the manual changed.
* changed: the GitHub checks (check.yml, ios.yml, metal.yml) are started by
	hand, for a release, and no longer by every push and pull request. In
	between, run tools/check.sh and the Docker recipes locally.
* fixed: love.filesystem.getSaveDirectory() crashed the game when the system
	gave no save directory. It is an error a game can catch with pcall().
* added: a game may stand upright on iOS. config.fh's c.orientation is
	"landscape" (default, as before), "portrait" or "any"; build_ios.sh reads
	it for the app's Info.plist, or takes --orientation. When the picture
	turns, love_resize gets the new size and love.window.getSafeArea() the
	new edges. No effect on desktop, where a wrong name is an error too.
* added: love.system.share(path[, x, y, w, h]), the iOS share sheet for a
	picture or a video the game wrote. The rectangle is the button it belongs
	to, where an iPad's popover points. build_ios.sh --photos-text gives the
	reason iOS wants before "Save Image" may be in the sheet; without it the
	entry is left out. Answers false on desktop.
* added: a touch says whether it is a pen: t[6] of the love_touch* callbacks
	and [4] of love.touch.getTouches() are true for an Apple Pencil's tip.
	A pen's pressure is what it measured (its lightest touch read 1, the
	value for a screen that cannot tell), and the mouse press SDL makes up
	from a pen has istouch set, so a game that handles touches does not
	take it for a mouse.
* added: love.motion, how far the phone is tilted from its resting pose, for
	light that moves over a surface. start(), stop(), recenter() and
	getTilt() -> [x, y], smoothed, in the picture's own axes whichever way
	it is turned. From Core Motion's gravity, which needs no permission; the
	sensor runs only between start and stop and rests in the background.
	[0, 0] on desktop and in the Simulator, where CLOVE_TILT=x,y stands in
	for the sensor.
* added: love.haptics, what the player's hand feels on an iPhone.
	impact(style[, intensity]) with light, medium, heavy, soft or rigid,
	selection() and notify("success" | "warning" | "error") are UIKit's
	feedback generators, kept ready as a finger lands;
	startTexture(intensity, sharpness), updateTexture() and stopTexture()
	are one continuous Core Haptics vibration for rubbing and dragging.
	Everything stops when the app leaves the front. isSupported() and every
	call answer false on desktop, iPad and the Simulator, and do nothing.
* changed: sound on iOS plays in Silent mode by default; config.fh's
	audio_category chooses. The audio session is now Playback mixed
	with other audio: the game is heard with Silent mode on, and the
	player's music plays on underneath at its own volume. It was Ambient,
	which Silent mode mutes, so a phone in Silent mode played no sound at
	all. SDL's own Playback session would lower that music for the whole
	game (it always adds duck-others), so the device opens as Ambient and
	the engine then makes the session Playback; SDL is not patched.
	c.audio_category = "solo" (plays in Silent mode, other audio stops),
	"ambient" (Silent mode mutes the game, other audio plays on) or
	"soloambient" (muted too, other audio stops) chooses another; "mix"
	is the default, and any other value is an error on every platform.
	An SDL_AUDIO_CATEGORY environment variable still wins, and the
	engine then leaves SDL's session alone. On iOS the audio device now
	opens after config.fh, and the engine prints the session it ended
	with ("CLove audio: iOS session playback, mix with others");
	tests/fh/test_audio_session*.fh check it in the simulator
	(run_tests_sim.sh's new "# ios-console:" lines, with SDL's CoreAudio
	driver). Desktop sound is unchanged; the key only does something on
	iOS.
* added: the 3D scenes on iOS. platform/ios/build_ios.sh --3d builds the
	app with CLOVE_3D (love.scene, love.model, GLB models, Box3D); the
	scene shaders take the GLSL ES 3.00 version line and highp precision
	on OpenGL ES, and the scene sources build under Xcode's 64-to-32-bit
	warnings. tests/ios_3d/run.sh draws a GLB from above in the iOS
	Simulator and checks the screen; CI runs it and an unsigned device
	build with 3D.
* added: platform/ios/build_ios.sh --files (CLOVE_IOS_FILES): the app's
	Documents folder shows in the Files app, for what a game writes there
	for the player to keep.
* fixed: on iOS, a signed device build that only changed the game's files
	(an incremental build) left the app with a broken signature ("a sealed
	resource is missing or invalid"), and the phone refused to launch it.
	Xcode signs the bundle once and does not sign it again when only the
	game copied in afterwards changed; platform/ios/bundle_game.sh now
	signs it again, with its own identity and entitlements, whenever the
	copy changed something.
* changed: a window on the desktop appears with the game's first frame. It
	used to be shown when it was made, before config.fh and love_load ran,
	and stood empty all that time: on Windows black, at the size it had
	before the game set its own (a game loading 300 ms of assets showed a
	black window with a white edge of the old size first). Now it is made
	hidden and shown between the first frame's drawing and its present,
	once the GPU has finished that frame, so the frame is the first thing
	on screen, at the size and position config.fh and love_load set. The
	window's framebuffer is made to follow that size before the frame is
	drawn (one swap with nothing drawn): a first frame used to fill only
	the old size's corner of a window love_load had made bigger. Full
	screen asked for before the first frame (config.fh's
	window_fullscreen / window_fullscreentype, or setFullscreen in
	love_load), which SDL applies only as it shows the window: love_load
	gets the full-screen size from love.window.getDimensions() and
	love.graphics.getWidth() / getHeight() as before, and the first frame
	is drawn at it. On Windows that window too appears with its first
	frame, already full screen: the frame is drawn in the hidden window
	at the full-screen size, which is then given back its windowed size
	for when the game leaves full screen. On macOS and Linux full screen
	comes after the show (an animated change of Space, the window
	manager), so there such a window is shown just before its first frame
	is drawn, and is black until then. An error in love_load shows the
	error screen in a window as before. The window takes the focus as it
	did. The deprecated Lua loop readies its first frame the same way.
	Hidden runs (CLOVE_HIDDEN), iOS and the web are unchanged.
	tests/first_frame watches a window on X11 from outside (CI and
	CLOVE_CHECK_VISIBLE=1): not mapped while love_load runs, mapped at
	love_load's size showing frame 1 first though frame 1 is slow to draw,
	and the error screen for an error in love_load.
	tests/first_frame/fullscreen asks for full screen in config.fh and in
	love_load, in a window on Linux and Windows in CI.
* added: love.window.isVisible(): whether the window is on screen, shown and
	not minimized, as LOVE's. False in love_load on desktop, true from the
	first frame on; on macOS and Linux already in the first love_draw of a
	window that asked for full screen. A hidden run answers what a window
	on screen would. tests/fh/test_window_visible.fh, which CI also runs
	in a window on every OS.
* fixed: a Linux clove did not start on a system with libGL but without
	GLVND's libOpenGL.so.0 (Ubuntu 22.04 with libgl1 and no libopengl0, for
	one): "error while loading shared libraries: libOpenGL.so.0". CMake
	linked libOpenGL.so.0 + libGLX.so.0 wherever they were installed at
	build time, and glew's own CMake did so whatever it was asked to. Linux
	builds now take OpenGL from libGL.so.1 alone (OpenGL_GL_PREFERENCE
	LEGACY in CMakeLists.txt, and glew_s linked to it), which every desktop
	Linux with OpenGL has; GLX, EGL and Wayland contexts work through it as
	before. A Clang build also needed libGLX.so.0, libGLU.so.1, libSM,
	libICE, libXext, libXxf86vm, libXrandr and libXi, with or without
	libOpenGL.so on the build machine, none of which CLove calls (SDL
	opens X11 itself); CMakeLists.txt no longer links them.
	tests/linux_libs/check.sh reads the built clove's NEEDED entries and
	fails on any library but libGL.so.1, the C library and its parts, zlib
	and the C++ runtime, or without libGL.so.1. It runs on every Linux
	build tools/check.sh and tests/golden/run_golden.sh make, and on the
	lua CI job's build. Windows and macOS link as before.
* changed: the CLove logo. The o of "Clöve" is now a pink heart under the
	umlaut (the heart-ö), drawn on a pixel grid and as smooth vectors; the
	owner chose it. README.md shows it in a light and a dark version.
	docs/brand/ holds the SVGs and PNGs, the pixel drawings, the iOS icon
	set, the favicon, the desktop icons, the 4-frame heartbeat for boot
	screens (a sprite sheet with its JSON in the studio's sheet format) and
	the credit line "MADE BY MUREȘAN VLAD", with a short guide in
	docs/brand/README.md. opt/CLoveLogo.png, opt/icon.png (now 512 x 512)
	and platform/ios/icon.png (now 1024 x 1024, opaque) are the new
	pictures; no code changed. The error screen's colours were already the
	brand's (#E33C77, #FB78AC).
* added: iOS (iPhone and iPad), tested in the iOS Simulator only: not yet on
	a device, nothing signed. The same CMakeLists.txt builds it
	(CMAKE_SYSTEM_NAME=iOS, Xcode generator), with the game inside the app;
	platform/ios/build_ios.sh configures, builds, installs on a simulator
	and launches. OpenGL ES 3.0 through SDL's UIKit backend draws with the
	desktop renderer (GLSL ES 3.00 preamble, wide lines as triangles),
	full screen in landscape, in pixels everywhere: getWidth(), the
	viewport and every pointer position, with getDPIScale() the pixels per
	point. Frames are paced to the display with vsync on. In the background
	the game gets no update, no draw and no GL, and its sound is paused.
	The app bundle is read-only on a phone, so writes go to the save
	directory, which the engine sets up before main.fh runs.
	platform/ios/run_tests_sim.sh runs the FH test suite in a simulator,
	one app with every test, and .github/workflows/ios.yml runs it in CI.
	Decisions, state and open risks: docs/IOS_PORT.md.
* added: gamepad kinds, button labels and vibration for FH games.
	love.joystick.getGamepadType(id) is SDL's name for the pad: "ps3",
	"ps4", "ps5", "xbox360", "xboxone", "switchpro", "joyconleft",
	"joyconright", "joyconpair", "gamecube", "steam", "standard" (a pad SDL
	knows no kind of), "unknown" for a joystick that is not a gamepad.
	love.joystick.getButtonLabel(id, button) is what is printed on a
	button: "a", "b", "x", "y", "cross", "circle", "square", "triangle", or
	"unknown". CLove's "a", "b", "x", "y" are positions (south, east, west,
	north), so a game draws the prompt from the label: cross on a
	PlayStation pad's "a", A on a Switch pad's "b".
	love.joystick.setVibration(id, low, high, seconds) rumbles the two
	motors at 0..1 for that long (SDL stops at 65.535 s); 0 seconds stops
	it, where SDL's 0 ms would rumble until told otherwise. It returns
	whether the pad took it, false on a pad with no motors even for a stop,
	and love.joystick.hasVibration(id) says whether it can.
	love.joystick.getJoysticks() lists the ids of the connected joysticks,
	in the order they came: SDL's ids start at 1 and are not indices.
	tests/fh/test_gamepad.fh, with five virtual pads (a plain stick and a
	DualSense there from the start, then an Xbox Series pad, a Switch Pro
	and a second stick) that tools/check.sh plugs in through SDL's virtual
	joystick driver (CLOVE_TEST_INPUT=gamepad, tests/input/gamepad.c). It
	times the rumbles, releases a gamepad button and unplugs the first pad
	in the list and one in the middle.
* fixed: love_joystickpressed(j) and love_joystickreleased(j) never reached
	an FH game: the engine passed joystick buttons to the Lua callbacks
	only. Now j = [id, button] with an integer id; button is the gamepad
	button's name ("a", "dpup", "touchpad", ...) for a gamepad, once per
	press, and the raw button number for a joystick that is not one.
	Unplugging a pad releases the buttons it held.
* fixed: love.joystick kept room for one joystick and its count was the
	number plugged in at start, never updated. A pad plugged in after the
	start was invisible to every call (Bluetooth pads usually are), a later
	one took the first one's place, two at the start read past the end of
	the list (Stuck in the Box stayed keyboard-only then), unplugging left
	the pad open, and quitting with a pad that was there at the start
	dereferenced a null pointer. The engine now keeps every connected pad,
	in the order they came, and love_load sees those that were plugged in
	before the game started. isConnected() of an id that is not there no
	longer prints an error. An id that is no id (-1, 1.5, 2^40, NaN) went
	straight into a cast to SDL's unsigned 32-bit id, which C leaves
	undefined; every call refuses it now, and isConnected() says false.
* fixed: love.joystick.isDown(id, name) on a gamepad read the raw button
	with the gamepad button's number, which is another button on a pad
	whose driver orders them differently (DirectInput puts square first). It
	reads the gamepad button through SDL's mapping now; a number is still
	the raw button. A name that is no button is an error instead of "a".
	The names are SDL's, so "misc1", "paddle1".."paddle4", "touchpad" and
	"misc2".."misc6" work too.
* fixed: love.timer.sleep(ms) read an argument that was not there when it
	was given none, and cast the milliseconds to a short on their way to
	SDL_Delay's unsigned 32 bits, so sleep(-1) or sleep(40000) slept for
	about 49 days. A negative count sleeps 0 ms now, as LOVE's does, so a
	frame limiter's sleep(budget - spent) that dips below 0 is safe; a
	missing or non-finite count, or one past 2^32 - 1, is an error.
	tests/fh/test_timer_sleep.fh.
* fixed: an error in an input, window or lifecycle callback (love_keypressed,
	love_mousepressed, love_touchpressed, love_joystickpressed, love_focus,
	love_resize, ...), in love_config or in a love_quit asked by the
	window's close button was reported wrapped in itself, "error:
	main.fh:2:30: error: boom", with its traceback twice: the engine set
	or printed the error from its own rendered text first, and fh_get_error()
	renders into the buffer it reads. And the rest of the frame's input
	still ran the script, on top of the failed call, so a second failure
	replaced the first one's message. The error is reported once as it
	happened now, and no callback runs after it (src/fhapi/callback.c);
	love_quit() still gets its chance to clean up when the loop is over.
	tests/callback_error/run.sh, which tools/check.sh runs with a burst of
	each kind of input.
* added: touch input on every platform with a touch screen. The callbacks
	love_touchpressed(t), love_touchmoved(t) and love_touchreleased(t), with
	t = [id, x, y, dx, dy, pressure] (id a small integer, the same while the
	finger is down; x/y in pixels; a cancelled finger is released), and
	polling: love.touch.getTouches() and love.touch.getPosition(id). The
	mouse callbacks get a fourth element, m[3] = istouch, true for the mouse
	SDL makes from the first finger, so a game that handles touches can
	ignore it. CLOVE_MOUSE_TOUCH=1 turns the mouse into a finger as well.
	tests/fh/test_touch_events.fh, driven by tools/check.sh's fixture.
* added: the callbacks love_visible(visible) and love_lowmemory(): the app
	left the screen or came back, and the OS is short of memory. They come
	from the OS (iOS), never on desktop; love_quit() is called once when the
	OS ends the app, and cannot veto it. The first dt after a return is one
	frame, not the time away. tests/fh/test_lifecycle_background.fh and
	test_lifecycle_terminate.fh, driven by the fixture.
* added: config.fh's c.identity and c.organization name the save directory,
	SDL_GetPrefPath(organization, identity), and make it the directory
	love.filesystem.write() and friends write to and read from, ahead of the
	game's own files. love.filesystem.getSaveDirectory() with no arguments
	returns it, "CLove" / "myGame" when config.fh names neither, as before.
	tests/fh/test_save_identity.fh is the first test with a config.fh of its
	own: the runners copy tests/fh/configs/<test>.fh next to the test.
* added: CLOVE_GL_DEBUG=1 prints the GL limits at start and every GL error
	with where it was found: the end of a frame, an upload, a canvas, a
	shader.
* changed: an error in config.fh's love_config stops the game at once, with
	the error screen and exit code 1. The game used to go on with the script
	stopped.
* fixed: a game crashed when there was no audio device, which is the case
	when SDL_AUDIO_DRIVER names a driver that is not there and, on iOS, when
	the app starts during an audio interruption. A stream source queued
	into buffers OpenAL had never made, read back counts OpenAL never wrote
	and decoded past the end of its file (a segmentation fault in
	stb_vorbis), and a static source failed to load with "file does not
	exist". Now the engine says once that the game runs without sound, and
	every source loads silent: a missing file is still an error, the length
	is known, play() leaves the source stopped. tests/audio_none, run by
	tools/check.sh with SDL_AUDIO_DRIVER=nosuchdriver.
* fixed: love.shader.send(shader, name, [a, b, c, d]) sent every four
	numbers as a mat2, which GL refused for a vec4; it goes by the uniform's
	declared type now.
* fixed: glyphs bigger than about 90 pixels never drew: every glyph page was
	128x128 and GL refused the upload. A font's pages now grow, in powers of
	two, to hold its biggest glyph.
* fixed: a line width above 1 left a GL error behind on every frame that
	drew a line on desktop, where the core profile draws lines 1 pixel wide
	and refuses a wider width. The width is clamped to what the context
	takes, so CLOVE_GL_DEBUG reports only real errors; the lines look as
	they did.
* added: docs/GRAPHICS_BACKEND.md, the spec for moving CLove's OpenGL code
	behind a C backend interface and adding a Metal backend (macOS first,
	iOS later; GL stays for Linux and Windows and as the fallback on Apple).
	With it, a draft of the interface, src/graphics/backend/backend.h, which
	the engine does not build yet (tests/gfx_backend/check.sh compiles it as
	strict C99, C++11 and Objective-C with ARC in every tools/check.sh run),
	and golden images: tests/golden/run_golden.sh draws 20 scenes (blend
	modes, canvases, scissor on the screen and in a canvas, clears, the
	colour mask, fonts, batches, buffers drawn frames after they were
	written, meshes, shapes, custom shaders with colours above 1.0, every
	uniform type, line widths, images, the initial state, 2D drawing moved
	in z, microui and particles, the error screen and, with --3d, the 3D
	world) on Linux under Xvfb with Mesa's llvmpipe, through Docker on a
	Mac, and compares them bit for bit with tests/golden/expected. A CI job,
	"golden images", runs them, and warns instead of failing when Ubuntu's
	Mesa is no longer the one that drew them. The engine itself is
	unchanged.
* fixed: love.image.refresh(image, imageData) crashed the engine (a
	segmentation fault) when the ImageData was the one the image was made
	from. love.graphics.newImage(imageData) took the pixels over and
	emptied the handle, and every binding given it afterwards dereferenced
	NULL. The image shares the pixels now, and its c_obj retains the
	handle (as a sprite batch retains its image), so they live until neither
	is reachable and the handle stays usable: edit it, then refresh -- LÖVE's
	newImage + replacePixels, except that refresh resets the image's filter
	and wrap, so set them again after it. love.window.getIcon() is null
	when the window has no icon, the other handle with nothing behind it.
	New test test_image_refresh_data.
* fixed: a mipmapped image drew black (love.image.setMipmapFilter()).
	graphics_Texture_setFilter() built the mipmaps while
	GL_TEXTURE_MAX_LEVEL was still 0, where an image's first filter, without
	mipmaps, leaves it; glGenerateMipmap only fills the levels up to it, so
	it made none, the max level went up after it, and GL samples a texture
	with undefined levels as black (Apple's driver logs "texture
	unloadable"). The max level is set first now, in the iOS branch's
	buildMipmaps(), whose shape (minFilterFor(), setAnisotropy())
	graphics_Texture_setFilter() takes, so the two agree. Vector art drawn
	at a new size, which re-rasterizes it into the same texture, rebuilds
	its mip chain as well. A mipmapped image draws what LÖVE draws with the
	same GL calls: its own colours at any scale, and fine detail averaged
	away when small (a 1-px black and white checker drawn at 0.3 is mid
	grey, 128). New test test_image_mipmaps.
* added: hidden runs. CLOVE_HIDDEN=1 runs a game with nothing on screen: no
	window, no Dock icon or menu bar on macOS (from the bare binary: inside a
	.app bundle, Info.plist gives it a Dock icon all the same, and the log
	says so), the focus stays with whoever is working and the display may
	sleep. The game loop, audio, injected test input and CLOVE_SCREENSHOT /
	CLOVE_ERROR_SCREENSHOT work as before. The window exists but is never
	shown, and SDL is told the process is a background app. Frames are drawn
	in the hidden window's own framebuffer when a probe at start-up finds
	that it keeps what is drawn, as on macOS and with Mesa, and then a
	hidden picture is the visible one byte for byte; elsewhere, or with
	CLOVE_HIDDEN=offscreen, in an offscreen framebuffer with the window's
	depth, stencil and multisampling (src/graphics/offscreen.c), whose
	smoothed edges can differ by up to a quarter of full intensity. A hidden
	run is always windowed: SDL keeps a fullscreen request pending. SDL's
	swap interval stays 0 and vsync, when on, paces the frames at the
	display's rate by itself. A hidden run says so in its log, and on which screen.
	tools/check.sh, tests/run_tests.sh, tests/run_3d.sh,
	tools/make_screenshots.sh, tools/profile_aurelia.py and the Python checks
	run every game hidden unless CLOVE_HIDDEN=0; agents should run games
	hidden, and silent (SDL_AUDIO_DRIVER=dummy), on a developer's computer.
	tests/hidden checks the pixels, a canvas made mid-frame, setMode() and the
	error screen on both screens, and watches from outside that no window
	ever reaches the screen (macOS: also no Dock icon, no activation, no
	display kept awake; Linux: never mapped). CI keeps two jobs in windows
	on screen.
* changed: love.graphics.captureScreenshot() reads the screen, also when a
	canvas is bound; it read whatever framebuffer was bound, a canvas at the
	window's size. Every engine path back to the screen goes through
	graphics_bindScreen().
* changed: the clipboard test (tests/fh/test_system_and_canvas.fh) writes
	to the system clipboard only in CI or with CLOVE_TEST_CLIPBOARD=1, so a
	local test run no longer replaces what the person at the computer copied.
* fixed: love.mouse.setPosition()/setX()/setY() in a hidden run no longer
	moves the real pointer: SDL warps it even for a window not on screen. The
	game and the built-in UI get the motion event a warp would send instead.
* fixed: a crash, now and then, when a sound was freed just after play():
	one the game dropped as soon as it played it, when the garbage
	collector came by at once, or one played just before the game quit.
	mojoAL hands play() to its mixer thread, which then loads the source
	without a lock, and the garbage collector deleted the source meanwhile:
	the mixer read its freed stream (a segmentation fault, or a hang on a
	mutex in freed memory). CLove now keeps the mixer out while it deletes
	a source. test_audio_wav crashed on a CI runner this way.
	tests/audio_free, run by tools/check.sh with the dummy device mixing
	without pause, crashed or hung in 5 runs of 5 before the fix.
* fixed: a static source made right after another was collected could start
	as "playing": play() then did nothing and it was never heard. Freeing a
	static source left an OpenAL error behind, and the next source made took
	it for its own and stopped setting itself up. New test
	test_audio_source_after_gc.
* fixed: test_audio_stream_tell_loop failed now and then on CI's macOS Intel
	runner with "nothing was compared with the sound". It read tell() once a
	frame and stopped after three loops, and comparing with the tone takes
	two readings within 0.15 s of a loop, so frames that far apart left it
	with nothing to compare. It now reads tell() about every millisecond for
	part of each frame, and runs until it has compared at least three times
	with the tone and three times with the silence, for at most 20 s, with a
	message saying how far it got.
* fixed: tests/audio_device failed now and then on a slow CI runner
	(macOS Intel) with nothing wrong: SDL's dummy device keeps an uneven
	pace, and the speed after the format change came out 1.42 times the
	speed before, past the 1.4 the test allowed, when the bug it guards
	against gave 2. The test-only hook now goes from stereo float to 8
	channels of 8-bit samples (the same bytes per frame), which makes that
	bug play the sound 4 times too fast, and the test allows anything under
	2 times.
* fixed: a crash at startup on Linux under Wayland (the default desktop
	session on most distributions now), after "Error: Could not init
	glew!". SDL's OpenGL context there is an EGL one, with no GLX display,
	and glewInit() fails without one although every GL function is already
	loaded. CLove now calls glewContextInit(), the part of glewInit() that
	loads the GL functions; the GLX/WGL part was never used. X11 with EGL
	(SDL_VIDEO_FORCE_EGL=1) crashed the same way. When OpenGL 3.3 really is
	missing (no window, no context, no 3.3), the game now stops with a
	message box and exit code 1 instead of a segmentation fault.
	tools/check.sh draws tests/fh/test_graphics_2d_render.fh on EGL and
	checks the pixels, and checks the message under Mesa limited to GL 3.2.
* changed: stb_image, the image decoder, is v2.34 (November 2026), and
	stb_image_write v1.19; they were v2.06 (2015) and v1.02 (2016). Both are
	vendored unmodified, as stb_vorbis is: the old copies were upstream plus
	a trailing blank line each. In between come many fixes for crafted or
	broken files, overflow-checked allocations, "security errors" in 2.28
	among them. stb_image keeps its error message per thread now, so
	love.asset's worker threads, decoding at the same time, no longer all
	write one global. Every image in the repository (91 PNG, 22 JPEG) decodes
	to the same bytes as before. src/include/stb_image.c is upstream's
	stb_image.h under the name CLove includes it by.
* removed: src/3rdparty/Chipmunk2D (6.0.0) and src/3rdparty/zlib (1.2.10),
	and their files in licenses/. Neither was built: CMakeLists.txt only
	had them in a comment, "kept for reference", since Box2D replaced
	Chipmunk2D. Both had newer major versions upstream (Chipmunk2D 7.0.3,
	zlib 1.4), and updating code that nothing compiles would only have made
	it look maintained. FreeType, PhysFS and stb_image keep their own
	inflate code and are unaffected. Git history keeps both folders.
* deprecated: the Lua backend (-DUSE_LUA=ON). It still builds, and CI checks
	that, but it gets no new work; CMake warns when it is enabled. FH is CLove's
	scripting language.
* changed: the Lua backend (-DUSE_LUA=ON) embeds Lua 5.5.1 (August 2026); it
	was Lua 5.1.5, from 2012. src/3rdparty/lua is Lua's src/ unmodified,
	plus its doc/ and README. The 5.1 copy had one real local change: main()
	commented out in lua.c and luac.c. CMake now leaves those two files out
	of the library instead. Scripts get what Lua 5.2 to 5.5 brought
	(integers, utf8, goto, integer division, the "global" declaration) and
	lose what they removed: setfenv, module, unpack (now table.unpack),
	loadstring (now load). Numbers keep working as they did: a binding
	that takes an integer truncates 127.5 to 127, as on 5.1, instead of
	reading 0 or raising "number has no integer representation".
* fixed: the Lua backend did not build. lua_mainactivity.c still used SDL 2's
	window and key events, GCC 10 and later refused event.h's two variables
	(each file got its own definition), and at exit SDL_Quit() closed the
	audio devices before audio_close(), which then crashed. tests/lua is a
	smoke test for it, and the CI job "lua backend (linux)" builds the
	backend and runs it.
* fixed: keys and clicks a game received while its 2D editor was switched
	off were parked anyway and replayed on the first frame after F1, so a
	player's E flipped the Tiles tool's erase switch, T / N / V changed the
	tool, R and G the tile mode, [ and ] the layer, a click painted a tile
	and an Esc closed the editor again. Input is now dropped while it is
	off and the queue is emptied when it is switched on; an Esc that
	switches it off ends what that frame's keys do.
	tests/fh/test_editor_host_input.fh.
* fixed: a "levels" folder that could not be made was only logged, and
	the first settings write or Ctrl+S then raised io_open()'s error and
	ended the game with the level unsaved. The levels now fall back to the
	game directory; doc_save() and prefs_save() open through pcall, log
	"could not save <path>" and leave the level dirty; Save first and Save
	and quit do not switch or quit after a failed save, Save as stays put,
	and a failed Rename or Delete is logged rather than fatal. A nested
	folder written with backslashes is made component by component.
	tests/fh/test_editor_hosting.fh.
* fixed: a tile copied off the map (Alt+drag) or picked on the palette
	kept its sheet ids across a level switch, and ids are per level, so it
	was stamped from whichever sheet had the same id there. The brush now
	moves to the new level's sheet of the same file (brush.for_level), the
	palette follows, and cells of a sheet the level does not have are
	holes, counted in the console. tests/fh/test_editor_brush.fh.
* fixed: a tile that is not solid itself but has settings collides as them
	wherever a solid layer makes its cell collide -- a sensor there is a gap
	in the wall -- yet the Tilemap panel hid them. They now show whenever
	the tile has settings, under "In a solid layer it collides as:".
	tests/fh/test_editor_tiles.fh.
* changed: markers and regions do not rotate. The gizmo had a rotate knob
	and the inspector an Angle for them, but a region was drawn and read
	(scene.regions_at) axis-aligned. kind.rotates says which kinds turn;
	switching an entity to a kind that does not squares it up, and a level
	written by hand with a turned region loads squared up. kind.shows()
	lists only the optional sections; kind_common_sections() and
	PlaceTool's unread tool.shape are gone. tests/fh/test_editor_kinds.fh.
* changed: the Region tool lays out an area by dragging, corners snapped
	(to the cells with Snap to tile cells on), with a live outline; a click
	still drops a default-sized one. tests/fh/test_editor_kinds.fh.
* changed: pasted and duplicated entities get names of their own: a name
	the level already has becomes "<name> copy", then "<name> copy 2", and
	an editor-given "Marker 2" takes the new id. Duplicate no longer
	appends " copy" itself. tests/fh/test_editor_clipboard.fh.
* added: editor_scene_file(ed), the open level as a path from the game
	directory (editor_scene_path() is the bare name inside the levels
	folder). The package README lists the Marker and Region tools; the
	game example reads a "spawn" marker for the crate and shows the
	top-down editor_new() options; scene.regions_at() is at_point() kept
	to regions, and the Tiles tool's two span previews share one helper.
* added: pick from the map in the 2D editor's Tiles tool. Alt+click (or I
	over the scene) takes the topmost visible tile under the pointer as the
	brush and makes its layer the current one; Alt+drag copies a rectangle
	of the current layer as the brush -- a pattern that may mix sheets and
	have holes, which stamping leaves alone. The brush is now a small family
	(brush/brush.fh: SheetBrush for a palette block, MapBrush for copied
	cells) read through cell(), covers(), first(), w and h by stamping,
	Rect, Fill (its first tile), the ghost preview, the palette outline and
	footer, the tile settings section, Brush -> sprite / entity and the name
	box; brush_cols, brush_rows and brush_tile_exists are gone, and an
	[sheet, col, row] array a host sets still works. Alt is latched at the
	press the way Shift is. tests/fh/test_editor_brush.fh.
* added: markers and regions in the 2D editor -- placed things that are
	not physics bodies. An entity has a kind: body (the default), marker (a
	named point, drawn as a pin of fixed screen size, one snap step a side
	so it covers a cell) or region (a named rectangle, drawn as a
	translucent fill with an outline). Primitives gains Marker and Region;
	Play builds bodies only; the inspector shows a kind only its sections
	(no collision, body, filter or joints for markers and regions) and can
	switch an entity's kind. The kinds are a family (kinds/kind.fh plus one
	file each, found through a registry). The document is version 3 and a
	version 2 one loads with every entity a body; opt/packages/scene reads
	up to version 3 and adds kind(e), bodies(), markers(group),
	regions(group), regions_at(x, y) and point(e). opt/examples/fh/game
	builds its world from scene.bodies(). An older scene.fh refuses a
	version 3 file rather than build bodies for its markers.
	tests/fh/test_editor_kinds.fh, test_scene_package.fh.
* changed: the 2D editor's viewport tools are a family: an EditorTool
	parent (tools/tool.fh) and one file per tool -- Select, Tiles, Nav, and
	Rect / Circle (one PlaceTool fed a spec) and Polygon -- found through an
	EditorRegistry (registry.fh, lifted from the Navigation tool's
	NavRegistry, which nav.fh now uses). viewport_input() keeps its guards
	and order and hands the press, drag and release to the current tool;
	the cursor, the brush preview and the gizmo ask it too, and the
	toolbar and Primitives menu are drawn from the registry. The Tiles
	tool's Brush, Rect and Fill are a TileMode family of their own. New
	keys: V Select, T Tiles (again: hide the palette), N Navigation (no
	longer only behind Inspector > Navigation); with Tiles up B / R / G
	pick the mode, E flips erase, [ and ] step through the layers. Help
	lists them. tests/fh/test_editor_tools.fh.
* added: any tile can carry a name in the 2D editor, solid or not --
	quicksand, a pit, a gate -- where only a solid tile could before. The
	solid flag flips on the tile's entry and keeps its name and settings;
	the entry is dropped only when it says nothing; a named tile gets an
	amber corner on the
	palette. The scene package answers per cell, for games that do their
	own tile collision: cell_is_solid(cx, cy) across layers (sensors let a
	mover through, as navigation does; nav_is_blocked() now uses it),
	solid_at(x, y), tile_name_at(cx, cy) (the front-most named tile) and
	cells_named(name). Saved levels only hold solid entries and read the
	same. tests/fh/test_editor_tiles.fh, test_scene_package.fh.
* added: copy, cut and paste in the 2D editor. Ctrl+C copies the
	selection and the joints between its entities; Ctrl+V pastes it with
	its top-left corner on the snapped cursor (or one grid step from where
	it was); Ctrl+X copies, then opens the Delete confirmation. The
	clipboard outlasts a switch of level, so a "prefabs" level works as a
	library. A paste is one undo step; every entity and joint gets a fresh
	id, links and joints inside the pasted set point at the copies, and a
	link to something left behind survives only in its own level.
* fixed: Duplicate cloned entities verbatim, so a duplicated door still led
	to the original exit and the joint between two duplicated bodies was
	not copied. It is now a paste one grid step across and remaps both.
	tests/fh/test_editor_clipboard.fh.
* added: the 2D editor can live in a real game folder. editor_new() takes
	"levels", a folder relative to the game directory (created when
	missing) where the Scene menu lists, makes, renames and deletes levels
	and editor.json is kept; "defaults", what a new level starts as
	(gravity, metre, the tile cell) and what Level > Reset puts back; and
	"snap_cells". The menu now lists only JSON files that are scene
	documents, so a game's settings.json or highscore.json is no longer
	offered as a level or for Delete, and New / Save as / Rename refuse a
	name with a folder in it. Settings > Snap to tile cells draws the grid
	at the map's cell and rounds every placement to it, per axis (placing,
	dragging, the gizmo's move and resize, polygon points, Brush -> new
	entity); the gizmo's own copy of the grid rounding is gone. Without the
	new options the editor behaves as before. tests/fh/test_editor_hosting.fh,
	which also loads a level saved by an earlier editor.
* changed: the 2D editor and scene packages give FH's global constant pool
	back to the game. FH compiles every global initializer of a program into
	one function with a 255-constant pool, names included, and the two
	packages' ~100 globals left a host room for exactly one more -- so a game
	with a global per module (Stuck in the Box, Idolbreakers) could not host
	the F1 editor. The packages now declare EDITOR_INPUT plus five maps of
	numbers (EDITOR_UI, EDITOR_IDS, EDITOR_DOC, EDITOR_TILES, EDITOR_BROWSER),
	each built by a function; lists (the palette, the theme, the cursor
	glyphs, image extensions) and lone values are functions. A host now has
	room for about 120 globals of its own; tests/fh/test_editor_headroom.fh
	declares 100. Code that read DOC_VERSION or TILE_DEFAULT reads
	EDITOR_DOC.version and EDITOR_DOC.tile_default. The editor's PIXEL, which
	would also have clashed with a game's own, is gone. Doc fixes alongside:
	the editor.fh header example, the scene.fh sprite batch comment, stale
	opt/examples/fh/editor paths in SKILLS.md and the scene README, the Help
	text on the grid step, and a SKILLS.md section on the editor and scene
	packages.
* fixed: the 2D editor's Play failed on any level holding a sensor -- an
	entity with Sensor ticked, or a tile marked sensor -- with "Box2D 3
	cannot turn sensing on or off after a Fixture exists". Box2D 3 decides
	whether a shape is a sensor when it is made, and CLove offered no way to
	ask for one. love.physics.newFixture(body, shape, density, sensor) takes
	it now as an optional fourth argument (a chain cannot be one), and
	fixture:setSensor() still only confirms what a fixture already is. The
	editor, opt/examples/fh/game and the scene README build sensors that way.
	A sensor raises no beginContact in Box2D 3; dispatching its overlap
	events is separate work. tests/fh/test_physics_sensor.fh and
	test_editor_sensors.fh.
* changed: Orbit has its own repository, github.com/MuresanVladMihail/Orbit
	(MIT). opt/packages/orbit is now a copy of it at the commit named in
	opt/packages/orbit/SOURCE.json (v0.1.2; the library, examples, tests and
	guide are the same bytes as before), so a plain clone or git archive of
	the engine still runs Aurelia and the Orbit tests. Orbit is no longer
	edited here: tools/sync_orbit.py copies a pinned commit in, and with
	--check (run by CI on every push and pull request) fails on an edited,
	added or missing file. The reference moved from the folder's README.md to
	REFERENCE.md; README.md there says what the folder is.
* fixed: SKILLS.md still called love.graphics.scale() and rotate() absolute
	setters that throw an earlier translate() away. Since PR #27 they compose
	into the current matrix, as in LÖVE, and so does shear(); the section is
	now "Transforms and the scissor". The comments in the editor's camera and
	in opt/examples/fh/physics said the same and are corrected too. The
	scene package's README looped with `for (let e in ...)`, which FH does
	not have; the example uses an index loop now.
* changed: the vendored SDL is 3.4.22 (December 2026); it was 3.4.16. This is a
	bug-fix update in the same series. src/3rdparty/SDL3 is again the release
	tarball without its test/ and examples/ directories and its CLAUDE.md
	and AGENTS.md. CLove's copy of 3.4.16 had no local changes, so none
	had to be carried over. What it fixes on CLove's platforms:
	- Linux: on Wayland with libdecor (GNOME), showing the window no longer
	  waits in a blocking libdecor_dispatch() that could hang for good.
	  Under a headless Weston, 3.4.16 hung at window creation in 5 of 650
	  starts, 3.4.22 in none. Also clipboard, HiDPI scale and relative-mouse
	  fixes; on X11, a crash at exit after the input method restarted,
	  refresh rates reported as 0, and X errors at shutdown.
	- Windows: the mouse wheel direction in relative mode, DPI handling,
	  the IME window and text offsets, and a crash opening the clipboard
	  while a window is being created.
	- macOS: no relative motion from a pending mouse warp, modifier keys
	  synchronised when a window gains focus, no spurious resizes between
	  displays.
	- iOS 27: window orientation and keyboard focus.
	SDL_Quit() no longer shuts down the event subsystem before the others.
	This does not fix the crash at start on Wayland: that one is GLEW's.
	The SDL functions CLove routes mojoAL's calls to, and the two SDL
	internals tests/input/events.c calls, kept their signatures; mojoal.c
	is unchanged.
* added: networking for games with friends. It is part of FH, not of the
	engine (the vendored FH is re-synced for it): net_host(), net_client(),
	net_poll(), net_send() ..., packets packed to the bit (net_packet_*) and
	lists sent as the changes since the last snapshot (net_schema_new(),
	net_history_*), over UDP on ENet (zpl-c/enet v2.7.3, MIT,
	licenses/enet). Works over IPv4 and IPv6, never blocks, and bad data
	from the network never raises a script error. What the engine adds: it
	serves every open connection once per frame, right after love_update(),
	so what a script sent leaves at once and a game that is busy loading is
	not taken for gone; and clove.exe links winmm. SKILLS.md "Networking",
	opt/examples/fh/net (two windows, two squares), tests/fh/test_net.fh.
	The Lua backend's src/net/net.c (blocking TCP) is left as it was.
* changed: the engine API has one spelling, love.area.name. The flat
	love_area_name that the binding tables register internally is no longer
	reachable from a script: src/fhapi/namespace.c takes it out of FH's
	function table once love.* is built, so love_graphics_draw(...) is now
	"unknown variable or function" when the script loads. Every script,
	test, example, package, document and editor file in the repository uses
	love.graphics.draw (or image:draw) instead; callbacks keep their names
	(fn love_load, love_update, love_draw, ...). Error messages from the
	bindings name the dotted function, and tests/check_api.py fails if a C
	string names a flat one. The Sublime, VS Code and vim support lists only
	love.* names; Sublime completes them one level at a time through a small
	plugin (tools/Sublime/CLove/clove_api.py), since "." ends a word there.
	tests/fh/xfail_api_flat_name.fh checks that a script using a flat name
	fails to load. tools/migrate_dotted_api.py rewrites a game, a package or
	a branch being merged (dry run by default; --apply to write). tests/bench_api times the three remaining call styles. A
	love.area.name call looks two names up in a map, about 20-25 ns more than
	a direct call on an M3; in a hot loop, copy the function to a local.
* fixed: a crash at exit, "pointer being freed was not allocated" in
	alcCloseDevice(), after the audio output changed under a running game:
	a monitor or headphones unplugged, a Mac waking up with another display.
	When the new device has more channels, mojoAL switched its mixing to them
	but kept the old frame size, so every mix wrote past the end of its
	buffer (four times its size from 2 to 8 channels) and the sound ran that
	much too fast. CLove now keeps mojoAL mixing in the format it started
	with, and SDL converts for the new device. mojoal.c is unchanged; see
	CLAUDE.md. tests/audio_device, run by tools/check.sh.
* changed: stb_vorbis, the Ogg Vorbis decoder, is v1.25 (November 2026); it was
	v1.04, from 2014. It is vendored unmodified now: CLove's copy had one
	local line, an alloca.h include that upstream has had since.
	- seek() on a stream lands on the sample asked for. It landed 1024
	  frames late past the first Ogg page (32 ms at 32 kHz, in every one of
	  the game's music files), and up to 48 ms early in short files; a debug
	  build could stop at an assertion instead.
	- the fixes for CVE-2019-13217 to -13223 (crashes on crafted files) and
	  the checks for bad files since; no undefined behaviour under UBSan.
	- the decoded audio differs by 1 LSB at most, over 82 dB below the
	  signal, and is just as long and as fast to decode.
	stb_vorbis_decode_filename() fails with any negative error code now, not
	-1, and a missing .ogg loaded as a static source would have been taken
	for one that was there. tests/fh/test_audio_stream_seek.fh,
	tests/fh/xfail_audio_missing_ogg.fh.
* fixed: a "stream" source could not be played again. stop() left the decoder
	where it was, so play() carried on seconds further into the file. A
	stream now goes back to the start when it is stopped or ends, and
	isPlaying() stays true until the end is heard (it went false up to three
	seconds early). resume() on a paused stream queued its buffers twice.
	tests/fh/test_audio_stream_replay.fh.
* fixed: love_audio_tell() on a stream. When looping it went back to 0 as the
	decoder reached the end, seconds before the speaker did, and within each
	buffer it ran at half speed. tests/fh/test_audio_stream_tell_loop.fh.
* fixed: a stream that ran dry (a long hitch, an app in the background) stayed
	silent for good; it now plays on. tests/fh/test_audio_stream_underrun.fh.
* fixed: streams lost a 32 ms block now and then, the first one half a second
	in: the decoder's buffer was grown without keeping what was in it.
* added: a limiter on the final mix, on by default. Sounds that add up to more
	than full scale are turned down instead of clipped; a mix that fits comes
	out unchanged. love_audio_setLimiterEnabled(), love_audio_isLimiterEnabled()
	and love_audio_getPeaks(), which measures the mix before and after it.
* documented: a centred mono source plays 3 dB down in each speaker, and stays
	that way: OpenAL Soft, which LOVE uses, has it at -4.5 dB. See SKILLS.md.
* changed: tests/run_tests.sh uses SDL's dummy audio driver unless
	SDL_AUDIO_DRIVER names another, so the suite makes no sound.
* added: love.nav, A* path search written for CLove in portable C99
	(src/nav/nav.c, FH bindings in src/fhapi/nav.c). It searches a 2D grid
	(4 neighbours, or diagonals that never cut past a blocked cell; a cost
	per cell; Manhattan or octile distance scaled by the cheapest cell) or a
	3D graph of points with directed links, so a ramp can be one way
	(Euclidean distance while every link costs at least its length, no
	heuristic once one costs less). A query is resumable: query:step(n)
	expands at most n nodes and returns "pending", "found", "unreachable",
	"invalidated" (the map changed under it; every real change moves the
	map's revision) or "cancelled". love.nav.update(budget) shares one
	budget between every pending query, round robin. Ties break on f, h and
	node id, so a search sliced into steps finds what a one-shot one does;
	search storage is reused between queries; a query keeps its map alive;
	bad arguments are script errors. docs/astar/README.md replaces the
	design note of #39 with what ships, including numbers.
	tests/nav/test_nav.c checks the core against a Dijkstra oracle under
	ASan and UBSan (a new CI job, gcc-14 and clang);
	tests/fh/test_nav_{grid,graph,gc,errors,bad_handles}.fh and three
	xfail_nav_* tests cover the FH side.
* added: the editor's Navigation tool (Inspector > Navigation). Block mode
	marks cells a walker may not enter (solid tiles block on their own,
	sensors do not); Route mode lays down, drags and removes a route's
	waypoints; the preview searches the A* path of every leg a frame's
	budget at a time and draws it. The level saves only what was authored
	(a "nav" field: diagonal, solid, blocked, routes), never a path, and
	opt/packages/scene reads it back (scene.nav_area(), nav_blocked_cells(),
	nav_route(), ...) so a game builds the grid the editor previewed.
	tests/fh/test_editor_nav.fh.
* added: love_window_getSafeArea() -> [x, y, w, h], the part of the window
	no system UI covers (a phone's notch / Dynamic Island and home
	indicator), as LOVE's love.window.getSafeArea. On desktop it is the whole
	window. It lands ahead of the iOS port, which fills in the phone case,
	so that games written for both can already call it.
	tests/fh/test_window_safearea.fh.
* changed: re-synced the vendored FH (src/3rdparty/FH) with upstream (FH
	PR #27), still a plain copy. io_read() no longer fails on a file with
	CRLF line endings read through a text-mode handle on Windows, so the
	Windows CI job runs test_editor_tiles and test_scene_package again
	instead of skipping them. On Windows, io_remove() can delete a directory
	and os_time() is precise to the microsecond (it moved once per ~15.6 ms
	scheduler tick, so os_difftime() of two close calls came out 0).
* fixed: CLove did not build with GCC on ARM Linux (a Raspberry Pi, an
	ARM server). mojoAL tags its NEON functions
	__attribute__((target("neon"))), which Clang accepts on ARM and GCC
	rejects. mojoal.c is now compiled with SDL_DISABLE_NEON when GCC targets
	ARM, so mojoAL mixes with the scalar code it keeps for CPUs without NEON;
	mojoal.c itself is unchanged. CI builds and runs the suite on Linux arm64
	with GCC 14.
* changed: CLove now needs macOS 10.15 or later (it was 10.13).
	Box2D's core.c allocates with aligned_alloc(), which macOS only has
	from 10.15, so on 10.13 and 10.14 the first Box2D allocation called a
	function the OS does not have. CMakeLists.txt builds with
	-mmacosx-version-min=10.15 and tools/make_app_bundle.sh writes 10.15 as
	LSMinimumSystemVersion.
* fixed: love_graphics_setFont() kept only a C pointer to the font, so a
	script that set a font without holding its own reference
	(setFont(newFont(...))) had it garbage-collected while it was still the
	current font, and the next print() read the freed font and crashed in
	prepareBatches. It showed first on the iOS port. The current font (TTF or
	bitmap) is now kept alive until another one is set. setFont(size) also
	leaked a FreeType face and its glyph textures on every call; the old
	built-in font is now freed first. tests/fh/test_font_current_retained.fh.
* changed: licence notices brought in line with the code that ships.
	src/math/randomgenerator.c and src/include/randomgenerator.h are a C
	port of LOVE's RandomGenerator but carried only CLove's MIT header; they
	now keep LOVE's zlib notice and say they are an altered version, as that
	licence requires, and licenses/LOVE has the text. licenses/SDL2 is now
	licenses/SDL3 with SDL3's licence (SDL3 is what is vendored), and
	licenses/ gained the libraries that were missing: box2d, Chipmunk2D,
	lua, slre, zlib and stb.
* changed: CMath (src/3rdparty/CMath) is MIT, as its source headers
	always said. The LICENSE file next to it held the GNU GPL v3 text, which
	contradicted the headers and would have put the whole engine under GPL v3;
	its author settled it as MIT. licenses/CMath has the text.
* fixed: CLove did not build with MinGW-w64. The Windows branch of
	CMakeLists.txt passed MSVC flags (/W1 /Ox /MD, /EHsc /GR ...) to gcc,
	which took them for file names; they now apply to MSVC only. mojoAL's
	AL/al.h declared every al*/alc* function dllimport, so the link looked
	for an OpenAL DLL; AL_LIBTYPE_STATIC is now defined on Windows.
	src/graphics/font.c included <tgmath.h>, whose ceil() macro broke
	MinGW's intrin.h; it only called floor() on floats, so <math.h> does.
	clove.exe now also links FreeType and the MinGW runtime statically:
	from the second CMake configure on, glew's BUILD_SHARED_LIBS=ON cache
	entry had made FreeType a shared library on every platform
	(libfreetype.dll, .so or .dylib next to clove). mingw-w64.toolchain.cmake
	cross-builds clove.exe from Linux, and CI does so on every push.
* changed: re-synced the vendored FH (src/3rdparty/FH) with upstream (FH
	PR #26), still a plain copy. FH builds with MinGW-w64 now: the
	Mersenne Twister header no longer redefines `inline` for every Windows
	compiler or leaks macros named N and M into the Windows headers, two
	`#elif FH_OS_WINDOWS` became `#elif defined(...)`, io_filetype()'s
	_stat() call compiles with GCC 14, and FH's Makefile links without
	-ldl for a MinGW target.
* fixed: printing with a TTF font crashed when a glyph seen for the first
	time needed a new 128x128 glyph page in the middle of the text. Batches
	were sized for the pages that existed before the print, and the glyph
	was then added to a batch past the end of the array: a segfault in
	graphics_Batch_add/m3x3_mulV2, or a corrupted heap that crashed later
	inside the GL driver. Big font sizes hit it within a few characters.
	print and printf now load every glyph of the text first. Switching
	between TTF fonts with different page counts also stopped recreating
	(and leaking) the text batches on every switch -- alternating two
	fonts for 3000 frames peaked at 527 MB, now 103 MB -- and a batch is no
	longer reallocated on every print. tests/fh/test_font_pages_mid_print.fh
	prints fresh glyphs at 120 and 160 px across alternating fonts.
* changed: re-synced the vendored FH (src/3rdparty/FH) with upstream (FH
	PR #25), still a plain copy. Two interpreter bugs are fixed. A division
	whose result went back into its own dividend (`speed = speed / stride`
	with an integer speed) returned a denormal instead of the quotient. A
	taken `elif` in a chain with no final `else` fell through into the next
	`elif`, evaluating its condition and possibly running a second body.
* fixed: streaming an Ogg Vorbis file (love_audio_newSource(path, "stream"))
	failed with "file does not exist" for a file that was there.
	stb_vorbis writes its error code only when opening fails, and
	audio_vorbis_loadStream() returned that variable uninitialised after a
	successful open, so the stream was rejected whenever the stack slot was
	not zero -- in a release build, every time. Both FH and Lua stream
	through it. tests/fh/test_audio_ogg_stream.fh streams a short Ogg.
* changed: re-synced the vendored FH (src/3rdparty/FH) with upstream (FH
	PR #22). Still unpatched, so it stays a plain copy -- see CLAUDE.md.
	The garbage collector now keeps collecting under sustained allocation.
	Before, after the first automatic collection that left anything alive,
	no automatic collection ran again, so a game creating temporary strings,
	arrays or maps every frame kept growing. In FH's own benchmarks
	allocation-heavy code runs about twice as fast and peaks at a few MB
	instead of hundreds. FH's standard library can now also be written
	with a dot -- math.sin, string.split, io.tar.open, os.time, json.parse --
	the same functions as math_sin and friends. json_parse rejects trailing
	data. FH's editor support (tools/) completes these names and shows
	their documentation on hover in VS Code, Cursor and Sublime Text.
* made the framework compile and run on Mac OSX M1 (not using OpenGL ES 2.0 but Metal!)
* cleaned the code
* added: config.fh, a file separated from main.fh which is used for
	configurations (FH only)
* added: love_math_isConvex (FH only)
* added: love_graphics_points, love_graphics_line and love_graphics_polygon (FH only)
* added: Render To Texture (canvas) system (FH only)
* added: love_filesystem_getInfo (FH only).
* added: New particle module.
* added: New UI module.
* added: love_window_setMaxSize.
* added: New scripting language, FH.
* added: Misc math utilities.
* added: love.tween, a small tweening module (src/tween/tween.c). A tween
	carries a number or an array of them and reports back in the shape it was
	given, so a point, a colour or a rectangle is one tween rather than four.
	31 Penner easings, chained steps with per-step delays and curves, looping
	with an optional yoyo, seek, pause, and love_tween_ease() for the curve on
	its own. LOVE has no love.tween; this is CLove's.
* added: love.joystick for FH. The module registered zero functions -- a game
	could receive the press and release callbacks but never ask what was
	connected, read an axis or poll a button. Twelve bindings now, mirroring
	the Lua ones: getCount, getName, isConnected, isGamepad, isDown (by name
	or by LOVE's number), getAxis, getGamepadAxis, getAxisCount,
	getButtonCount, getBallCount, getHatCount, getHat.
* fixed: love_geometry_polygon("fill") did not fill. It handed the raw vertex
	list to GL_TRIANGLE_STRIP, which is only ever right for a triangle or a
	strip-ordered quad -- a hexagon came out with a bite taken from it and a
	twelve-sided polygon came out hollow, a ring. It ear-clips the outline now,
	the way LOVE does.
* added: love_math_triangulate(points), and math_triangulate() in the engine
	beside math_isConvex(). The editor package had sixty lines of ear clipping
	in FH because there was nothing to call.
* added: love_graphics_printf(text, x, y, limit [, align, ...]) -- wrapped,
	aligned text. graphics_Font_printf() existed as a `//TODO make me` stub
	that drew nothing, and had no binding; it is implemented for both TTF and
	bitmap fonts now, with "left", "center" and "right" ("justify" behaves as
	left until per-space stretching exists).
* added: love_audio_getDuration(), love_audio_tell() and love_audio_seek().
	A source had no notion of position at all, which ruled out anything that
	has to line up with the music. This needed AL_SEC_OFFSET/SAMPLE_OFFSET/
	BYTE_OFFSET, which the vendored mojoAL left as FIXME in all four of its
	get/set paths -- see CLAUDE.md, the patch has to be re-applied if mojoAL
	is re-synced.
* added: love.system for FH -- getOS, getProcessorCount, getClipboardText,
	setClipboardText, getPowerInfo. src/system.c was compiled behind
	`#ifdef USE_LUA`, so the module existed on the Lua side and was simply not
	built for the default backend.
* added: love_canvas_getWidth/getHeight/getDimensions. A canvas had no
	accessors at all.
* added: love_image_save(imageData, path), writing a PNG.
	image_ImageData_save() has been in the engine since the module existed and
	nothing exposed it.
* added: love.asset -- loading an image off the main thread.
	love_asset_loadImage(path) queues a decode on a worker pool (one thread
	per core bar one, at most eight) and returns a job handle in microseconds;
	love_asset_status(job) reports "pending"/"ready"/"failed"/"unknown" and
	love_asset_take(job) does the GL upload -- the only part that has to be on
	the thread that owns the context -- and hands back an ordinary Image.
	love_asset_pending() counts what is still in flight. Eight 1536x1536 PNGs
	measured 62 ms in a single frame through love_graphics_newImage(); through
	love.asset the worst frame was 19 ms and nothing else changed.
	opt/examples/fh/async draws the frame-time graph of both. Vector art is
	deliberately refused: src/graphics/svg.c keeps one shared rasterizer, and
	an SVG is about a millisecond anyway.
* fixed: love_graphics_newImageData() read args[1] after checking only that it
	had been given *some* argument -- an out-of-bounds read on the argument
	array for every one-argument call.
* changed: re-synced the vendored FH to upstream main, which brings pcall()
	and drops the last of CLove's local patches to it -- src/3rdparty/FH is
	byte-identical to the FH repository again.
	pcall(f [, args...]) runs f and comes back either way, returning
	{ok: true, value: ...} or {ok: false, error, file, line, col, traceback}.
	It works on CLove's own bindings, so a missing texture or a malformed
	level file is now something a game can recover from instead of the thing
	that ends it. tests/fh/test_pcall.fh covers both.
	The same sync fixes a GC crash on ordinary counter-style closures, a
	use-after-free when a C function calls back into the script, and string
	concatenation with null -- which used to leave the whole expression
	holding a stale register, so `"failed: " + err` printed garbage and
	blamed a later line. See SKILLS.md and FH PRs #11 and #12.
* added: an error screen. A script error used to print a traceback to a
	terminal the player very likely does not have open and then the window
	vanished. It now draws the message, where it happened and the whole call
	stack, in the logo's colours (#E33C77 with a #FB78AC frame), with C to copy
	the lot and the wheel to scroll a long traceback. src/error/error_screen.c.
	config.fh can switch it off with `error_screen = false`, and
	CLOVE_NO_ERROR_SCREEN=1 does the same from the environment -- the test
	runner sets it, since an xfail test has nobody to press a key.
* fixed: opt/examples/fh/physics drew every box at the window's origin. It used
	love_graphics_translate() followed by love_graphics_rotate(), and rotate()
	is an absolute setter that rebuilds the current matrix -- so the translate
	was thrown away. This is the trap SKILLS.md documents under "Two transform
	gotchas"; the demo now passes the angle and origin to
	love_geometry_rectangle() instead.
* fixed: opt/examples/fh/editor's scene.json pointed two sprites at absolute
	paths on the machine it was last saved on, so it opened with errors in its
	console anywhere else. They point at art/crate.svg and art/coin.svg now.
* added: CLOVE_SCREENSHOT=<path> (with an optional CLOVE_SCREENSHOT_FRAME=<n>)
	grabs one frame of a running game and quits, and CLOVE_ERROR_SCREENSHOT
	does the same for the error screen. tools/make_screenshots.sh drives every
	example through them, which is where README.md's pictures come from -- so
	they can be remade after a change instead of going stale.
* changed: README.md now shows what the engine actually looks like: the editor,
	particles, physics, vector art, shaders, tweens, the UI, meshes, noise and
	the error screen, each linking to the example it came from.
* changed: every copyright header in CLove's own sources now runs to 2026.
* changed: upgraded the vendored SDL from 2.32.10 to SDL **3.4.16**, and with
	it mojoAL to upstream. The two had to move together: upstream mojoAL is
	SDL3-only, which is exactly why CLove's copy of it could not be refreshed
	before. src/3rdparty/SDL2 is gone; src/3rdparty/SDL3 is the release tarball
	minus its tests and examples.
* removed: CLove's local patch to mojoAL. It implemented AL_SEC_OFFSET /
	AL_SAMPLE_OFFSET / AL_BYTE_OFFSET, which upstream left as FIXME in all four
	get/set paths; upstream has implemented them since, so the vendored mojoAL
	is unmodified now. CLAUDE.md said "when the SDL3 port happens, delete this
	patch -- do not merge it", and that is what happened.
* fixed: three SDL3 behaviour changes that compile silently and behave
	backwards. SDL_Init() and SDL_InitSubSystem() return true on success where
	SDL2 returned 0, so `SDL_InitSubSystem(...) != 0` took the *failure* branch
	on success and left joysticks looking broken, and `SDL_Init(...) < 0` could
	never be true, so a failed video init went unnoticed. SDL_GetBasePath()
	now returns a string SDL owns rather than one the caller frees, and
	filesystem_setSource() free()s what filesystem_getSource() left there.
* changed: love_audio_seek() sets AL_SAMPLE_OFFSET rather than AL_SEC_OFFSET.
	Upstream mojoAL reads AL_SEC_OFFSET as ((int) value) * freq * framesize --
	it truncates the seconds before scaling, so every seek inside the first
	second landed on zero. Samples are whole numbers, so the sample offset has
	no such problem, and CLove knows the sample rate anyway. This is a
	workaround, not a patch to the vendored copy.
* known: build_web.sh is not ported to SDL3, and did not build before this
	either -- its hand-written source list had drifted far from the tree. It
	now says so at the top rather than carrying a one-line flag change that
	would look ported and would not be.
* added: tile maps in the editor package (opt/packages/editor/tiles.fh). A
	spritesheet could not be loaded at all before, so a map had to be built out
	of one entity per tile -- name, transform, body and fixture in the file for
	something whose whole content is "that tile, there". Inspector > Tilemap
	adds a sheet and says how big one tile of it is (margin and spacing
	included, for a packed one); the Tiles tool opens the sheet as a palette
	over the viewport, a click or a drag paints the cell under the cursor and
	Shift rubs it out. Layers, each drawn back to front, and any of them can be
	marked solid: Play then builds static bodies from it with each row of
	touching cells merged into one rectangle, so a floor is a handful of shapes
	rather than one per tile and nothing catches on the seam between two.
	A single tile can be marked solid too (Shift+click it on the sheet, or the
	checkbox under the sheet's settings), which collides wherever that tile is
	painted whatever layer it lands in -- the stone block in a layer of grass
	that is not solid. Such a tile also says what it collides *as*: friction,
	bounce, sensor, the collision filter, and a name, which is what a contact
	callback is handed for it (a merged run has no entity behind it, so without
	one a game learns only that it hit the map). Cells merge into a shape only
	when they collide alike, so a patch of ice keeps its own friction rather
	than taking the floor's. Show fixtures outlines the merged rectangles, so
	what will collide is visible before Play. "Brush -> selected sprite" gives
	the same tile to an entity, and "Brush -> new entity" makes a dynamic one
	wearing it: a cell can never be dynamic -- the solid ones become static
	shapes -- so anything meant to be pushed around is an entity that happens
	to wear a tile.
	The brush can be a block of tiles dragged out of the sheet rather than one,
	and there are three ways to lay it down: Brush stamps and drags a stroke,
	Rect fills the rectangle you drag out (tiling a block across it), and Fill
	replaces the run of identical tiles clicked on -- never spreading into
	empty space, which on an unbounded map has no edge to stop at. An erase
	switch turns any of them into its opposite, Shift still does it for one
	click, and layers can be renamed. The map is drawn through one sprite batch
	per (layer, sheet), rebuilt when the document settles rather than inside a
	stroke; opt/examples/fh/game does the same on its side.
* changed: the scene document is version 2. It carries "tilesets" and
	"tilemap"; a cell is [tileset id, column, row] -- where the tile is in the
	sheet rather than an index into it, so cropping the sheet or swapping it
	for one a tile wider does not silently repaint the level. Version 1 files
	load and are migrated on the way in.
* added: the read side of all of it in opt/packages/scene -- scene.tilesets(),
	tileset(), tilemap(), tile_size(), tile_layers(), tile_layer(),
	tile_cells(), tile_at(), tile_cell_at(), tile_rect(), tile_source(),
	tile_bounds(), tile_count(), tile_props(), tile_is_solid(), tile_physics(),
	tile_cell_is_solid() and solid_tile_rects(), which hands back the same
	merged runs the editor collides with -- each one carrying the friction,
	bounce, sensor flag, filter and name its cells were authored with. Plus scene.sprite_quad()
	for an entity whose artwork is one tile of a sheet.
* added: an entity's sprite may be a crop of its image -- "quad": [x, y, w, h]
	beside the path -- which is what lets one spritesheet dress a whole level.
	opt/examples/fh/game draws both, and its level1.json now ships with a
	painted ledge; opt/examples/fh/editor starts with one too.
* changed: re-synced the vendored FH (src/3rdparty/FH) with upstream. Still
	unpatched, so it stays a plain copy -- see CLAUDE.md. It brings sort(),
	setproto()/getproto() for prototype-style objects, string_rep(),
	string_starts_with(), string_ends_with(), os_clock() and os_monotonic(),
	and a math_random() that hands back integers where it used to hand back
	whole-numbered floats (and no longer returns 1.0 from math_random(), which
	made `math_random() * n` able to return n itself).
* changed: the FH examples were rewritten. Each one is `main.fh` -- the
	lifecycle and the input callbacks, and nothing else -- plus the modules it
	includes: joints is body/scene/rigs, game is assets/world/render/level,
	input is player/log/hud, and so on down to the small ones, which stayed
	single files with their draw split into named sections. State that used to
	sit in a module-level map (`S`, `I`, `F`, `W`, ...) that every function
	reached into is now held by the thing it belongs to -- a constructor
	returning a map of closures, the shape opt/packages/scene already used.
	opt/examples/fh/README.md documents the layout, the idiom, and the two FH
	rules that bite when you copy one (a global `let` needs a constant
	initializer; `%` is integer-only).
* fixed: the physics example took its input callbacks apart wrong --
	`love_mousepressed(x, y, button)` where CLove passes one array, and
	`key == "escape"` where a key event is `[name, code, isrepeat]`. Escape did
	not quit and a click raised an error inside the bounding-box query.
* changed: the examples and the two packages now use the FH syntax the re-sync
	brought with it, where it earns its place. String interpolation names the
	value and drops the concatenation (`let fps = love_timer_getFPS();` then
	`"${fps} fps"`) -- ${...} takes a *variable*, not an expression, and a
	string that is only "${x}" is the value itself, so a bool still needs the
	explicit "" +. Optional chaining collapses runs of contains_key guards into
	one lookup (`ts?.["tiles"]?.[key]` in tiles.fh and scene.fh). And the body
	wrappers in the physics and joints examples, the two places with many
	instances, put their methods on a shared prototype through setproto() and
	call them with `:` instead of allocating a closure per method per body.
	opt/examples/fh/README.md documents all of it, including the edges.
* added: Very powerful particle system.
* fixed: a sprite batch could not hold more than 16384 quads. The shared index
	buffer was uint16_t and a quad's first vertex is 4 * i, so from quad 16384
	on the index wrapped and every sprite past that drew some earlier sprite's
	geometry -- silently. The Lua benchmark asks for 150 000 sprites; it was
	drawing the first 16384, nine times over. The indices are 32-bit now.
* fixed: love_filesystem_read() wrote '\n' where the string terminator belongs,
	so the buffer was never terminated: every caller ran off the end of the
	allocation, and the text came back with a newline and whatever followed it
	in the heap.
* fixed: love_filesystem_setSource() passed its arguments to PHYSFS_mount() the
	wrong way round -- it mounted the *previous* source and used the new one as
	the mount point, an absolute host path -- so it never mounted what it was
	given, and could take PhysFS somewhere it aborts. It also kept the caller's
	string rather than a copy.
* fixed: love_filesystem_getSource() free()d the pointer it returned, which
	belongs either to the filesystem module or to SDL.
* fixed: love_filesystem_remove() called C's remove(), which addresses the real
	filesystem relative to the process's working directory -- a different place
	from where write() puts files -- and returned remove()'s 0-for-success
	straight back as a bool, so the answer was inverted as well. Same for
	rename(), which is now a copy and a delete inside the write directory.
* fixed: FH_GRAPHICS_CANVAS and FH_GRAPHICS_QUAD were both type id 7, so a
	canvas satisfied every "is this a quad?" check and vice versa --
	love_quad_getViewport(canvas) read four floats out of a graphics_Canvas.
* fixed: love_window_setMode() read args[0] and args[1] before looking at
	n_args, and love_window_getDisplayName() passed &args[0] to fh_optnumber(),
	which takes the array and an index.
* fixed: love_window_setTitle() kept the caller's string, which a script can
	collect the moment the call returns; love_window_getTitle() handed that
	pointer back.
* fixed: love_focus() was polled, not dispatched. It ran at the top of every
	frame and fired unconditionally, so a game got sixty identical calls a
	second. It now comes off the SDL window event, where LOVE dispatches
	love.focus -- which also means it cannot miss a transition that begins and
	ends inside one frame, and reports the change on the frame it happened
	rather than the next one.
* added: love_mousefocus(focused), the callback for the pointer entering or
	leaving the window. The engine already tracked the state
	(love_window_hasMouseFocus) but never told the game about it.
* fixed: the wav decoder rejected every valid wav file. It wrote a NUL over
	the last byte of the "RIFF" tag before comparing it to "RIFF", so the
	comparison could never succeed. Rewritten to walk the RIFF chunks, which
	also fixes files with a LIST/fact chunk before the samples (the old code
	assumed the data always began at byte 44), reads the bit depth from
	bitsPerSample rather than from the "fmt " chunk's size, no longer hands
	OpenAL a length larger than the buffer it read, and frees that buffer --
	it used to leak the whole decoded file per source.
* fixed: love_audio_isLooping() always disagreed with love_audio_setLooping().
	The setter took a const pointer, so it told OpenAL and never updated the
	field the getter reads back.
* fixed: love_graphics_newShader(vertexSource, fragmentSource) -- the form
	LOVE uses -- always failed. The test was inverted, so source that already
	was a vertex shader got passed to filesystem_read() as a filename.
* fixed: shaders can declare uniforms with LOVE's `extern` again; GLSL
	reserves the word, and nothing mapped it to `uniform`.
* fixed: love_shader_sendMatrice() accepted 2, 3 or 4 numbers for a mat2/mat3/
	mat4 (which are 4, 9 and 16), read past the end of the array and called
	the vector upload instead of the matrix one. The typed senders also read
	the float member of a value that could be carrying an integer, so passing
	`1` instead of `1.0` gave garbage.
* added: love_shader_send(shader, name, value), which dispatches on the value
	the way LOVE's Shader:send does. SKILLS.md had documented it for a while;
	it did not exist.
* fixed: love_graphics_setCanvas() with no arguments -- LOVE's way of going
	back to drawing on the screen -- was rejected by the arity check, even
	though the body already treated a non-canvas argument as "unset".
* fixed: love_mouse_isDown(), setVisible(), setX() and setY() read args[0]
	without checking n_args. love_mouse_isDown() also returned a permanent
	`false` for an unknown button name rather than an error (the engine used 0
	for both "not pressed" and "no such button"), and it now accepts LOVE's
	numbers 1..5 as well as CLove's "l"/"r"/"m"/"x1"/"x2".
* fixed: love_geometry_points() reinterpreted whatever it was handed as an
	array without checking that it was one.
* fixed: bitmap fonts drew as a solid black block. love_font_setFilter() built
	a graphics_Filter on the stack and set only minMode, magMode and
	maxAnisotropy, leaving mipmapMode and mipmapLodBias as whatever was on the
	stack; a garbage mipmapMode sent the texture down graphics_Texture_setFilter's
	mipmap branch. The image bindings had always read the current filter first.
* fixed: love_font_getWrap() broke lines in the middle of a word, wherever the
	pixel limit happened to fall, instead of at the last space. It also wrote
	each codepoint back as a single char, so anything outside ASCII came out
	mangled, and grew its buffer against the *input* length while writing up to
	two bytes a step -- with the caller's malloc(strlen(line)) one byte short of
	holding even an unwrapped copy. Both fonts share one implementation now
	(src/graphics/textwrap.c), and the bitmap version no longer writes the
	terminator through a null pointer on an empty string.
* fixed: the Lua backend did not compile. lua_mainactivity.c called SAFE_FREE,
	which does not exist (the macro is CLOVE_SAFE_FREE), so USE_LUA=ON failed
	to build. In the same function: luaL_dofile()'s return was compared against
	1, which it never is, so a game that loaded cleanly was run a second time;
	argv[2] was passed to atoi() without checking it was there; and the archive
	loop leaked every script buffer but the last, then freed that one through a
	pointer that had never been assigned when the count was zero.
* fixed: a build with both USE_FH and USE_LUA ran the Lua game to completion
	and then started the FH one as well, which reported "can't open 'main.fh'"
	and returned 1 -- so a dual-backend build always exited with an error,
	however well the game had run. main() now picks a backend from the entry
	script present (or the argument given).
* fixed: love.filesystem.setIdentity() could never succeed. After creating the
	directory under the save dir it passed the bare name to PHYSFS_setWriteDir()
	and PHYSFS_mount(), which want a real path, so every game that set an
	identity failed to boot. It also now rejects "." and paths with separators
	up front, instead of letting PhysFS answer "filename is illegal or insecure".
* fixed: the particle system leaked and could corrupt the heap.
	love_particleSystem_setBufferSize() malloc'd a new particle buffer without
	freeing the old one (200 systems resized twice leaked ~4.9 MB) and left the
	live list pointing into it, and the emission loop in update() had no
	capacity check at all, so a high emission rate with a small buffer walked
	the free pointer off the end of the allocation. Also: setTexture() never
	reached the batch that does the drawing, so it did nothing on screen; the
	spawn size was indexed with the cast on the wrong side of the
	multiplication; clone() leaked the destination's buffers and handed back a
	second script handle onto one system; setQuads() kept the caller's Quad
	pointers, so a system outlived the quads a script gave it; and an empty
	colour array made update() interpolate over SIZE_MAX.
* fixed: love_particleSystem_setSizes() was never registered, so scripts could
	not call it, and it read every size past the first from beyond the end of
	the array. love_particleSystem_setQuads()'s type check was inverted --
	it rejected exactly the arrays it should have accepted.
* added: love_particleSystem_setParticleLifetime() (it had no binding at all),
	love_particleSystem_getQuads(), and LOVE 11's emission areas --
	love_particleSystem_setEmissionArea() / getEmissionArea() with the
	"ellipse", "borderellipse" and "borderrectangle" distributions, an area
	rotation angle and directionRelativeToCenter.
* added: Lua can be enabled or disabled at compile time.
* added: Build system for web!
* added: More C flags for compilation.
* added: CLove can be compiled as shared or static library.
* added: 'set' function to batch.c. Allows for changing the structure of an entity which is part of the batch.
* added: love.system.setClipboardText(text).
* added: love_system_getClipboardText().
* added: love_system_getProcessorCount().
* added: physics. Box2D 3.1.1 is vendored under src/3rdparty/box2d and exposed
	through LOVE's love.physics API (FH only): worlds, bodies, shapes, fixtures,
	nine joint kinds, ray casts, AABB queries and begin/end collision callbacks.
	Coordinates are pixels, converted with love_physics_setMeter() (30 by
	default) exactly as in LOVE. See SKILLS.md for the API and the handful of
	places Box2D 3 forced a difference (no gear or pulley joints, callbacks are
	function names, user data is a number or a string).
* fixed: a window the user resizes now updates the 2D projection and the GL
	viewport. Only a script-driven resize did, so dragging a resizable window's
	edge left everything drawn into a corner of it at the old size.
* added: the love_resize(w, h) callback (FH only), the way LOVE's love.resize
	has it -- polling the window size cannot tell a program *that* it changed.
* the editor gained hover tips on every control (with a Tips box to turn them
	off, remembered in editor.json), hand-drawn collision meshes with draggable
	vertices, and named links between entities -- read back with scene.link(e,
	name), which hands over the entity rather than an id.
* added: love_ui_hovered(), love_ui_setWindowRect(name, x, y, w, h) and
	love_ui_bringToFront(name) (FH only). Between them a script can build a
	tooltip: ask whether the pointer is over the widget just built, then put a
	window at the cursor and keep it on top. The rect call also lifts the
	long-standing limit that a window could never be moved after microui first
	saw it.
* the editor gained multi-select (shift-click, a rubber band, and moving a
	group as one), z-order (Back / Down / Up / Front over the draw order, which
	is what the entity list already was), Box2D's collision filter as two rows
	of layer toggles, joints (distance and revolute, from a two-entity
	selection), and contact marks while Play runs that name the two entities
	that touched.
* the 2D editor became a package (opt/packages/editor) a game switches on and
	off, rather than a program of its own. editor_new/update/draw/toggle, plus
	editor_revision() -- a number that moves on every edit and on nothing else,
	so a host can tell its world is out of date without diffing the level -- and
	editor_document(), which Scene() from opt/packages/scene reads directly. The
	level being edited and the level being played are the same document in the
	same process: no file to save in between, no reload, no second window. See
	opt/examples/fh/game, which toggles it with F1.
	Its layout is now computed from the actual window rather than fixed at
	1280x760, so it fits whatever hosts it.
* added: love_ui_capturesKeyboard() (FH only) -- whether microui is taking
	keystrokes, which is what a program with bare-key shortcuts has to ask
	before acting on one.
* fixed: love_quit() returning true now aborts the quit, the way LOVE's
	love.quit does. Without it SDL_QUIT was not something a script could see,
	let alone refuse, so a tool had no way to ask "save first?" when the
	window's close button was pressed.
* the editor example grew per-entity properties: a free-form key/value map on
	each entity, authored in the inspector, typed on the way in (true/false to
	a bool, anything numeric to a number, the rest text) and read back with
	scene.props()/prop()/has_prop() from opt/packages/scene. Groups say what a
	thing is, properties say with what parameters -- which is what a game needs
	instead of scripts attached to entities. Play mode now also stamps the
	entity id into each body's and fixture's user data, so a collision callback
	can get back to the entity that caused it.
* the editor example (opt/examples/fh/editor) grew levels: every *.json beside
	the game is one, the Scene button in the toolbar switches between them and
	creates new ones, and switching with unsaved work asks first. editor.json
	holds the editor's own settings -- grid step, snapping, what the viewport
	draws, and which level to reopen -- rather than putting any of that in a
	level file. The toolbar was rebuilt on a shared column grid so its two rows
	line up.
* added: an optional decimals argument to love_ui_slider() and love_ui_number()
	(FH only), 0 to 6, so a field holding a whole number is not shown as
	"20.00". A digit count rather than a printf format, since a format string
	coming from a script is a footgun.
* added: love_filesystem_list(path), love_filesystem_getWorkingDirectory() and
	love_filesystem_getHomeDirectory() (FH only). These walk the real
	filesystem instead of PhysFS's mounted view, which is what a tool needs:
	love_filesystem_enumerate() can only ever see the game's own source and save
	directories. Used by the editor's image picker
	(opt/examples/fh/editor/browser.fh).
* fixed: love_filesystem_enumerate() took its element count from strlen() of
	the first filename and then indexed the list with it, reading well past the
	end; it also leaked the list PhysFS handed back (FH only).
* added: love_ui_mouse_over(), love_ui_popup_open(name) and
	love_ui_setWindowOpen(name, open) (FH only). Between them a game that draws
	its own viewport under the UI can tell whether a click belongs to microui,
	whether a menu is still on screen (love_ui_begin_popup() answers true on the
	frame the popup is dismissed, so it cannot say), and can re-open a window
	that microui's own close button latched shut.
* fixed: love_ui_rect, love_ui_text and every other widget, layout or draw call
	aborted the process on a microui assertion when called outside a window, a
	panel or a popup -- nothing else fills the stacks they read. They raise an
	ordinary script error now (FH only).
* fixed: check boxes all shared one widget id, because mu_checkbox() derives it
	from the address of the state it is handed and the wrapper always passed the
	same stack slot. Only the last one drawn responded to the mouse.
	love_ui_checkbox()'s id argument was accepted and ignored; it is now used,
	the same way love_ui_slider() and love_ui_number() use theirs (FH only).
* fixed: love_font_getHeight() with no argument reported an error instead of
	measuring with the default font, which love_font_getWidth(text) already did
	(FH only).
* fixed: FH could lose track of a C function once enough of them were
	registered. fh_add_c_func() stored a pointer into the c_funcs stack, which
	is one contiguous array that moves when it grows, so every earlier entry
	dangled after a reallocation; the map now holds an index. Registering the
	physics module was enough to push the table over the edge and make even
	error() "unknown".
* fixed: calling a script function from C while the VM was already running (an
	engine callback fired from inside a binding, e.g. a collision callback)
	scribbled over the running function's registers. fh_call_vm_function()
	placed the new frame at register 0 whenever the frame it nested inside was
	a C call, instead of above it.
* added: end-to-end FH test suite under tests/ with a runner; the process exit code now reflects script errors (FH only).
* added: optional callbacks (love_focus, love_quit) no longer raise an error every frame when left undefined (FH only).
* added: CLAUDE.md and SKILLS.md documentation.
* added: clip path support in vector art. The vendored nanosvg now implements
	<clipPath> (userSpaceOnUse and objectBoundingBox, intersection of nested
	<g clip-path>, forward references, clip-rule), which upstream nanosvg does
	not have. Without it any .svg produced by cairo - a PDF, EPS or AI file
	converted to SVG - rendered its gradient shapes as plain coloured
	rectangles, since cairo states such a shape as a rectangle plus a clip
	path. See CLAUDE.md before upgrading nanosvg.
* fixed: colours written as fractional percentages, e.g.
	rgb(76.861572%, 89.4104%, 41.175842%), no longer come out as flat grey in
	.svg files. That is how cairo writes every colour, so an affected drawing
	lost all of its colours at once. Fixed by updating the vendored nanosvg
	(the copy in tree dated from 2014).
* added: vector art (SVG) support. love_graphics_newImage("art.svg") loads and
	love_graphics_draw() draws it like any other image; the drawing is kept and
	re-rasterized as the image is scaled up, so it stays sharp instead of turning
	into magnified pixels. Files exported from Inkscape load as they are (text
	has to be converted to paths). New: love_image_isVector,
	love_image_getVectorScale, love_image_setVectorScale and an optional scale
	argument to love_graphics_newImage (FH only; Lua gets the loading and the
	automatic re-rasterization, without the new getters).

* fixed: love_keyboard_isDown("...") crashed the engine for any key name the
	engine doesn't know (a typo, or a key with no name in the table): the lookup
	walked the name table using the *keycode* count as its bound and strcmp'd
	hundreds of entries past its end. Unknown names now simply answer false.
* fixed: love_keyboard_setKeyRepeat() and love_keyboard_setTextInput() called
	with no argument read args[0] out of bounds while formatting their error
	message (FH only).
* fixed: the OpenGL attributes (4x multisampling, colour/depth/stencil sizes)
	were set *after* SDL_CreateWindow, so SDL threw them away - the window never
	actually got the requested pixel format. They are now set before the window is
	created, and if that pixel format can't be provided (software renderers,
	remote desktops, old drivers) CLove retries once without multisampling instead
	of failing to start; both errors now report SDL_GetError().
* fixed: the repository can be built from a fresh clone again. Unanchored or
	over-broad .gitignore rules kept vendored upstream sources out of git:
	src/3rdparty/glew/build/ (the "build/" rule, so glew's own CMake project was
	missing and cmake could not even configure) and src/3rdparty/SDL2/src/core/**
	(a bare "core" rule meant for core dumps - the Windows SDL_hid/SDL_immdevice
	files among them, which are globbed, so they went missing silently). microui
	was a git submodule with no .gitmodules entry, i.e. an empty directory after a
	clone. The rules are now anchored and narrowed, and everything under
	src/3rdparty/ is tracked as plain files.
* fixed: link error "multiple definition of 'clove_running'" with GCC >= 10 and
	any other -fno-common compiler; the two main-loop flags are now declared extern
	in utils.h and defined once in tools/utils.c.
* fixed: every love_* callback is optional again. Undefined ones (love_textinput
	above all, which SDL fires for every printable key, so pressing SPACE quit a
	game that only defined love_keypressed) used to raise
	"function '...' doesn't exist" and stop the engine; love_load, love_update,
	love_draw, love_config, the keyboard, mouse and joystick callbacks are now
	all skipped when the game doesn't define them (FH only).
* fixed: love_image_getWidth/getHeight on an image now report the size the image
	is drawn at, like love_image_getDimensions already did (they used to read the
	backing image data, which for vector art is a different size).
* fixed: graphics#setFullscreen.
* fixed: newImageFont is not broken anymore.
* fixed: ~15s freeze on macOS when closing the window (SDL 2.0.8 CoreAudio device close); resolved by updating SDL.
* fixed: double-free crash on exit when a SpriteBatch was created from an image (the batch freed the image's borrowed texture).
* fixed: love_quad_setViewport read the wrong arguments and corrupted the quad (FH only).
* fixed: love_image_setPixel/getPixel argument validation (out-of-bounds read with too few arguments) (FH only).
* fixed: love_window_setVsync ignored its argument (a pointer was passed instead of the boolean) (FH only).
* fixed: graphics getShader/getFont returned a wrapper over NULL instead of null when none was set (FH only).
* fixed: use-after-free when freeing audio sources (the OpenAL buffer was detached after the source was deleted).
* fixed: audio stream sources never actually stopped (a dead condition in the stop path).
* fixed: NULL dereference when a streamed Vorbis file fails to open, plus a leak on load failure.
* fixed: unchecked realloc of the playing-stream list.

* modify: Changed the structure of folders, enabling the usage of the framework as a library.
* modify: Removed OpenAL and replaced it with MojoAL.
* modify: updated the bundled SDL to 2.32.10 (from 2.0.8); macOS deployment target raised to 10.11.
* modify: updated the embedded FH interpreter (separate integer/float types, fused loop opcode, adaptive GC, faster small-object allocation).
* modify: modernized CMakeLists.txt (CONFIGURE_DEPENDS globs, fixed the never-built shared-library option, dl linked as a library).
* modify: at shutdown the script VM is freed before GL/audio teardown, so object destructors run against live contexts.

* removed: C++ support

version 0.7.1 22.07.2017:
========================

* internally: added Zlib
* modify: love.filesystem.read to support Physfs
* modify: love.filesystem.write to support Physfs
* modify: love.filesystem.append to support Physfs
* modify: love.filesystem.exists to support Physfs
* added: love.filesystem.setIdentity(name)
* added: conf.lua accepts t.window.identity
* added: love.filesystem.enumarate(path)
* added: love.filesystem.isDir(path)
* added: love.filesystem.mkDir(path)
* added: love.filesystem.getUsrDir()
* added: love.filesystem.unmount(path)
* added: love.filesystem.mount(path)
* added: love.system.getPowerInfo()
* added Physfs as default filesystem manager. You can still use the old one if you want
* some work on emscripten (web support)
* some work on module: love.physics. I won't finish it!
* added: love.filesystem.equals(String1, String2, length(optional))
which lets you see if two strings are equal till a certain length. By default
it takes the full length of the strings.
* added: possibility to hide and create window when you want using conf.lua
* fixed: imageData: getChannel, getPixel, now accepting: grey, grey_alpha, rgb, rgba
* added: newImageFont. BitmapFonts. You can draw fonts using images (see examples for more info)
* added: networking. TCP using IPv4 or UPv6 for UNIX (see examples)
* some work on: Android port
* added: Clove compiles with C++ for more future features
* added: *.clove.tar, see examples folder -> package.
* added: love.filesystem.require("file.lua"). Acts like require even in packaging mode

version 0.7.0 04.03.2017:
=======================

* added: native which lets you code your games in C or C++ !
* added: love.graphics.newMesh
* removed: physfs and zlib
* added: build script for unix systems
* fixed: functions which were supported due to physfs
* fixed: static linking for SDL. You got to use make install just to be sure clove can
* be run and use the folder produced for deploying.
* fixed?: fixed stream support with vorbis files
* fixed: rectangles and circles alpha when using love.graphics.setColor
* fixed: Windows support should be totally functional


version 0.6.3 29.01.2017:
========================

* added full joystick support. The API is different than Love's !
* added love.filesystem.getSaveDirectory(optional: game, optional: company)
* added batch system to fonts
* added font:getWidth
* added font:getHeight
* fixed: build system for windows
* fixed: font
* fixed: https://github.com/Murii/CLove/issues/26
* fixed: love.mouse.isDown()

version 0.6.2 12.01.2017:
========================

* added No game screen
* added love.window.getDesktopDimensions()
* added love.window.getDisplayName()
* added love.window.getDisplays()
* added love.window.hasFocus()
* added love.window.hasMouseFocus()
* added love.timer.sleep(seconds)
* added love.window.setIcon(imageData)
* added love.window.getIcon(),it does not behave like Love.Clove returns the name of the file
* added pixels = ImageData:getString()
* added love.filesystem.load(fileName) see: https://love2d.org/wiki
* internal: added more functions to image_ImageData
* fixed: build system for physfs on linux

