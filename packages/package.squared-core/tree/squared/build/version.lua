-- build/version.lua: the version stamp (docs/plans/versions.md, Sprint A).
-- A template's build file includes it and adds the source it writes to the
-- app's library; sq.version reads it back (version/module.cppm). Every build
-- pulls the numbers in by itself, so a number nobody bumped never makes a
-- build lie: the commits still differ, and so does the build id.
--
--   local version = include(sq .. "/build/version.lua")
--   local numbers = version.numbers{app = name, squared = sq}
--   srcs[#srcs + 1] = version.stamp(numbers)  -- a source of the app's library
--   link[#link + 1] = version.link            -- -Wl,--build-id=sha1
--   manifest = version.manifest("sq_android/AndroidManifest.xml", numbers)
--                                             -- versionCode, versionName
--
-- What it reads, with no git command run (a phone may have no git):
--   the app      SQ-INF/manifest.json's "version" and "stage" (square's);
--                the commit from the nearest .git at or above the workspace
--   squared      squared-core's SQ-INF/manifest.json beside its tree (a
--                clone of squared's repository), else SQUARED_VERSION beside
--                a vendored copy (sqterm's, sqIDE's), else the SDK's version
--                folder ($PREFIX/share/squared/<version>/squared); the
--                commit from SQUARED_REV beside a vendored copy, else the
--                clone's .git
--   sqmake       mode.sqmake, where sqmake says (0.14.1 or later)
-- What it cannot tell is "?". No clock time is written: the file changes
-- only when a number does, so nothing is rebuilt for it.

local M = {}

-- The link flag that gives a library its build id.
M.link = {"-Wl,--build-id=sha1"}

local function trim(s) return (s or ""):match("^%s*(.-)%s*$") end

-- The first "key": "value" in a JSON text (the manifests' are at the top,
-- before any nested object), or nil.
local function json_string(text, key)
  return text and text:match('"' .. key .. '"%s*:%s*"([^"]*)"') or nil
end

-- A .git folder's HEAD commit, read from its files: HEAD, the ref it names
-- (loose, or in packed-refs), and a worktree's commondir.
local function commit_of(gitdir)
  local head = read_file(gitdir .. "/HEAD", 4096)
  if not head then return nil end
  head = trim(head)
  local ref = head:match("^ref:%s*(%S+)$")
  if not ref then return head:match("^%x+$") end
  local common = gitdir
  local cd = read_file(gitdir .. "/commondir", 4096)
  if cd then
    cd = trim(cd)
    common = cd:sub(1, 1) == "/" and cd or gitdir .. "/" .. cd
  end
  for _, dir in ipairs({gitdir, common}) do
    local loose = read_file(dir .. "/" .. ref, 4096)
    if loose and trim(loose):match("^%x+$") then return trim(loose) end
  end
  local packed = read_file(common .. "/packed-refs")
  for line in (packed or ""):gmatch("[^\n]+") do
    local hash, name = line:match("^(%x+) (%S+)$")
    if name == ref then return hash end
  end
  return nil
end

-- The .git of a folder: a folder, or a file that says "gitdir: path" (a
-- worktree, a submodule).
local function gitdir_of(dir)
  if read_file(dir .. "/.git/HEAD", 4096) then return dir .. "/.git" end
  local file = read_file(dir .. "/.git", 4096)
  local path = file and trim(file):match("^gitdir:%s*(.+)$")
  if not path then return nil end
  return path:sub(1, 1) == "/" and path or dir .. "/" .. path
end

-- The commit of the repository holding `dir`: the nearest .git at or above
-- it, at most six folders up.
local function commit_above(dir)
  local at = dir
  for _ = 0, 6 do
    local g = gitdir_of(at)
    if g then return commit_of(g) end
    at = at == "." and ".." or at .. "/.."
  end
  return nil
end

-- squared's version and commit, from its tree's folder (`sq`).
local function squared_of(sq)
  local version, commit
  local package = read_file(sq .. "/../../SQ-INF/manifest.json")
  if package and json_string(package, "id") == "package.squared-core" then
    version = json_string(package, "version")
    -- squared's own repository: packages/package.squared-core/tree/squared.
    local g = gitdir_of(sq .. "/../../../..")
    commit = g and commit_of(g) or nil
  end
  if not version then
    -- A vendored copy: the version its vendor script wrote beside it.
    local vendored = read_file(sq .. "/../SQUARED_VERSION", 256)
    vendored = vendored and trim(vendored) or ""
    if vendored:match("^[%w][%w%.%-+]*$") then version = vendored end
  end
  version = version or sq:match("/share/squared/([^/]+)/squared/?$")
  local rev = read_file(sq .. "/../SQUARED_REV", 4096)
  if rev and trim(rev):match("^%x+$") then commit = trim(rev) end
  return version, commit
end

-- A C string literal: the text's own quotes and backslashes escaped, and
-- nothing but printable ASCII kept.
local function literal(s)
  s = tostring(s or "?")
  if s == "" then s = "?" end
  s = s:gsub("[^%g ]", ""):gsub("\\", "\\\\"):gsub('"', '\\"')
  return '"' .. s .. '"'
end

-- The source, given every field: what stamp() writes, and what a test that
-- stamps a program of its own writes (version/test/version_stamped_test).
-- The struct is sq.version's (version/src/version.cpp), field for field.
function M.source(path, f)
  return write_file(path, table.concat({
    "// Written by squared's build/version.lua: which build this is (sq.version).",
    "// Not to edit: it is written again whenever a number changes.",
    "",
    'extern "C" {',
    "struct sq_version_stamp_v1",
    "{",
    "        int format;",
    "        const char *app;",
    "        const char *app_version;",
    "        const char *stage;",
    "        const char *app_commit;",
    "        const char *squared_version;",
    "        const char *squared_commit;",
    "        const char *sqmake;",
    "        const char *mode;",
    "};",
    '[[gnu::visibility( "hidden" )]] extern const sq_version_stamp_v1 sq_version_stamp_data;',
    '[[gnu::visibility( "hidden" )]] const sq_version_stamp_v1 sq_version_stamp_data = {',
    "    1,",
    "    " .. literal(f.app) .. ",",
    "    " .. literal(f.app_version) .. ",",
    "    " .. literal(f.stage) .. ",",
    "    " .. literal(f.app_commit) .. ",",
    "    " .. literal(f.squared_version) .. ",",
    "    " .. literal(f.squared_commit) .. ",",
    "    " .. literal(f.sqmake) .. ",",
    "    " .. literal(f.mode) .. ",",
    "};",
    "}",
    "",
  }, "\n"))
end

-- An app's numbers, gathered once: what the stamp and the Android manifest
-- both say.
--   p.app       the app's name
--   p.squared   squared's tree (the template's `sq`)
--   p.workspace the workspace's folder ("." by default)
function M.numbers(p)
  local ws = p.workspace or "."
  local manifest = read_file(ws .. "/SQ-INF/manifest.json")
  local squared_version, squared_commit = squared_of(p.squared or "squared")
  return {
    app = p.app,
    app_version = json_string(manifest, "version"),
    stage = json_string(manifest, "stage"),
    app_commit = commit_above(ws),
    squared_version = squared_version,
    squared_commit = squared_commit,
    sqmake = mode.sqmake,
    mode = mode.debug and "debug" or "release",
  }
