# Extension facilities: how other tools do it, and a standard model for squared

**Date:** 2026-12-17
**Status:** Research, for the plan. Nothing here is decided.
**Scope:** squared's standard extension facilities, sqIDE plugins (sqgame first), and what sqterm, sqgui and sqgame need.

Every claim about another tool cites a source (a URL, or a file in that tool's source at a named commit). Every claim about squared cites a file and line in the local clones of 2026-12-17. The full list of sources is at the end.

---

## Summary

1. **The tools people praise for extensibility read declarations first and run code last.** Eclipse loads every `plugin.xml` into a registry at start and runs no plug-in code until the user touches a contribution. VS Code reads `contributes` from `package.json` and activates an extension only on its activation event. Endless Sky and CDDA go further: their plugins are data only, and no plugin code ever runs. Data is also the cheapest form for squared's priority 1 (RAM): it is parsed once, merged into structures the app already has, and costs nothing per frame.

2. **"Merge by name, later wins" is the core of every data-plugin system, and its weak spot is order.** Endless Sky merges a plugin's definitions over the base game by name, with no control over the order plugins load in ("currently there is no way to control that"), and its declared dependencies are parsed but never enforced. CDDA orders mods by declared dependencies. Factorio orders by dependency depth, then name. squared should fix the order once, and make it visible and deterministic.

3. **squared already has the out-of-process layer, and it is the right default for code.** `sq.tool`'s `call` and `describe` are the same shape as LSP and DAP: a separate process, JSON in and out, capabilities asked for, a time and byte bound. A crashing plugin cannot take sqIDE down, and it costs no RAM while it is not running. VS Code and LSP both chose a process boundary for the same reasons.

4. **In-process native code is where the pain is.** Notepad++'s DLL plugins crashed the editor when 8.3 changed one header type, and fixes waited on authors who had left. Godot's GDExtension works forward across minor versions but not backward, and only for matching float precision. sqcart already forbids loadable native code in a cartridge. Keep that line.

5. **Embedded scripting is expensive to keep, not to add.** CDDA, the engine sqgame comes from, removed Lua: about 24,000 lines of C++ bindings served about 2,000 lines of Lua, and "the LUA bindings break constantly". squared's Lua should stay where it is today: a small, sandboxed API owned by one tool (sqedit recipes, sqmake builds), never a binding of the app's whole object model.

6. **squared already copies one Lua sandbox twice.** sqedit (`src/recipes.cppm:871-901`) and sqmake (`src/lua.cppm:417-431`) build the same environment by hand, and only sqedit caps memory and steps. That is the extension policy's "second concrete use": a shared sandboxed loader belongs in squared.

7. **Today's sqIDE plugin is a command runner, and sqgame needs screens.** A plugin can add `:Commands` whose answer is text in the status line (`sqide/sq_app/src/ide/native_code.cpp:3085-3117`). sqgame wants a tile map editor screen, game commands in the code and GUI editors, and a game screen on Run. None of these can be expressed today. The proposal below gives screens as a closed set of host-provided kinds, configured by data, rather than as plugin code that draws.

8. **Uninstalling is where data plugins break things.** Endless Sky saves that reference a removed plugin's planet crash the map. Factorio runs migrations and `on_configuration_changed` for exactly this case. squared's preferences already reset a plugin's settings on Remove. Anything else a plugin leaves behind (a map file that names its tileset, a pinned command) needs the same care.

9. **Nobody's permissions are real unless a process boundary or a sandbox enforces them.** Blender's manifest lists permissions, but its own manual says "Blender cannot prevent third-party add-ons from violating this rule." VS Code's extension host "has the same permissions as VS Code itself". Only Factorio's sandbox and out-of-process tools actually limit what a plugin can do. squared should not add a permissions field it cannot enforce.

10. **Discovery and install should stay offline and two-part, as squared has it now, but the two parts must not drift.** Today a plugin is a cartridge (what it is) plus a package on PATH (its program). That matches sqcart's rule that a cartridge carries no native code. It needs one check that the two versions agree, which nothing does yet.

---

## 1. Eclipse (OSGi, the extension registry, e4, p2)

### How it works

- **Bundles and manifests.** Each plug-in is an OSGi bundle with a `plugin.xml`. A host plug-in declares an *extension point* (a slot) with an XML schema (`.exsd`). Other plug-ins contribute *extensions* to it in their own `plugin.xml`. "An extension-point allows any number of extensions to be plugged into it" ([Eclipse plug-in architecture article](https://eclipse.org/articles/Article-Plug-in-architecture/plugin_architecture.html)).
- **The registry is data, read without loading code.** At start the runtime parses every manifest into the extension registry. The platform can show menus, actions and editors "without running its code" ([Eclipse FAQ: when does a plug-in get started?](https://wiki.eclipse.org/FAQ_When_does_a_plug-in_get_started%3F)). In Equinox the registry is cached on disk as tables, and an extension's extra data is read from the cache by offset only when asked for (`Extension.java:95`, `ExtensionPoint.java:72`, `TableReader.java:26`, in [eclipse-equinox/equinox at 0af9c4f](https://github.com/eclipse-equinox/equinox/tree/0af9c4fcd189a96c2b365147e19cce83f06cd448/bundles/org.eclipse.equinox.registry)).
- **Code runs only when the host asks for it.** `IConfigurationElement.createExecutableExtension(attr)` loads the class an attribute names, starting its bundle if needed, and hands it its configuration element (`ConfigurationElement.java:214-298`, same commit). The article describes this as a virtual proxy: "the real callback object to be instantiated only when some action is required of it."
- **Lazy activation is a rule for authors, not just a feature.** "Do an absolute minimum of work in your `Plugin.startup` method", and avoid referencing other plug-ins at start, which "can result in a sequence of cascading plug-in activations that ends up loading large amounts of unneeded code" ([Eclipse FAQ](https://wiki.eclipse.org/FAQ_When_does_a_plug-in_get_started%3F)). The stated reason: "memory should not be bloated with functions that the user may never need."
- **e4 application model.** Eclipse 4 describes the whole UI as a model. Plug-ins add to it with *fragments* (merged by `elementId`, naming a `parentElementId` and the container feature to add to) and *processors* (code that can add, move or delete model elements, before or after fragments) ([Contributing to the Model](https://wiki.eclipse.org/Eclipse4/RCP/Modeled_UI/Contributing_to_the_Model)).
- **p2** installs and updates bundles by solving version constraints across everything installed.

### What users and developers say

- **Praise:** the platform nature, customisability and plugin ecosystem are "some of these things" that make Eclipse worth championing ([Fabian Steeg, ide-dev, 2013-10-27](https://www.eclipse.org/lists/ide-dev/msg00242.html)). Declarative contributions plus lazy activation let a stable platform start "in 5 seconds something" (same thread).
- **Complaints, performance:** "There are performance issues that are not evident when only a few plugins are installed" (Konstantin Komissarchik, quoted in the [same thread](https://www.eclipse.org/lists/ide-dev/msg00242.html)). Users call it "too memory hungry" with "too much chrome" ([Eclipse Newsletter, 2016](https://www.eclipse.org/community/eclipse_newsletter/2016/february/article4.php)).
- **Complaints, discoverability:** "We have an overwhelming number of knobs and dials to customize the experience, but they're hard to discover" (same newsletter).
- **Complaints, dependency hell:** p2 refuses installs with "Cannot complete the install because of a conflicting dependency. Only one of the following can be installed at once", because one feature pins an exact version of a bundle another needs at a different version ([Eclipse forum, 2020](https://www.eclipse.org/forums/index.php/t/1105252/)).
- **e4 caveat:** a fragment that adds a handler "may not perform as expected if there is an existing global handler for that command", and a fragment that targets the application's `elementId` is "locked-in" to it ([Contributing to the Model](https://wiki.eclipse.org/Eclipse4/RCP/Modeled_UI/Contributing_to_the_Model)).

### What squared should take

- **Declarations read at start, code started on use.** sqIDE already does half of this: it asks each plugin `describe` on a worker thread at start. The declarations should instead come from the cartridge's manifest, so start-up spawns no process at all (see section 11).
- **Contribution points with a schema, few of them, each owned by one host.** Eclipse's `.exsd` is the idea; squared's version is a JSON shape documented in the host's developer page, checked when the cartridge is imported.
- **Merge by id, as e4 fragments do**, for sqgui layouts and sqIDE's drawers.

### What to avoid

- **Exact-version pins and a solver.** Use sqcart 3.0's ranges (`sq-cartridge-3.0.md` §8) and refuse clearly. Never pin one plugin to an exact build of another.
- **Code that runs at start.** No plugin gets a "startup" hook. Eclipse needed a FAQ to talk authors out of it.
- **Processors**: code that rewrites the host's model in arbitrary ways. That is the "patch anything" path, and it makes every host change a breaking one.
- **OSGi itself**: a module system inside the app. squared's modules are C++ modules compiled once; there is no class loader to manage and no reason to add one.

---

## 2. Endless Sky (data-file plugins)

### How it works (source at [endless-sky 5ce50d2](https://github.com/endless-sky/endless-sky/tree/5ce50d2f8aa9b900c47de947e6695195b267fa48/source), 2026-12-16)

- **A plugin is a folder** (or, since 0.10.13, a zip) with any of `data/`, `images/`, `shaders/`, `sounds/`. `PluginManager::IsPlugin` checks only that one of those exists (`PluginManager.cpp:185`). `plugin.txt` gives a name, about, version, authors, tags and dependencies (`PluginManager.cpp:55-150`; [CreatingPlugins wiki](https://github.com/endless-sky/endless-sky/wiki/CreatingPlugins)).
- **Sources in a fixed order.** `GameData::LoadSources` puts the base resources first, then global plugin folders, global zips, user folders, user zips (`GameData.cpp:925-947`). Directory listings are sorted (`Files.cpp:285-348`), so within each group the order is alphabetical. A disabled plugin is read but not added to the sources (`GameData.cpp:99-106`).
- **Merge by name.** Every `.txt` under each source's `data/` is loaded in that order (`UniverseObjects.cpp:39-65`). A top-level node like `ship "Falcon"` looks up the existing object by name and calls `Load` on it again, so a plugin that names an existing ship changes only the fields it gives (`UniverseObjects.cpp:574-581`). Lists are replaced whole, except shops, which add unless the plugin says `clear` ([wiki](https://github.com/endless-sky/endless-sky/wiki/CreatingPlugins)).
- **Explicit override and removal.** `overwrite` before a node resets the object to its defaults first (`UniverseObjects.cpp:425-430`). `disable mission|event|person NAME` removes base content (`UniverseObjects.cpp:750-767`).
- **No code.** Only `.txt` data files are read (`UniverseObjects.cpp:405-406`). The one exception is shaders, which may only replace the game's own and "must take the same arguments" ([wiki](https://github.com/endless-sky/endless-sky/wiki/CreatingPlugins)).
- **Dependencies are recorded, not enforced.** `requires`, `optional` and `conflicts` are parsed (`PluginManager.cpp:89-106`) and only displayed (`Plugin.cpp:131-148`). A plugin is refused only if the same name is in both `requires` and `conflicts` (`PluginManager.cpp:128`, `Plugin.cpp:33`). The wiki says so: "these dependencies are currently not enforced in any way."
- **Enabled state** is kept in `plugins.txt` in the config folder (`PluginManager.cpp:159-176`). A change applies on the next start.

### What players and plugin authors say

- **Order is unmanaged:** "which one is used will depend on what order the plugins are loaded in, and currently there is no way to control that" ([wiki](https://github.com/endless-sky/endless-sky/wiki/CreatingPlugins)). In [issue #6224](https://github.com/endless-sky/endless-sky/issues/6224) a maintainer warns that when several plugins modify the same thing, "the entity is likely in a bad state."
- **Compatibility between plugins is the most-asked feature:** overriding part of another plugin "will generate errors when that plugin isn't installed", and the proposals are conditional blocks (`?IF LOADED plugin`) and version conditions ([issue #9377](https://github.com/endless-sky/endless-sky/issues/9377)).
- **Uninstalling breaks saves:** missions from a removed plugin leave an empty destination, and opening the map crashes ([issue #1874](https://github.com/endless-sky/endless-sky/issues/1874)). The wiki warns that "saved games that depend on those items can end up 'broken.'" Other titles in the tracker: "Wormhole paths stay when uninstalling a plugin that adds them" (#5885), "Crash if pilot file references 'persons' from plugins that are no longer installed" (#1007), "Identify source of content - vanilla or plugin" (#9870), "List enabled plugins for each savefile" (#9103).
- **Praise is implicit and large:** the format is plain text, the base game is written in it, and anything the base game can define a plugin can redefine. Most of the issues above are asking for *more* control over the same model, not a different model.

### What squared should take

- **The model itself, for looks, layouts, tilesets, commands and settings sections**: a folder of definitions keyed by name, merged over the base in a fixed order, with a field-level patch by default and an explicit `overwrite` and `disable`.
- **Sorted, deterministic load order**, written down.
- **One error file**, where every unknown key or bad value is reported with its source and line, and nothing stops the app.

### What to avoid

- **Dependencies that are parsed and ignored.** sqcart 3.0's `requires` already says a consumer "MUST say which and why, and MUST NOT proceed as if it had" (`sqcart/docs/developer/specs/sq-cartridge-3.0.md:690-694`). Follow that.
- **No record of where a definition came from.** Each merged definition should keep its source cartridge id, so the app can say "this tileset is sqgame's" and so removal can find what it left.
- **Silent stale references after removal** (see section 11, "Removal").

---

## 3. VS Code

### How it works

- **Contribution points** in `package.json` (`contributes`: commands, menus, keybindings, languages, settings, views). "You define the contributions of your extension in the package.json", and VS Code builds its UI from them before running any extension code ([Extensibility principles](https://vscode-docs1.readthedocs.io/en/latest/extensionAPI/patterns-and-principles/); [Contribution Points](https://code.visualstudio.com/api/references/contribution-points)).
- **Activation events** decide when the code runs: "VS Code loads extensions as late as possible" ([principles](https://vscode-docs1.readthedocs.io/en/latest/extensionAPI/patterns-and-principles/); [Activation Events](https://code.visualstudio.com/api/references/activation-events)).
- **A separate extension host process.** "VS Code loads and runs extensions in a separate process", so "the user can open, type or save files at any time". There are local, web-worker and remote hosts ([Extension Host](https://code.visualstudio.com/api/advanced-topics/extension-host)).
- **The API is the only surface.** No DOM access, because "The structure can change and extensions that are tightly coupled to the UI would break" ([principles](https://vscode-docs1.readthedocs.io/en/latest/extensionAPI/patterns-and-principles/)).

### What users and developers say

- **Finding the bad extension is hard.** Users often have 50 or more extensions; disabling one at a time is linear, so VS Code built Extension Bisect, a binary search over enabled extensions ([VS Code blog, 2021-02-16](https://code.visualstudio.com/blogs/2021/02/16/extension-bisect)).
- **Isolation is from crashes, not from harm.** The extension host "has the same permissions as VS Code itself": files, network, processes ([Extension runtime security](https://code.visualstudio.com/docs/configure/extensions/extension-runtime-security)). The protection is a publisher-trust prompt and a Marketplace malware scan. Researchers have studied malicious and vulnerable extensions at scale ([arXiv 2411.07479](https://arxiv.org/html/2411.07479v1)).

### What squared should take

- **Contribution points as data, and the process boundary as the default for code.** squared already has both halves (cartridge `consumers` sections, and `sq.tool`).
- **An API that exposes stable concepts, never widgets.** A plugin names a command, a screen kind or a layout; it never gets a pointer to a `gui::Widget`.
- **A way to find the culprit.** For squared, a per-plugin enable switch and a "start with no plugins" option are enough at this size.

### What to avoid

- **One long-lived host process that holds every extension.** On a phone that is a permanent RAM cost, and it puts all plugins in one failure domain again. squared's model spawns a tool per call and lets it exit.
- **Activation on `*`** (any start-up activation). squared should have no such event at all.

---

## 4. Neovim

### How it works (docs at [neovim 206a801](https://github.com/neovim/neovim/tree/206a80149ec9425bbc9c9d073082bceee317047b/runtime/doc))

- **runtimepath** is a list of folders searched for `plugin/`, `ftplugin/`, `lua/` and the rest. `plugin/` scripts run at start; `lua/` modules load on `require()`. Packages in `pack/*/start/` load at start; those in `pack/*/opt/` load on `:packadd` (`pack.txt`; [whynothugo, 2026-01-08](https://whynothugo.nl/journal/2026/01/08/you-dont-need-a-neovim-plugin-manager/)).
- **Plugins lazy-load themselves.** "Keep `plugin/<name>.lua` small, avoid eagerly calling `require()` on modules until a command or mapping is actually used." And: "There is no performance benefit for users to define lazy-loading entrypoints in their configuration instead of plugins defining it" (`lua-plugin.txt:162-210`).
- **Health and versions.** A plugin provides a `:checkhealth` file to validate its configuration and dependencies (`lua-plugin.txt:307-313`), and is advised to use SemVer tags (`lua-plugin.txt:328-330`).
- **`vim.pack`**, the built-in manager, keeps a JSON lockfile (`nvim-pack-lock.json`) of each plugin's revision, so a configuration can be restored exactly (`pack.txt:225-346`).

### What users and developers say

- Plugin managers became "orchestration frameworks", and "Most of that functionality compensates for plugin design" rather than editor limits ([whynothugo](https://whynothugo.nl/journal/2026/01/08/you-dont-need-a-neovim-plugin-manager/)). Neovim's own guidance moved the lazy-loading job from users to plugin authors (`lua-plugin.txt:155-172`).

### What squared should take

- **Neovim is already squared's code-editing engine**, and nvim-sqide is already a Neovim plugin (`sqide/docs/design.md:307-310`). Plugins that change how text is edited should stay Neovim plugins: that ecosystem exists and works. squared should not build a second one.
- **Lazy by construction.** The host reads a small declaration; the rest is loaded by the command that needs it.
- **A health check per plugin**: a `health` command in the tool protocol (see section 11).
- **A lockfile** of what is installed, in JSON, which squared's preferences cartridge can carry.

### What to avoid

- **A plugin manager as a separate product.** Install, remove and update belong to Packages and Settings, which squared already has.

---

## 5. Godot (EditorPlugin, addons/, GDExtension)

### How it works

- **Editor plugins live inside the project**, each in `addons/<name>/` with a `plugin.cfg` (INI: name, description, author, version, script). The script is an `@tool` `EditorPlugin` that sets things up in `_enter_tree()` and must undo them in `_exit_tree()`; it is enabled in Project Settings ([Making plugins](https://docs.godotengine.org/es/4.3/_sources/tutorials/plugins/editor/making_plugins.rst.txt)).
- **Main screen plugins** add a whole editor screen beside 2D, 3D and Script: `_has_main_screen()` returns true, the plugin adds its panel to `EditorInterface.get_editor_main_screen()`, and `_make_visible()` shows or hides it (`tutorials/plugins/editor/making_main_screen_plugins.rst:43-186` at [godot-docs a272665](https://github.com/godotengine/godot-docs/tree/a272665d44635ec24da0d73835198b3273c58053)). This is the exact shape sqgame's tile map editor wants.
- **GDExtension** loads native shared libraries at run time through a C interface, an `extension_api.json` and a `.gdextension` file ([What is GDExtension?](https://docs.godotengine.org/it/4.5/_sources/tutorials/scripting/gdextension/what_is_gdextension.rst.txt)). The file can set `compatibility_minimum` and `compatibility_maximum` (`engine_details/engine_api/gdextension/gdextension_file.rst:24-28`).

### What users and developers say

- **Compatibility is one-way and narrow:** an extension for 4.2 works in 4.3, not the reverse; 4.0 extensions do not work in 4.1 and later; and the extension must match the engine's float precision (`tutorials/scripting/cpp/about_godot_cpp.rst:65-84`).
- **No dependencies between add-ons.** The Asset Library "doesn't support package dependencies", so authors document them in a README or check for an Autoload at run time ([Godot forum](https://forum.godotengine.org/t/dependencies-in-public-addons/136715)). A dependency-manager proposal ended without a design; a core contributor argued that "A flat list is what we should have in the end" ([godot-proposals #607](https://github.com/godotengine/godot-proposals/issues/607)), and another noted any solution must work on the Android and web editors.

### What squared should take

- **"A plugin ships inside the workspace"** as one of two install places. A game workspace that uses sqgame should be able to carry what the editor needs to edit it, as `addons/` does, so the project opens the same on any phone.
- **The main-screen idea**, but with the host drawing the screen (section 11, layer 1).
- **Enter and exit symmetry**: everything a plugin contributes must be removable by the host without the plugin's help. With data contributions this is automatic.

### What to avoid

- **Native libraries loaded into the editor.** Same reasons as Notepad++ (section 7), plus Android: one build per ABI.
- **Nested or duplicated dependency folders.** Keep one flat set of installed cartridges.

---

## 6. CDDA JSON mods (the engine sqgame comes from)

### How it works

- **A mod is a folder** with a `modinfo.json` (id, name, optional dependencies, `core`, `obsolete`, category, `path`) in `data/mods/` or a user `mods/` folder; every JSON file under it is read ([Modding guide](https://docs.cataclysmdda.org/MODDING.html)).
- **Order by dependency:** listing a mod in `dependencies` loads it first; core mods load before anything else (same page).
- **Override by id:** "To change the values in a mod you just define an identical object to the dda one with the value changed" (same page).
- **Inheritance inside the data:** `copy-from` a same-type parent, `abstract` templates that never appear in game, `extend` and `delete` for lists such as flags, `relative` offsets and `proportional` factors for numbers ([JSON inheritance](https://docs.cataclysmdda.org/JSON/JSON_INHERITANCE.html)).

### What developers say

- **CDDA removed Lua.** In 2018 the lead developer counted about 24,000 lines of C++ bindings supporting about 2,000 lines of Lua, said "This ratio just. does. not. make. sense.", and that "the LUA bindings break constantly". The stated goal was "to allow designers to write declarative content that is loaded by the game." A modder argued the opposite, that mods need more scripting; it was not resolved in the thread ([The State of Lua in DDA](https://discourse.cataclysmdda.org/t/the-state-of-lua-in-dda/15291)).
- **Fragility:** with a JSON error "you won't be able to load that game until the issue is fixed", and a single syntax error can hang start-up ([Modding guide](https://docs.cataclysmdda.org/MODDING.html)).
- **Features land as mods first** (Magiclysm, Mind Over Matter), and the base game grows data-driven hooks such as Effect on Condition to serve them ([Frequently made suggestions](https://docs.cataclysmdda.org/FREQUENTLY_MADE_SUGGESTIONS.html)).

### What squared should take

- **For sqgame, keep CDDA's model**: game content is JSON, mods are folders of JSON merged by id with `copy-from`, `extend`, `delete`, `relative`, `proportional`. That is the game's own extension system and it should stay the game's (a `consumers.sqgame` section), not be generalised into squared.
- **`copy-from` and `abstract`** are worth taking into squared's own data contributions later, but only once a second use needs them.
- **The lesson on bindings applies to sqIDE plugins too:** do not expose sqIDE's object model to Lua. Expose a handful of verbs.

### What to avoid

- **Failing the whole load on one bad file.** squared should drop the bad contribution, report it, and keep going.

---

## 7. Notepad++ (native DLL plugins)

### How it works

- **A plugin is a DLL** in `plugins\<name>\<name>.dll`, loaded into the editor's process ([Notepad++ manual: plugins](https://www.npp-user-manual.org/docs/plugins)).
- **Plugins Admin** installs from `nppPluginList`, a JSON list per architecture (x86, x64, ARM64) built into a signed DLL; each entry's id is the SHA-256 of the plugin's zip. Entries may declare `npp-compatible-versions`; incompatible installed plugins show in an Incompatible tab ([manual](https://www.npp-user-manual.org/docs/plugins); [nppPluginList](https://github.com/notepad-plus-plus/nppPluginList)).

### What users and developers say

- **One header change crashed plugins.** For 8.3 x64 (files over 2 GB), plugin authors had to replace `Sci_Position.h` (`long` to `intptr_t`) and recompile; .NET plugins with `int` ranges "will surely overflow" ([community thread, 2022](https://community.notepad-plus-plus.org/topic/22471/prevent-plugin-from-crash-on-v8-3-and-later-version-recompile-x64-plugins-with-new-header/4)). A user's editor crashed on opening any file until they found the plugin (NppTaskList) and sent its author a fix themselves; fixes depend on authors, "some of whom are no longer actively maintaining" ([thread](https://community.notepad-plus-plus.org/topic/22502/crash-upon-opening-any-file-after-a-manual-upgrade-from-7-8-9-0)).

### What squared should take

- **A content hash as the identity of a download**, and a signed index. sqcart 3.0 already has digests and Ed25519 signatures (`sq-cartridge-3.0.md` §9).

### What to avoid

- **A C ABI into the host's process.** squared's priority 1 and 2 would make in-process code tempting (no spawn, no copy). The cost is that every struct layout becomes a public contract and every plugin crash is an app crash. sqcart 2.0 §8 already forbids loadable native code in a cartridge (`sqcart/docs/developer/specs/sq-cartridge-2.0.md:714-728`); keep it.

---

## 8. Blender add-ons and extensions

### How it works

- Since 4.2 an extension has a `blender_manifest.toml`: id, SemVer version, `blender_version_min` and optional max, platforms, bundled Python wheels, and optional `permissions` (files, network, clipboard, camera, microphone), each with a one-line reason ([How to create extensions](https://docs.blender.org/manual/en/4.2/advanced/extensions/getting_started.html)).
- An add-on's preferences are keyed by its package name ([Add-ons](https://docs.blender.org/manual/nb/dev/advanced/extensions/addons.html)).

### What users and developers say

- **Permissions are a label.** On the online-access setting: "Blender cannot prevent third-party add-ons from violating this rule" ([Add-ons](https://docs.blender.org/manual/nb/dev/advanced/extensions/addons.html)).
- **API churn:** add-on authors say Blender's Python API "CONSTANTLY receives breaking changes", and the 4.2 relative-imports rule "breaks MANY add-ons again" ([devtalk: Extensions Platform](https://devtalk.blender.org/t/extensions-platform/34663?page=4)).

### What squared should take

- **Settings keyed by the plugin's id**: squared already does this with `plugin.<id>.` (section 10).
- **A min and max host version in the manifest**, checked on import.

### What to avoid

- **A permissions field nobody enforces.** If squared ever lists permissions, it must be because a tool's process is actually limited.

---

## 9. Factorio mods

### How it works

- **Three stages, each a fresh Lua state.** Settings stage (`settings.lua`, then `-updates`, then `-final-fixes`), prototype stage (`data.lua`, `data-updates.lua`, `data-final-fixes.lua`), then the runtime stage (`control.lua`). The `data` table is gone at runtime ([Data lifecycle](https://lua-api.factorio.com/latest/auxiliary/data-lifecycle.html)).
- **Order:** by dependency-chain depth, then by natural sort of the mod's name (same page).
- **A deterministic sandbox:** no `io`, `os`, `loadfile`, `dofile` or `coroutine`; `require` cannot leave the mod's folder; `pairs` iterates in insertion order; `math.random` is seeded from the map; `load` refuses bytecode; the maths functions are reimplemented "to ensure determinism across platforms" ([Libraries and functions](https://lua-api.factorio.com/latest/auxiliary/libraries.html)).
- **Change handling:** a save records the migrations applied to it; when a mod is added, removed or changes version, `on_configuration_changed()` runs for every mod ([Data lifecycle](https://lua-api.factorio.com/latest/auxiliary/data-lifecycle.html)).

### What squared should take

- **The data stage as a one-shot Lua run that produces data, then exits.** This is exactly what squared's "people write Lua" rule already is (`squared/.../docs/developer/sdk-tools.md:27-40`): a settings or build file run in a sandbox, its result kept as data. A plugin's Lua should produce declarations, and the Lua state should be thrown away.
- **Insertion-ordered tables and no bytecode**, wherever a result must be reproducible. sqmake already loads text only (`sqmake/src/lua.cppm:439`, `luaL_loadbufferx(..., "t")`).
- **A "configuration changed" pass** after a plugin is added, removed or updated.

### What to avoid

- **A long-lived runtime Lua stage inside the app.** Factorio needs it because mods are game logic; sqIDE's plugins are not, and a resident Lua state per plugin is RAM spent for nothing.

---

## 10. Language Server and Debug Adapter Protocols

### How it works

- **LSP:** "A language server runs as a separate process" and talks JSON-RPC; tool and server "announce their supported features using capabilities", so one server serves many editors ([LSP overview](https://microsoft.github.io/language-server-protocol/overviews/lsp/overview/)).
- **DAP:** an "intermediary component takes over the role of adapting an existing debugger"; the tool starts it "as a standalone process" on stdin and stdout, and capabilities are exchanged at `initialize`; messages are a `Content-Length` header and JSON ([DAP overview](https://microsoft.github.io/debug-adapter-protocol/overview)).

### What developers say

- matklad, who wrote rust-analyzer: framing LSP in terms of what the editor shows was "genius", and it made basic IDE support expected everywhere. What he would change: notifications that lose ordering, requests where a subscription (state sync) was needed, HTTP-style framing ("accidental complexity"; newline-delimited JSON would do), UTF-16 columns, and dynamic registration, which adds a "significant chunk of conceptual LSP complexity" ([LSP could have been better, 2023-10-12](https://matklad.github.io/2023/10/12/lsp-could-have-been-better.html)).

### What squared should take

- **sq.tool's protocol is already the good half of LSP:** one JSON request, one response, a version (`"sq": 1`), stdout carries the response only, a `describe` for capabilities (`sdk-tools.md:42-98`). It avoids the framing and the UTF-16 problems by design.
- **Keep it presentation-level for plugins too.** A plugin answers in terms of things sqIDE shows (a list, a message, a set of edits, a file to open), not in terms of sqgame's internal model.

### What to avoid

- **A persistent session protocol** until something needs it. clangd and lldb-dap are persistent because they must be; a sqIDE plugin command is not. If a plugin ever needs a session (a live game preview), use DAP's shape: a process for the session, killed when the screen closes.
- **Dynamic registration.** What a plugin offers is fixed per version and read once.

---

## 11. squared's extension facilities today

What exists on 2026-12-17, with references.

### The policy

- **"Do not add a virtual, a plugin point, a registry, a template parameter, or a callback hook until a second concrete use exists"** (`squared/packages/package.squared-core/tree/squared/docs/developer/extension-policy.md:5-6`).
- **Vendored source is the escape hatch:** the user owns the source and edits it (`extension-policy.md:22-28`). Files a user may edit must be marked `shared` in the package manifest so updates report a conflict (`extension-policy.md:91-94`).
- **The test** allows an extension point when a second implementation exists, at a platform boundary, or when behaviour must vary per instance at run time; for a closed set, prefer a tagged union to virtual dispatch (`extension-policy.md:36-47`, `120-122`).

### One language per author

- People write Lua 5.4, sandboxed; settings files take values only; tools write JSON (`sdk-tools.md:10-40`).
- Tools call tools: `TOOL call < request.json`, `TOOL describe`, `{"sq": 1, ...}`, dependencies one way (`sdk-tools.md:42-98`).
- A cartridge's `consumers.<tool>` member is read only by that tool (`sdk-tools.md:100-116`).

### sq.tool (the client)

- `call(ToolCall)` spawns the program (`posix_spawn`, stderr to `/dev/null`, `tool/src/call.cpp:207-222`), writes the request while reading the response, and stops it past `most_bytes` (64 MiB) or `most_time` (two minutes) (`tool/call.cppm:68-79`, `104`).
- `describe_tool` uses the same door with 1 MiB and ten seconds, and accepts only protocol 1 (`tool/call.cppm:107-114`; `docs/programmer/tool.md:40-55`).

### Plugin cartridges and plugin settings (sq.settings, built 2026-12-16)

- A plugin is a cartridge of kind `plugin` whose `consumers.squared.plugin` names a `program` (a name on PATH, never a path) and optionally the `apps` it is for (`settings/settings.cppm:403-421`; `squared/docs/design/preferences.md:84-105`):

  ```json
  {"kind": "plugin", "id": "plugin.sqgame", "title": "sqgame",
   "consumers": {"squared": {"plugin": {"program": "sqgame", "apps": ["dev.squared.sqide"]}}}}
  ```

- `Settings::import_plugin` keeps it through `Preferences::keep_cartridge(path, "plugin", "plugins")` into `tree/plugins/<id>/`, refusing one that names no program or is for another app (`settings/src/settings.cpp:503-525`; `preferences/preferences.cppm:120-132`).
- `Settings::plugin(id)` re-reads the kept manifest on each call to check it is whole and for this app (`settings.cpp:451-490`). `plugins()` lists them (`settings.cpp:492-501`). `forget_plugin` removes the cartridge and resets its settings (`settings.cpp:527-540`).
- A plugin's settings are the keys under `plugin.<id>.`; `SettingSection::owns` is the one rule, and a plugin's section gets its own Reset (`settings.cppm:183-211`; `preferences.md:75-82`). A `settings.json` section may name its `plugin` (`settings/src/settings_file.cpp:82-86`).
- **Looks are already a data extension:** a look cartridge's tokens are read over the dark look's (`settings.cpp:395-418`, `420-440`).

### sqIDE's plugins

- `PluginCatalog` asks every imported plugin `describe` on a detached thread at start and after each import or Remove (`sqide/sq_app/src/ide/plugins.cpp:86-129`; wired up at `sq_app/src/main.cpp:94-98`).
- Each command becomes an Ex command, tool name plus command name capitalised (`map.open` of sqgame is `:SqgameMapOpen`, `plugins.cpp:158-178`). Names that collide are dropped with a failure line (`plugins.cpp:113-118`); one that collides with sqIDE's own is skipped (`native_code.cpp:3053-3055`).
- The Commands sheet shows each plugin's commands under its title (`commands.cpp:781-784`); the quick reference is built from `describe` (`plugins.cpp:220-235`, `commands.cpp:312-314`).
- Arguments are typed words on the command line, checked against `describe` (`plugins.cpp:180-207`). The run is one at a time, on a `jthread`, and the answer is text in the status line, or the result as pretty JSON (`native_code.cpp:3085-3117`; `plugins.cpp:209-218`).

### Other extension mechanisms already in the tree

- **sqedit recipes:** Lua refactors from sqedit, `~/.config/sqide/refactors.lua` and the workspace's `refactors.lua`; "a later one's recipe of the same name wins" (`sqedit/README.md:69-72`). Sandbox and budgets at `sqedit/src/recipes.cppm:871-913` (64 MiB of Lua heap, 100 million VM steps).
- **sqmake `build.lua`:** the same sandbox list, built separately, with no memory or step cap (`sqmake/src/lua.cppm:417-431`).
- **nvim-sqide and `actions.lua`:** one Lua definition for drawer buttons, `:Sq` commands and macros, sqIDE's default plus the user's file (`sqide/docs/design.md:117-120`, `307-310`).
- **Kits and packages** contribute files to a workspace; squared-pg already answered linting "without a plugin system, because a lint setup is files and files are what kits contribute" (`squared-pg/docs/todo.md:109-111`, `131-132`).
- **sqcart 3.0** gives every cartridge `requires` with fixed range rules (`sq-cartridge-3.0.md:653-696`), record entries for structured data (`:510-548`), Ed25519 signatures with trust left to consumers (`:776-827`), and the rule that a runtime loads code only from a cartridge it verified, never falling back to an exploded folder (`:975-987`).

### Gaps, for sqgame and for the plan

1. **No screens.** A plugin cannot add a screen, a drawer entry, a GUI-editor tool, or a Run action. sqgame needs all four.
2. **No context.** `run_plugin` sends only the typed arguments (`native_code.cpp:3107-3108`). The plugin is not told the workspace, the open file, the cursor or the selection, or its own settings.
3. **Answers are text only.** There is no way to answer "open this file", "apply these edits" (sqedit's plan shape exists and could be reused), "show this list" or "run this".
4. **Start-up spawns one process per plugin**, every launch, to learn what it offers.
5. **Cartridge and program can drift.** Nothing checks that the program on PATH is the version the cartridge was made for, and `describe`'s `version` is not compared with the manifest's.
6. **`requires` is not read** by `import_plugin`.
7. **Plugin settings sections** can be written in a `settings.json`, but nothing reads one from a plugin cartridge.
8. **Only one plugin may run at a time**, and the user cannot cancel a running one (it is stopped only by the two-minute bound).
9. **The Lua sandbox is duplicated** in sqedit and sqmake, with different budgets.

---

## 12. A standard extension model for squared (proposal)

This fits the extension policy: every layer below already has at least two concrete uses in the tree, or is named as the place to edit. Nothing here is a hook "for later".

### The four layers, cheapest first

**Layer 1. Declarations, merged by name (data).** Like Endless Sky and CDDA.

- What: looks, layouts (sqgui JSON), tilesets, commands (names, summaries, arguments, which tool runs them), drawer entries and pins, settings sections, file-type associations, and *screens of a known kind*.
- Where: the cartridge's `consumers.squared` member, plus files in its tree that the member names. JSON, because a tool writes it (sqgui writes layouts; a plugin's build writes its manifest). A person who wants to hand-write declarations writes a Lua file that a build turns into the JSON, as `build.lua` does.
- Merge: by `kind` and `id`. Order: the app's own, then installed cartridges by `requires` depth then id (as Factorio), then the workspace's own (as Godot's `addons/` and sqedit's workspace recipes). A later definition patches fields; `overwrite: true` replaces; `disable` removes. Every merged item keeps its source id.
- **Screens are a closed set of kinds the host implements** (the extension policy's tagged-union advice, `extension-policy.md:120-122`). Proposed kinds, each added only when its first plugin needs it: `tilemap` (a grid editor over a tileset and a map file), `layout` (a sqgui layout bound to tool commands), `log` (a tool's streamed output), `table` (records). A new kind is a source edit in squared or sqIDE, documented as the edit point. A plugin never draws.
- Cost: parse once at import, keep the merged result. RAM is the size of the declarations (kilobytes). No process at start.

**Layer 2. Lua recipes, sandboxed, run then discarded.**

- What: small logic that people write and that must stay inside a fixed API: refactors (sqedit), builds (sqmake), actions (nvim-sqide), and a plugin's "compute these declarations from the workspace" step if one is ever needed.
- How: one shared loader in squared (`sq.lua` or similar), with the safe-library list from sqedit and sqmake, text chunks only, memory and step budgets, and each tool adding its own verbs. Each run gets a fresh state and the state is closed afterwards (as Factorio's stages).
- Never: bindings to the app's object model (CDDA's lesson), a resident per-plugin Lua state, `require` outside the cartridge.
- Cost: a Lua state is created per run; sqedit's measured peak is about 1.3 MB of heap for its shipped recipes over 652 files (`recipes.cppm:905-910`). Zero when not running.

**Layer 3. Out-of-process tools over `call` and `describe` (code).**

- What: anything that needs real code: sqgame's map operations, a formatter, a generator, an asset compiler, a game build.
- How: sq.tool as today, with these additions to protocol 1 (all optional members, so old tools still answer):
  - **Context in every request:** `"context": {"workspace": ..., "file": ..., "selection": ..., "settings": {...the plugin.<id>. keys...}}`.
  - **Typed answers:** `result.kind` of `text`, `open` (a file and a line), `edits` (sqedit's `replace.plan` shape, which sqIDE already knows how to show and apply), `list`, `run` (an argv for sqIDE's Runner).
  - **`health`:** a standard command, as Neovim's `:checkhealth`, that reports missing files, wrong versions, bad settings.
  - **Cancel:** the host may stop a call; the tool must leave nothing half-written (sqedit's all-or-nothing `replace.apply` is the pattern).
- Session tools (clangd, lldb-dap, a future live game preview) stay separate protocols, one process per open screen, killed when the screen closes.
- Cost: a process spawn per call (tens of milliseconds on a phone; the exact figure should be measured before deciding whether any command needs a session instead). Zero RAM while not running. A crash is an error line, not an app crash.

**Layer 4. Source edits (vendored code).**

- What: anything the first three cannot express: a new screen kind, a new contribution kind, a change to how the editor draws. This is squared's policy as it stands (`extension-policy.md:22-28`).
- How: the developer page names the file to edit; the file is marked `shared` so an update reports a conflict.
- Cost: none at run time.

### What each app needs

| App | Layer 1 (data) | Layer 2 (Lua) | Layer 3 (tools) | Layer 4 |
|---|---|---|---|---|
| **sqIDE** | looks, commands, drawer entries and pins, settings sections, screens (`tilemap` first), file types, Run actions | actions (nvim-sqide), refactors (sqedit) | plugin programs (sqgame), sqedit, sqmake, sqgui | new screen kinds |
| **sqterm** | looks, key rows, settings | shell config is the shell's (zsh), not squared's | none needed now | as today |
| **sqgui** | layouts, widget palettes (which widgets a plugin's layouts may use), names | none | `check` and `gen` already are tools | new widget kinds |
| **sqgame** (the engine) | its own game data: CDDA-style JSON mods in `consumers.sqgame`, tilesets | none (CDDA's decision) | `sqgame` as a tool for sqIDE: `map.*`, `tileset.*`, `game.build`, `health` | engine changes |

The sqgame plugin, concretely, under this model:

- **A cartridge** (`plugin.sqgame`) declaring: a `tilemap` screen bound to `*.map.json` files and sqgame's tilesets; commands (`:SqgameMapNew`, `:SqgameTilesetCheck`) for the code editor's Commands sheet and the GUI editor's command list; a Run action (`run: ["sqgame", "play", "{workspace}"]`, or the workspace's own built app); a settings section (`plugin.sqgame.tileset`, `plugin.sqgame.zoom`).
- **A program** (`sqgame`, installed by Packages) answering `describe`, `call` and `health`.
- **The tile map editor screen** is sqIDE's code (Layer 4, added once), configured by the cartridge (Layer 1). The game screen on Run is the game itself, launched by sqIDE's Runner (`sqide/sq_app/src/ide/runner.cppm:9-16`).

### Discovery

- **Installed:** cartridges kept in the app's preferences (`tree/plugins/<id>/`, as now). Programs on PATH, installed by Packages.
- **Workspace-local:** a workspace may carry plugin cartridges (as Godot's `addons/`), so a game workspace opens with its tools. Workspace plugins load last and are listed separately, so the user can see where a command came from.
- **No network discovery.** Everything offline, as squared is. A signed index (sqcart §9.3) can be added when there is somewhere to download from.

### Versioning

- The cartridge's `requires` names the host (`dev.squared.sqide`, `^1.70.0`) and other plugins, read with sqcart 3.0's grammar. Not satisfied: refused on import with the reason, as sqcart §8 requires. No exact pins.
- The program's `describe` returns its `version`; the host compares it with the cartridge's `version` and refuses a mismatch with "update sqgame in Packages".
- The protocol version (`"sq": 1`) changes only for a breaking change; new members are optional.

### Settings

- As now: `plugin.<id>.` keys, sections declared in the cartridge, Reset per plugin, removed with the plugin. Add: the host reads the section from the cartridge, and sends the values in each request's `context.settings`.

### Lazy loading

- Nothing runs at start. The host reads the merged declarations it kept at import.
- A tool runs only when its command is invoked or its screen asks for data.
- Re-read on import, Remove, or when a program's version changes (checked cheaply by its file's modification time, not by spawning it).

### Failure isolation

- **Data:** a bad declaration is dropped and reported (source, line, reason); the rest loads. A "Problems" list in Settings shows them.
- **Lua:** the budget stops a runaway run; the error names the file and line.
- **Tools:** a crash, a timeout or a bad answer is a status line naming the plugin; the app carries on. The user can cancel a running call.
- **Removal:** the host removes everything a plugin contributed (it knows the source of each item). Files a plugin's screen wrote (a map) stay; if they name the plugin, opening them says which plugin is missing and offers Packages, instead of failing (Endless Sky's crash on missing content is the case to avoid).
- **Safe start:** a setting to start with plugins off, for the "which plugin broke it" case.

### RAM and speed cost, summarised

| Layer | At start | While idle | Per use | Failure domain |
|---|---|---|---|---|
| 1 data | read kept declarations (KB) | the merged declarations | none | the bad item only |
| 2 Lua | none | none | one Lua state, budgeted (sqedit: about 1.3 MB peak) | the run |
| 3 tool | none (after this change) | none | one process spawn | the call |
| 4 source | none | none | none | the build |

---

## 13. Candidate end-goal features

### Must

1. Plugin declarations read from the cartridge at import and kept; no process spawned at start (fixes gap 4).
2. Commands with context: workspace, file, selection, and the plugin's settings in every call (gap 2).
3. Typed answers: text, open, edits (sqedit's plan shape), list, run (gap 3).
4. Screens of a host-provided kind, starting with `tilemap` for sqgame, declared by data (gap 1).
5. Run actions declared by a plugin, run by sqIDE's Runner.
6. `requires` checked on import; cartridge and program versions checked against each other (gaps 5 and 6).
7. Plugin settings sections read from the cartridge (gap 7).
8. Errors reported per item, per plugin, without stopping the app; cancel for a running call (gap 8).
9. Clean removal: everything a plugin contributed goes with it; its files say what is missing.

### Should

1. One shared Lua sandbox in squared, used by sqedit and sqmake, with one set of budgets (gap 9).
2. Workspace-local plugins (a game workspace carries what edits it).
3. A `health` command per tool and a Plugins health view.
4. Start with plugins off.
5. Source recorded on every merged item, shown in the Commands sheet and Settings.
6. Data contributions for looks, drawer pins, key rows and layouts in sqterm and sqgui too, through the same merge code.

### Could

1. `copy-from` and `abstract` in squared's data contributions (CDDA style), once two kinds need them.
2. A signed plugin index for Packages (sqcart §9.3, Notepad++'s model).
3. A lockfile of installed plugins and versions in the preferences cartridge (Neovim's `vim.pack`).
4. A session protocol for live screens (a game preview), DAP-shaped.
5. More screen kinds (`layout`, `log`, `table`) as plugins need them.

---

## 14. Questions for Jesse

Only questions whose answers change the design.

1. **Who draws the tile map editor?** The proposal has sqIDE draw it as a `tilemap` screen that sqgame's cartridge configures. The alternative is that sqgame's own C++ draws it, which means either sqIDE is built with sqgame's package compiled in (a build-time plugin; sqIDE must then be rebuilt to add or remove it), or sqgame runs as its own app beside sqIDE. Which one do you want?
2. **What is the "game screen" on Run?** The game itself as its own app (a separate process, launched by sqIDE's Runner), or a view inside sqIDE? Inside sqIDE means the game's code runs in sqIDE's process.
3. **Should a workspace be able to carry its own plugins** (Godot's `addons/` model), or are plugins only ever installed through Settings and Packages?
4. **Should plugins ever extend sqterm and sqgui**, or is sqIDE the only plugin host? This decides whether the merge code goes into squared now or stays in sqIDE until a second app needs it.
5. **Do plugins come only from you, or from other people too?** If only from you, signatures and trust can wait. If from others, signed cartridges and a clear "this plugin can run programs" notice come first.
6. **Is a process spawn per command acceptable** for sqgame's map commands on your phone, or do some need to feel instant (under about 50 ms)? If they must be instant, the tile map screen needs a session process while it is open.

---

## Sources

### Local (read-only clones, 2026-12-17)

- squared: `packages/package.squared-core/tree/squared/docs/developer/extension-policy.md`, `docs/developer/sdk-tools.md`, `docs/programmer/tool.md`, `tool/call.cppm`, `tool/src/call.cpp`, `settings/settings.cppm`, `settings/src/settings.cpp`, `settings/settings_file.cppm`, `settings/src/settings_file.cpp`, `preferences/preferences.cppm`; `docs/design/preferences.md`
- sqIDE: `sq_app/src/ide/plugins.cppm`, `plugins.cpp`, `commands.cpp`, `native_code.cpp`, `runner.cppm`, `sq_app/src/main.cpp`, `docs/design.md`
- sqcart: `README.md`, `docs/developer/specs/sq-cartridge-2.0.md`, `docs/developer/specs/sq-cartridge-3.0.md`
- sqedit: `README.md`, `src/recipes.cppm`
- sqmake: `src/lua.cppm`
- sqgame: `README.md`, `AGENTS.md`, `SQ-INF/manifest.json`
- squared-pg: `docs/todo.md`

### Source code of other tools (shallow clones in a scratch folder, read only)

- Endless Sky at 5ce50d2f8aa9b900c47de947e6695195b267fa48: https://github.com/endless-sky/endless-sky/tree/5ce50d2f8aa9b900c47de947e6695195b267fa48/source (`PluginManager.cpp`, `Plugin.cpp`, `GameData.cpp`, `UniverseObjects.cpp`, `Files.cpp`)
- Eclipse Equinox registry at 0af9c4fcd189a96c2b365147e19cce83f06cd448: https://github.com/eclipse-equinox/equinox/tree/0af9c4fcd189a96c2b365147e19cce83f06cd448/bundles/org.eclipse.equinox.registry
- Neovim docs at 206a80149ec9425bbc9c9d073082bceee317047b: https://github.com/neovim/neovim/tree/206a80149ec9425bbc9c9d073082bceee317047b/runtime/doc (`lua-plugin.txt`, `pack.txt`)
- Godot docs at a272665d44635ec24da0d73835198b3273c58053: https://github.com/godotengine/godot-docs/tree/a272665d44635ec24da0d73835198b3273c58053 (`tutorials/plugins/editor/making_main_screen_plugins.rst`, `tutorials/scripting/cpp/about_godot_cpp.rst`, `engine_details/engine_api/gdextension/gdextension_file.rst`)

### Web

- https://eclipse.org/articles/Article-Plug-in-architecture/plugin_architecture.html
- https://wiki.eclipse.org/FAQ_When_does_a_plug-in_get_started%3F
- https://wiki.eclipse.org/Eclipse4/RCP/Modeled_UI/Contributing_to_the_Model
- https://www.eclipse.org/lists/ide-dev/msg00242.html
- https://www.eclipse.org/community/eclipse_newsletter/2016/february/article4.php
- https://www.eclipse.org/forums/index.php/t/1105252/
- https://github.com/endless-sky/endless-sky/wiki/CreatingPlugins
- https://github.com/endless-sky/endless-sky/issues/9377
- https://github.com/endless-sky/endless-sky/issues/6224
- https://github.com/endless-sky/endless-sky/issues/1874
- https://vscode-docs1.readthedocs.io/en/latest/extensionAPI/patterns-and-principles/
- https://code.visualstudio.com/api/references/contribution-points
- https://code.visualstudio.com/api/references/activation-events
- https://code.visualstudio.com/api/advanced-topics/extension-host
- https://code.visualstudio.com/blogs/2021/02/16/extension-bisect
- https://code.visualstudio.com/docs/configure/extensions/extension-runtime-security
- https://arxiv.org/html/2411.07479v1
- https://whynothugo.nl/journal/2026/01/08/you-dont-need-a-neovim-plugin-manager/
- https://docs.godotengine.org/es/4.3/_sources/tutorials/plugins/editor/making_plugins.rst.txt
- https://docs.godotengine.org/it/4.5/_sources/tutorials/scripting/gdextension/what_is_gdextension.rst.txt
- https://forum.godotengine.org/t/dependencies-in-public-addons/136715
- https://github.com/godotengine/godot-proposals/issues/607
- https://docs.cataclysmdda.org/MODDING.html
- https://docs.cataclysmdda.org/JSON/JSON_INHERITANCE.html
- https://docs.cataclysmdda.org/FREQUENTLY_MADE_SUGGESTIONS.html
- https://discourse.cataclysmdda.org/t/the-state-of-lua-in-dda/15291
- https://www.npp-user-manual.org/docs/plugins
- https://github.com/notepad-plus-plus/nppPluginList
- https://community.notepad-plus-plus.org/topic/22471/prevent-plugin-from-crash-on-v8-3-and-later-version-recompile-x64-plugins-with-new-header/4
- https://community.notepad-plus-plus.org/topic/22502/crash-upon-opening-any-file-after-a-manual-upgrade-from-7-8-9-0
- https://docs.blender.org/manual/en/4.2/advanced/extensions/getting_started.html
- https://docs.blender.org/manual/nb/dev/advanced/extensions/addons.html
- https://devtalk.blender.org/t/extensions-platform/34663?page=4
- https://lua-api.factorio.com/latest/auxiliary/data-lifecycle.html
- https://lua-api.factorio.com/latest/auxiliary/libraries.html
- https://microsoft.github.io/language-server-protocol/overviews/lsp/overview/
- https://matklad.github.io/2023/10/12/lsp-could-have-been-better.html
- https://microsoft.github.io/debug-adapter-protocol/overview

### Blocked or unreadable

- **api.github.com** for endless-sky issue bodies (REST `repos/.../issues/N`): refused, "GitHub access to this repository is not enabled for this session". Issue titles came from the search API; bodies were read through the web pages instead. GitHub GraphQL is not available in this session.
- **sources.debian.org**: served a browser check instead of the file; not used.
- **docs.godotengine.org** HTML pages and **neovim.io/doc/user/pack.html** returned navigation only; the same text was read from the docs' source repositories (above).
