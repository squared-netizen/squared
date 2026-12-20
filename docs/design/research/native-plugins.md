# Research: native libraries in plugins, offline use and trust

Date: 2026-12-20. For the plan in
[../../plans/extensions.md](../../plans/extensions.md). Nothing here is
built; the plan's questions decide what is.

## Jesse's words

2026-12-20, on the drafted plugin vision:

> it looks good, but i want to add the option of compiled binary libs to
> plugins by default. for example sqgame will need to be one, as well as
> sqtile. i want an app yo work even if the original author never thought
> of a tool. we can use pkg offline code. which may need an audit, since
> its very slow when the network connection is down. But drift is a real
> concern. so maybe the user can add repos to pkg. maybe add a tile to
> settings. Which is still not extensible enough. That way in some cases
> the cartridge creator can instead run a pkg import lua script or
> something.

Then, after a first answer:

> user added repos and included code have the same security profile but
> with more steps. Include offline libs as an option. Two ways, but a
> backup or an archived cartridge for users with spoty internet needs to
> be an option. But maybe a model pane that provides a warning? or users
> are required to sign with a key and if the key is unknown they get a
> warning.
>
> I dont like the idea of having to use C extern macros. See if their is
> a modern c++ alternative. Or an architectural varient or design pattern
> we can use. Otherwise do it.
>
> your right about the install script. I dont like model workflows but
> manually inputing a package repo address is error prone and could
> involve unnecessary steps. so maybe a model window and a check against
> blacklisted or unknown keys. Keep them in a separate repo in a packed sq
> cartridge that gets search and updated from issues or pull requests.
> Someone gets reported that way and if validated by another user they
> get blacklisted.

What follows from them:

- A plugin may carry compiled code by default, not only data, Lua and
  programs. sqgame and sqtile are the first.
- Where the code comes from (a pkg repo the user added, or a file beside
  the cartridge) does not change the risk. A signature decides trust;
  the location doesn't.
- Offline has to work, including an archived copy for poor connections.
- No install scripts. No typed repo addresses.

## 1. Can an Android app load a library it installed itself?

Yes, today, for both the apps' current settings and newer ones. It still
has to be tried on the phone before Sprint 3 depends on it.

