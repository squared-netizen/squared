-- build.lua: {{project_name}}'s build for sqmake: `sqmake` makes
-- build/{{project_name}}, `sqmake run` runs it, `sqmake test` runs the tests.
-- This file is yours; what the template knows is in sq/build/template.lua,
-- which says every setting. To use one of squared's modules (pkg install
-- squared first), add it to uses and import it:
--
--   app = {name = "{{project_name}}", uses = {"sq.data"}}   -- import sq.data;
app = {name = "{{project_name}}"}
include("sq/build/template.lua")
