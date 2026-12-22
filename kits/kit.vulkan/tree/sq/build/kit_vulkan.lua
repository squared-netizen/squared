-- sq/build/kit_vulkan.lua: kit.vulkan's part of the build, for sqmake.
-- GENERATED: kit.vulkan owns this file and replaces it on update.
--
-- The template's build (sq/build/template.lua) reads every
-- sq/build/kit_*.lua before squared's and adds what each returns. This kit
-- chooses squared's vulkan graphics backend (Vulkan 1.3: dynamic rendering,
-- synchronization2), and the template links the Vulkan loader for it.
-- A phone without Vulkan 1.3 gets no surface; the log says so.
return {
  id = "kit.vulkan",
  graphics = "vulkan",
}
