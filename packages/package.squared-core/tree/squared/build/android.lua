-- build/android.lua: what sqmake's verbs do on Android (sqmake 0.8.0 or
-- later), for an app whose build makes an APK. squared's Android platform
-- says it here, once, and nowhere else: sqmake knows no platform, and a
-- template or an app says only what is its own.
--
--   local android = include("squared/build/android.lua")
--   android.verbs{apk = built, name = "mygame", package = "dev.me.mygame"}
--
-- The verbs:
--   install   the APK put on the device
--   run       installed, then started (the launcher's activity)
-- and Android's own words, as actions:
--   logcat    the app's log and Android's crash lines
--   devices   what can be reached, and how to connect
--   uninstall the app removed
--   console-start  the debug build installed and started with only its
--             Console, the App waiting for `app start` (a crash at start
--             can still be read)
--   console   a debug build's Console, here in this terminal (sqconsole,
--             the SDK's, through the bridge file the debug build keeps;
--             CMD='...' runs one command and exits). Given the library
--             (settings.library), it asks the app's version on connecting
--             and warns in red when the phone runs another build
--             (docs/plans/versions.md, Sprint C)
--
-- The actions are in group "device" (sqmake 0.14.0; an older sqmake leaves
-- it out): sqIDE's Home shows them on a Device card.
--
-- How the device is reached is the device tool's: settings.device, a
-- command that answers install APK, run APK PACKAGE, logcat TAG, devices
-- and uninstall PACKAGE (DEVICE=<serial> and SQ_ADB from the environment).
-- The default is the template's tools/device.sh, through adb or the
-- package installer.
--
-- Inside sqterm (SQTERM=1, its sqterm-* commands installed) with no device
-- named (DEVICE unset) and no settings.device, install, run and uninstall
-- go through sqterm itself: sqterm-install, sqterm-launch, sqterm-uninstall
-- (sqterm's docs/install-api.md). No adb, nothing to pair; Android asks the
-- person on each install. logcat and devices stay the device tool's.
-- A build file that says a verb after this one wins (sqmake's rule).

local android = {}

-- sqterm's own commands, when this build runs inside sqterm and nothing
-- asks for adb.
local function sqterm_commands()
  if os.getenv("SQTERM") ~= "1" then return false end
  local device = os.getenv("DEVICE")
  if device and device ~= "" then return false end
  -- read_file: sqmake's (a build file has no io); nil when it is not there.
  return read_file((os.getenv("PREFIX") or "") .. "/bin/sqterm-install", 1) ~= nil
end

function android.verbs(s)
  local apk = s.apk or error("android.verbs: apk")
  local name = s.name or error("android.verbs: name")
  local device = s.device or {"bash", "tools/device.sh"}
  local sqterm = s.device == nil and sqterm_commands()
  if sqterm then
    verb("install", {needs = {apk}, desc = "install " .. name .. ".apk", cmd = {"sqterm-install", apk}})
  else
    verb("install", {needs = {apk}, desc = "install " .. name .. ".apk", cmd = {device, "install", apk}})
  end
  action{name = "logcat", group = "device", desc = "logcat " .. name, cmd = {device, "logcat", name}}
  action{name = "devices", group = "device", desc = "devices", cmd = {device, "devices"}}
  if s.bridge then
    local sqconsole = s.sqconsole or "sqconsole"
    action{name = "console", group = "device", desc = "console " .. name,
           call = function()
             local cmd = {sqconsole, "--conf", s.bridge, "--into", "build/pulled"}
             local one = os.getenv("CMD")
             if one and one ~= "" then
               cmd[#cmd + 1] = {"--run", one}
             elseif s.library then
               -- The phone's build checked against the one built here: a
               -- red warning when they differ (docs/plans/versions.md, Sprint C).
               local status = exec({cmd, "--expect", s.library})
               if status ~= 2 then return status end
               -- 2 is sqconsole's usage: one older than --expect (squared
               -- 1.68.0) still opens the console, without the check.
               print("sqmake console: this sqconsole has no --expect (it is older than squared "
                     .. "1.68.0), so the phone's build is not checked; a newer sqconsole package checks it")
             end
             return exec(cmd)
           end}
  end
  if s.package and s.bridge then
    -- Build console (sqIDE's Build card): the debug build installed and
    -- started with only its Console (the squared.console_only extra), its
    -- App waiting for `app start`, so a crash at start can be read and its
    -- log exported without root.
    local desc = "install the debug build and start it with only its Console, " ..
                 "your App waiting for `app start`"
    if not mode.debug then
      action{name = "console-start", group = "build", desc = desc,
             cmd = {"sh", "-c", "echo 'console-start is the debug build: sqmake --debug console-start'; exit 1"}}
    elseif sqterm then
      local request = '{"sq": 1, "command": "launch", "args": {"package": "' .. s.package ..
                      '", "console_only": true}}'
      action{name = "console-start", group = "build", desc = desc, needs = {apk},
             cmds = {{"sqterm-install", apk}, {"sqterm-api", request}}}
    else
      action{name = "console-start", group = "build", desc = desc, needs = {apk},
             cmds = {{device, "install", apk}, {device, "console-only", s.package}}}
    end
  end
  if s.package then
    if sqterm then
      verb("run", {needs = {apk}, desc = "run " .. s.package,
                   cmds = {{"sqterm-install", apk}, {"sqterm-launch", s.package}}})
      action{name = "uninstall", group = "device", desc = "uninstall " .. s.package, cmd = {"sqterm-uninstall", s.package}}
    else
      verb("run", {needs = {apk}, desc = "run " .. s.package, cmd = {device, "run", apk, s.package}})
      action{name = "uninstall", group = "device", desc = "uninstall " .. s.package, cmd = {device, "uninstall", s.package}}
    end
  end
end

return android
