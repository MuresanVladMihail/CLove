# CLove and Orbit for FH

Install the [FH extension](../../../src/3rdparty/FH/tools/VSCode/extensions/gwl.fh-0.1.0)
and then use **Extensions → Install from VSIX** for [clove-0.1.0.vsix](clove-0.1.0.vsix).
Open an FH file and select the FH language mode. The injection adds highlighting
for calls such as `love.scene.draw`, `love.scene.draw`, `mesh:setPosition()` and `OrbitClock()`.
FH owns the language grammar, documentation and standard library completions.

Run `python3 -B tools/Sublime/CLove/update_api.py` from the repository root to
rebuild CLove's three editor integrations. The VSIX contains only metadata,
this guide, the license and the generated TextMate grammar.