- squared's Android template sets `target_sdk = 28`
  (sqterm `sq/build/template.lua:19,291`), as Termux does. Android's
  policy exempts apps targeting 28 or lower from the W^X rule:
  "For compatibility, allow for targetApi <= 28"
  ([sepolicy `app_neverallows.te`, Android 16](https://android.googlesource.com/platform/system/sepolicy/+/refs/tags/android-16.0.0_r4/private/app_neverallows.te)).
- For apps targeting 29 or above, what is blocked is `execve()` on files
  in the app's home directory, not `dlopen()`
  ([Android 10 behavior changes](https://developer.android.com/about/versions/10/behavior-changes-10)).
  The same policy file says `execute` (which `dlopen` needs) "cannot be
  blocked on all of app_data_file without causing backwards
  compatibility issues". An early commit had removed it
  ([sepolicy b362474](https://android.googlesource.com/platform/system/sepolicy/+/b362474374afc402f65695252d30a008326c0eba));
  the current policy does not.
- Android 10 also forbids libraries whose code must be patched in memory
  (text relocations). clang's default `-fPIC` output has none.
- Google's advice is still "Apps should load only the binary code that's
  embedded within an app's APK file". So the rule could tighten in a
  future release. That would break sqterm's whole package model first
  (pkg installs clang and runs it), so native plugins add no new
  exposure.

**Risk left:** a phone with a stricter vendor policy. Sprint 3 starts by
loading a small test library from the app's files folder on Jesse's
phone.

## 2. Crashes

A library in the app's process shares its fate: a crash in sqtile takes
sqIDE with it. None of the systems below isolates in-process code; they
contain the damage instead.

- **Godot (GDExtension), Qt plugins, Unreal modules, LLVM pass plugins:**
  no isolation. A bad extension crashes the editor.
- **Browsers:** isolate by running plugins as separate processes. That
  is squared's layer 3 (programs over `sq.tool`), which stays for code
  that doesn't need to be in-process.

What squared can do:

- **Safe start.** Before loading a library, sqIDE writes a marker naming
  it; after a clean start it clears the marker. If the next start finds
  the marker, the app crashed while that library was loading or running,
  and sqIDE asks whether to start with it off. That costs one small file
  write per load.
- **Health view** (already planned, Sprint 5): which libraries are
  loaded, from which key and repo, and their versions.
- **Choice by trust:** in-process for your own and trusted keys, and as
  a separate program for the rest. This is question 8 in the plan.

## 3. A stable boundary without `extern "C"`

### Why boundaries break

A library built against squared version N, loaded by an app built
against N+1, breaks if anything crossing between them changed layout:
a struct's fields, a class's virtual functions, a std container's
internals. C++ modules don't help here: a compiled module interface is
a build artifact, not a binary contract. So "drift" is about what
crosses the line, not about how it's declared.

### What others do

| System | Boundary | Versioning | Drift |
|---|---|---|---|
| Godot GDExtension | one exported C entry, then every engine call looked up by name (`get_proc_address`) | major must match; engine may be newer; functions are only added | rebuild is rare |
| Qt plugins | C++ abstract interfaces, plus one exported C function that the `Q_PLUGIN_METADATA` macro writes; an interface id string with a version | Qt checks its version and build key before loading | same compiler and Qt major |
| COM (Windows) | abstract interfaces only (vtables); `QueryInterface` by interface id | interfaces are frozen; a change is a new interface | stable for decades |
| Unreal modules | full C++ | none | rebuild for every engine version |
| LLVM pass plugins | one C entry (`llvmGetPassPluginInfo`) with an API version, then full C++ | the entry checks the version | rebuild for every LLVM version |

Sources: the GDExtension summary is from
[a GDExtension architecture write-up](https://vorlac.github.io/gdextension-docs/architecture/core-architecture),
which says the boundary is C because "virtual tables, name mangling, STL
types, and exceptions" are not ABI-stable across compilers. The Qt, COM,
Unreal and LLVM rows are from their public docs as I know them, not
re-read for this note.

The lesson: everyone who stays stable crosses with **abstract interfaces
or function tables, append-only, with an id and a version**. The `extern
"C"` is only how they find the first table, because the C name is the
same on every compiler.

### What makes squared different

squared builds with one compiler (clang), one C++ ABI (Itanium, as clang
uses on Android and Linux) and one standard library (libc++). Under one
ABI, a class with only pure virtual functions has a fixed vtable layout,
and adding virtuals at the end keeps old slots where they were. That is
the COM pattern, written in plain C++. GDExtension's reason for C, many
compilers, doesn't apply.

Two limits remain:

- **Each library carries its own libc++.** squared links it statically
  (`-static-libstdc++`, sqmake `tests/run_check.sh:265`). So a
  `std::string` or `std::vector` must not be handed across to be freed on
  the other side, and `dynamic_cast` across the line is unreliable.
- **Only the boundary's own types may cross.** A library that hands
  sqIDE an internal squared type (a model, a stage) breaks when that type
  changes in the next squared.

### The pattern for squared: a "C++ interface, C inside" boundary

- A small squared module, `sq.plugin`, holds the only types that cross:
  - abstract interfaces with pure virtual functions and no data, changed
    only by appending;
  - plain structs (trivially copyable, standard layout);
  - non-owning views (`std::span`, `std::string_view`), valid for the
    call;
  - an id and a version for every interface, and a `query(id)` for the
    ones added later.
- **Versioning by inline namespace**, as libc++ does with `std::__1`:
  `sq::plugin::inline v1`. A breaking change moves to `v2`, so an old
  library's symbols simply don't match. sqIDE then says "built for plugin
  interface 1, this sqIDE speaks 2" instead of crashing.
- **How sqIDE finds the first interface, three ways:**
  - **A. C hidden inside squared (my pick).** squared ships the one
    exported entry function, written once in its own source. A plugin's
    author writes a normal C++ function in the plugin's module
    (`export sq::plugin::library make()`), with no macro and no
    `extern "C"`. squared's entry calls it. That is GDExtension's
    reliability with a C++ face.
  - **B. No C anywhere.** sqIDE looks the entry up by its C++ mangled
    name. That works under one ABI, but module-attached names carry the
    module's name in their mangling, and clang has changed how it mangles
    them before. So a squared test would have to pin the name, and a
    clang upgrade could break every plugin at once.
  - **C. The author writes `extern "C"`.** This is the plain Qt or LLVM
    way, and the one Jesse doesn't want.
- **Records for drift:** each library's pkg entry states the plugin
  interface versions it provides and the squared version it was built
  with. pkg picks a matching build; sqIDE refuses a mismatch with a
  message.

## 4. Offline

What pkg has today (sqterm `sq_app/pkg/pkg.cpp`, header comment):

- `--from archive|sqterm|repo` sources, an internal archive, and a
  packages folder that works offline;
- `pkg backup NAME [DIR]` (`cmd_backup`, line 1305), which writes an
  installed package's files back out as a package;
- sha256s for every archive, but no signatures yet. The header says
  "neither is a signature (sqcart 3.0 defines those)".

For plugins, three ways in, all checked the same way:

1. **From a pkg repo:** squared's own, or one the user added (section 5).
2. **Beside or inside the cartridge:** a library file shipped with the
   plugin, for people who can't reach a repo.
3. **An archived plugin:** one `.sq` holding the plugin cartridge and the
   libraries it needs, made by a `pkg export`-style command from what is
   installed and installed from a file with no network. This builds on
   `pkg backup`.

Jesse's point holds: 1 and 2 carry the same risk. Each library is
checked by its signature and key (sqcart 3.0 §9.3), whatever path it
came by.

## 5. Trust: keys, repos and a blacklist

### What others do

- **apt:** each repo is tied to its own key (`signed-by`). The older
  global `apt-key` keyring was deprecated because any trusted key could
  sign for any repo.
- **F-Droid:** a repo is added from a link or QR code that carries the
  repo's address and its key fingerprint, so nothing is typed and the key
  is pinned from the start. F-Droid's own key is built into the client
  ([F-Droid signing keys](https://f-droid.org/docs/Release_Channels_and_Signing_Keys/)).
  The add-repo link format is from F-Droid's docs as I know them, not
  re-read for this note.
- **Flathub:** a `.flatpakrepo` file carries the repo's address and key;
  opening it adds the repo in one step.
- **RustSec (Rust's advisory database):** a git repository. Anyone can
  open a pull request or an issue. "The legitimacy of vulnerabilities
  will be determined prior to merging", and a fake one "will be removed
  from the database"
  ([CONTRIBUTING](https://github.com/RustSec/advisory-db/blob/main/CONTRIBUTING.md)).
  Tools read the repository.
- **TUF (The Update Framework), as I know it:** signed metadata carries
  an expiry date, so a client can tell an old list from a current one,
  and the root key can rotate or revoke others.

### What squared already has

sqcart 3.0 §9.3 defines Ed25519 signatures over a cartridge's content,
with the public key, a key id and a signed signer name. It deliberately
leaves trust to each consumer: "Trust policy belongs to consumers, each
with its own list of keys". This plan defines that policy for plugins
and pkg.

### The design that fits Jesse's words

- **Adding a repo:** a link, a QR code or a small `.sq` file carries the
  repo's address and key. Opening it shows one window with the repo, its
  key and any warning. No typing, as with F-Droid and Flathub.
- **Unknown key:** a warning in that window. Once you accept it, the key
  is pinned to that repo. A different key on a later update is a hard
  stop, not a warning, because that's what a hijacked repo looks like.
- **Blacklist:** a packed `.sq` cartridge in its own repository, signed by
  a key that ships with squared. Reports arrive as issues or pull
  requests, as with RustSec. pkg reads the cartridge on update. A
  blacklisted key stops installs, and libraries already installed from it
  are turned off with a notice.

### Jesse's repo list (2026-12-20)

> i have come upon an idea. User could fo a pull on the squared official
> plugin repo, but only source. i sign it with squareds key. However,
> users of squared are STRONGLY discouraged from doing so as they will
> almst certainly be denied. Instead what they can do is summit their
> repo link in a form for inclusion. and pkg gets this cartridge on
> update with a list of current repos to pull from. It could be
> automated, with a valid email required which a script checks. the
> link. a description, and a key. this key is the repos identity. If they
> lose their private key they done. ill not replace the repo. they simply
> file a new one on a pull.

So squared publishes a signed list of plugin repos, each entry a link, a
description and the repo's key, and pkg fetches it on update. This is
close to how Flathub and F-Droid's repo lists work, and it removes typing
entirely: an app offers repos from the list.

What holds up:

- **The key is the repo's identity**, with no replacement when it's lost.
  That's simple and safe: a lost or stolen key can't be talked into a new
  entry. Apps that pinned the old key keep it pinned; the old entry can be
  marked retired in the list so apps say so, but apps should never follow
  an old repo to a new key on their own, because that's exactly what a
  hijacker would want.
- **One signed cartridge** can carry both the repo list and the
  blacklist, so pkg fetches one thing on update and both have the same
  signature, age check and offline copy.

What to watch:

- **An email check proves little.** A script can confirm an address
  receives mail, not who owns it, and the list then holds personal data.
  A stronger automatic check is proof of the key: the script fetches the
  submitted repo's index and checks that it's signed by the submitted key.
  Only the key holder can pass that.
- **The form needs a home.** A GitHub issue form with fixed fields, read
  by a GitHub Action that runs the checks and opens the pull request,
  needs no server and keeps everything in the open.
- **squared's own key becomes the root of everything.** If it leaks,
  someone can sign a list of hostile repos. It should live offline and be
  used only to sign the list, and a second key kept apart would let it be
  replaced.

### Jesse's rule for reports (2026-12-20)

> i agree with the one report rule but scale matters. my time isnot
> infinite. so they get blacklisted after one, but they can appeal the
> same way. Scammers and blackhats are notngoing to appeal, becuase
> appeals actually get my attention.

Then:

> Reports that turn out false get the reporter blacklisted. And only one
> report per key per key is allowed.

And, asked whether any key can report:

> Established keys that got added to a plugin repo. And its only one
> report at a time, period. If massive issues happen they can dm me.

So one report blacklists a key at once, and its owner appeals the same
way, by issue or pull request. Jesse reviews appeals, not reports. A
report shown false on appeal blacklists the reporter's own key, a
reporting key has one open report at a time, and only an established key
that was added to a plugin repo can report. That means every report
is signed by the reporter's key. It trades RustSec's review before
merging for review only when someone objects.

### Weak points, said plainly

- **Cheap reports against honest authors.** If one report is enough,
  anyone can blacklist a rival's key, and each false report becomes an
  appeal on Jesse's desk. A second GitHub account confirming a report
  costs nothing, so a "second user" check doesn't stop this either.
  Jesse's rules already make a false report cost the reporter's key,
  and allow one report per reporting key against each key. The gap left:
  a new key costs nothing, so a griefer can make a fresh key for each
  false report and lose nothing when it's blacklisted. Ways to close it,
  none of which need Jesse per report:
  - only a key that has itself been around a while (has signed something
    others installed) can report, so a throwaway key can't;
  - when a report is overturned, the reporter's other reports are
    reopened too;
  - a limit on reports per reporting key per week;
  - a key that many people have installed from for a long time goes to
    a hold (installs warn, nothing is turned off) rather than straight to
    the blacklist, so a false report can't break many users at once.
  The plan's question 9 asks which of these to use.
- **The blacklist must be signed** by a key the app already trusts.
  Otherwise someone in the network path serves an empty one.
- **An old blacklist looks like a current one.** Offline, pkg should show
  its age and warn past a limit, as TUF's expiry does.
- **People click through warnings.** Pinning keys makes the warning rare,
  and a changed key is a stop, so the one warning that matters can't be
  skipped.
- **A key's owner can go bad later.** The blacklist covers that, but only
  after someone reports it.

## 6. No install scripts

Agreed on 2026-12-20. A cartridge declares what it needs as data: the
repo (by key), the package, a version range and the plugin interface
version. pkg resolves that; nothing runs at install. npm's install
scripts are the common route for package attacks, and Lua in the sandbox
still has no network.

## 7. Why pkg is slow offline (a first trace, to measure)

`curl_to` (sqterm `sq_app/pkg/pkg.cpp:554-555`) runs
`curl -fL --retry 3 --connect-timeout 20`, and `refresh_index` (line
610) tries two index names, `index-3` then `index`, one after the other.

- When there's no network at all, the name lookup fails at once (curl
  error 6), so that case should be quick.
- When the phone has a network but nothing answers (Wi-Fi without
  internet, a captive portal, a dropped mobile connection), each try
  waits up to 20 seconds, and curl retries timeouts 3 times with
  1, 2 and 4 seconds between them. That's about 87 seconds per name, so
  about 3 minutes for both before pkg falls back to the packages folder.
- Downloads in `install` and `upgrade` go through the same `curl_to`.

What the audit should try, measured on the phone: one short reachability
check per run, skipping the second index name after a network error, and
remembering a failure for a few minutes so the next command goes
straight to the offline copy.
