// sq.tool: the SDK's tools called as the SDK's protocol says (docs/developer/
// sdk-tools.md): `TOOL call`, one JSON request on its standard input, one
// JSON response on its standard output. An app asks sqedit for a refactor,
// sqmake for a build, pkg for a package, the same way; and every answer is
// read into the one of six shapes it shows (answer_of).

export module sq.tool;

export import :call;
export import :answer;
