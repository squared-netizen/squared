-- sq/build/kit_opengl.lua: kit.opengl's part of the build, for sqmake.
-- GENERATED: kit.opengl owns this file and replaces it on update.
--
-- The template's build (sq/build/template.lua) reads every
-- sq/build/kit_*.lua before squared's and adds what each returns. This kit
-- chooses squared's gles graphics backend: sq.graphics draws with OpenGL
-- ES 3.0, and `import sq.gles;` is the way down for a renderer of your own.
-- EGL and GLES 3 are linked by the template, from the sysroot by path.
return {
  id = "kit.opengl",
  graphics = "gles",
}
