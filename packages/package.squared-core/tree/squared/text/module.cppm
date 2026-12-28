// sq.text: text as squared reads it. UTF-8 one code point at a time, where a
// byte is as a line and column, and patterns (parsing expression grammars,
// sqedit's engine) to find and rewrite with. It depends on sq.errors alone,
// so a tool that only reads text (sqedit) takes it without JSON or zstd.

export module sq.text;

export import :utf8;
export import :pattern;
export import :replacement;
export import :change;
export import :search;
export import :query;