end

-- The stamp for an app: its source written in the build folder (one per
-- mode), and its path returned, for the app's srcs. `n` is numbers()'s, or
-- the same fields `p` takes for numbers().
function M.stamp(n)
  if n.app_version == nil and n.mode == nil then n = M.numbers(n) end
  return M.source(toolchain.build .. "/version/stamp.cpp", n)
end

-- Android's versionCode (docs/plans/versions.md: Jesse, 2026-12-28, "From
-- the version number"): MAJOR * 1000000 + MINOR * 1000 + PATCH, each part 0
-- to 999 and MAJOR at most 2099 (Google Play's largest is 2100000000). A
-- version that is not three such numbers gives 1, as the manifests said
-- before the build wrote it.
function M.version_code(version)
  local major, minor, patch = tostring(version or ""):match("^(%d+)%.(%d+)%.(%d+)")
  major, minor, patch = tonumber(major), tonumber(minor), tonumber(patch)
  if not major or minor > 999 or patch > 999 or major > 2099 then return 1 end
  local code = major * 1000000 + minor * 1000 + patch
  return code > 0 and code or 1
end

-- Android's versionName: the version, the stage and the short commit, in
-- every build ("In every build", 2026-12-28): 0.1.0 alpha (3f2a1c9). What
-- is not known is left out.
function M.version_name(n)
  local parts = {}
  local v = n.app_version
  parts[#parts + 1] = (v and v ~= "?" and v ~= "") and v or "0.0.0"
  if n.stage and n.stage ~= "" and n.stage ~= "?" then parts[#parts + 1] = n.stage end
  local name = table.concat(parts, " ")
  if n.app_commit and n.app_commit:match("^%x+$") then name = name .. " (" .. n.app_commit:sub(1, 7) .. ")" end
  return name
end

local function xml_attribute(s)
  return (tostring(s):gsub("&", "&amp;"):gsub("<", "&lt;"):gsub('"', "&quot;"))
end

-- The build's copy of an Android manifest, with versionCode and versionName
-- set from the numbers: the attributes replaced where the manifest has them,
-- added to its <manifest> tag where it has not. The file the developer keeps
-- is never written; the copy is written again only when it changes. Returns
-- the copy's path.
function M.manifest(src, n)
  local text = read_file(src) or error(src .. ": missing (the Android manifest)", 0)
  -- The <manifest> tag itself, not the words in a comment above it.
  local from, to = nil, 0
  repeat
    from, to = text:find("<manifest[%s>]", to + 1)
    local before = from and text:sub(1, from - 1) or ""
    local _, opened = before:gsub("<!%-%-", "")
    local _, closed = before:gsub("%-%->", "")
  until not from or opened == closed
  local close = from and text:find(">", to, true)
  if not close then error(src .. ": no <manifest> tag", 0) end
  local tag = text:sub(from, close - 1)
  local function set(t, attribute, value)
    local pattern = "(" .. attribute .. '%s*=%s*")[^"]*(")'
    local escaped = xml_attribute(value):gsub("%%", "%%%%")
    if t:find(pattern) then return (t:gsub(pattern, "%1" .. escaped .. "%2", 1)) end
    return t .. "\n          " .. attribute .. '="' .. xml_attribute(value) .. '"'
  end
  tag = set(tag, "android:versionCode", tostring(M.version_code(n.app_version)))
  tag = set(tag, "android:versionName", M.version_name(n))
  return write_file(toolchain.build .. "/version/AndroidManifest.xml", text:sub(1, from - 1) .. tag .. text:sub(close))
end

return M
