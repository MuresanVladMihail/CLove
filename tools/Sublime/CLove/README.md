# CLove for Sublime Text

Highlighting, completions and a build system for CLove games written in FH.

CLove games *are* FH scripts, so this package does not redefine the language: it
inherits the FH grammar (`extends: Packages/FH/FH.sublime-syntax`) and adds the
engine's `love.*` API on top. That means **the FH package is required** -- it
lives in the FH repository at `tools/Sublime/FH` and must be installed as
`Packages/FH`. Sublime Text 4 build 4075 or newer is needed for `extends`.

## Installing

Install the FH package first, then this one, into your Sublime `Packages`
directory (`Preferences > Browse Packages…`):

```sh
# Linux
cp -r ../../../../FH/tools/Sublime/FH ~/.config/sublime-text/Packages/FH
cp -r .                               ~/.config/sublime-text/Packages/CLove

# macOS
P="$HOME/Library/Application Support/Sublime Text/Packages"
cp -r ../../../../FH/tools/Sublime/FH "$P/FH"
cp -r .                               "$P/CLove"
```

Both packages claim the `.fh` extension, so tell Sublime which one you want for
a given project: open a game script and pick
`View > Syntax > Open all with current extension as… > CLove`. Plain FH scripts
that are not CLove games can stay on **FH**.

## What you get

- **`CLove.sublime-syntax`** -- everything the FH syntax highlights, plus all
  functions registered by `src/fhapi/*.c` and `src/scene3d/*.c` scoped `support.function.clove`,
  and the 14 lifecycle callbacks scoped `support.function.callback.clove`.
  A name that is not part of the API -- `love_udpate`, say -- is left as an
  ordinary call, which makes the classic "my callback never runs" typo visible.
  A callback *definition* (`fn love_draw(self)`) keeps FH's
  `entity.name.function` scope, so it still appears in the symbol list.
- **`CLove.sublime-completions`** -- all API functions, annotated with their
  module and source file; the 14 callbacks as ready-made skeletons with the
  right parameters; every `config.fh` key; and `clovegame`, which expands to a
  complete `main.fh`.
- **`CLove.sublime-build`** -- `Tools > Build` runs `clove` from the current
  file's directory, which is how the engine finds `main.fh`. Errors are
  clickable. Variants: run from the project root, run a packaged `.love`
  archive, and run the engine's own `tests/run_tests.sh`.
  If `clove` is not on your `PATH`, edit `shell_cmd`.
- **`CLove.sublime-settings`** -- 4-space soft tabs, no completions inside
  strings or comments, and the completion list opens after `.`.

Comment toggling, indentation rules and the symbol list come from the FH
package: their selectors target `source.fh`, and CLove's `source.fh.clove`
matches it. The FH package also brings FH's standard library in both
spellings. `math_sin` and `math.sin` are both highlighted, the completion list
after `math.`, `string.`, `io.`, `os.` or `json.` holds that namespace's
functions, and hovering over a built-in shows its documentation. Those come
from the FH package's `fh_builtins.py` and work in CLove files too. When you
update the FH package, copy the whole `tools/Sublime/FH` directory so that
plugin comes along.

## A note on the input callbacks

The engine hands the input callbacks a **single array**, not one argument per
value (see `fh_keyboard_keypressed()` and friends, which pack everything into
one `fh_new_array()` before calling). The completions use the real shapes:

```php
fn love_keypressed(key)      { }   # key = [name, keycode, isrepeat]
fn love_keyreleased(key)     { }   # key = [name, keycode]
fn love_mousepressed(m)      { }   # m   = [x, y, button]
fn love_mousereleased(m)     { }   # m   = [x, y, button]
fn love_joystickpressed(j)   { }   # j   = [id, button]
fn love_joystickreleased(j)  { }   # j   = [id, button]
fn love_textinput(text)      { }   # a string
fn love_wheelmoved(y)        { }   # a number
fn love_focus(focused)       { }   # a bool
```

The `love.joystick.*` query functions are offered like the rest of the API,
along with the two joystick callbacks.

## Completing love.*

Sublime treats `.` as a word separator, so a plain completion list cannot
offer `love.graphics.draw` (it would replace only the word being typed).
`clove_api.py` reads the `love.` path before the caret and offers the next
level instead: after `love.` the areas, after `love.graphics.` that area's
functions (and `batch.`), after `love.graphics.batch.` the batch functions.
Typing `.` opens the list (see `CLove.sublime-settings`). Its data,
`clove_api.json`, is generated. `test_clove_api.py` checks the plugin's logic
without Sublime.

## Keeping the API list in sync

The syntax's name lists, `clove_api.json` and the completions are generated
from the `c_funcs[]` tables in `src/fhapi/*.c`. After adding, renaming or
removing a binding, run:

```sh
python3 tools/Sublime/CLove/update_api.py
```

It rewrites the block between the `GENERATED` markers in
`CLove.sublime-syntax` and regenerates `CLove.sublime-completions`. The
callback signatures and `config.fh` keys are the hand-maintained part, at the
top of that script.

## Running the syntax tests

`syntax_test_clove.fh` holds 325 scope assertions in Sublime's syntax-test
format. With both packages installed, open it and choose
`Tools > Build With… > Syntax Tests`.


The generator also writes the VS Code injection and VSIX in
`tools/VSCode/clove` and Vim syntax in `tools/vim/after/syntax/fh.vim`.
FH's built-in catalogue and language packages stay upstream. Flat and dotted calls,
resource methods and Orbit constructors share a source list. Run
`python3 -B tests/check_api.py build/clove` with a 3D-enabled build to
compare each registered `love.*` function in the VM with the editor list.
