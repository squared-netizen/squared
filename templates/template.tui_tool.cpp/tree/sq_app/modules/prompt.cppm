// {{project_name}}: the frontend. What the screen shows and
// how a key changes it; the core (core/command.cppm) does
// the parsing, this only asks it and draws the answer. A
// module of its own so a test draws it with no terminal
// (test/prompt_test.cpp), and main.cpp only runs the loop.

export module prompt;

import command;
import sq.tui;
import std;

export namespace prompt
{

/// Everything the frontend knows: the keys typed so far,
/// what the last command was, whether to stop.
struct State
{
    std::string keys;
    std::string said
        = "type a command: 3dw, j, dd (q quits)";
    bool quit = false;
};

/// A command as words: "erase 3 x w".
[[nodiscard]] std::string
describe(const command::Command &done)
{
    std::string_view what = "move";
    switch (done.operation)
    {
        case command::Operator::erase:
            what = "erase";
            break;
        case command::Operator::change:
            what = "change";
            break;
        case command::Operator::yank:
            what = "yank";
            break;
        case command::Operator::none:
            break;
    }
    return std::format(
        "{} {} x {}",
        what,
        done.count,
        done.motion);
}

/// One key: a character joins the command; Escape or
/// Backspace drop it; q on its own quits. A whole command
/// is said and the keys start again.
void
step(
    State &state,
    const sq::tui::Key &key,
    const command::Parser &parser)
{
    using sq::tui::KeyName;
    if (key.name == KeyName::escape)
    {
        state.keys.clear();
        return;
    }
    if (key.name == KeyName::backspace)
    {
        if (!state.keys.empty())
        {
            state.keys.pop_back();
        }
        return;
    }
    if (!key.is_character() || key.character >= 0x80)
    {
        return;
    }
    if (key == U'q' && state.keys.empty())
    {
        state.quit = true;
        return;
    }
    state.keys.push_back(static_cast<char>(key.character));
    const auto parsed = parser.parse(state.keys);
    if (parsed)
    {
        state.said = describe(*parsed);
        state.keys.clear();
    }
    else if (parsed.error() == command::Problem::invalid)
    {
        state.said
            = std::format("not a command: {}", state.keys);
        state.keys.clear();
    }
}

/// The whole screen, drawn again from the state: a frame, a
/// title, the keys typed and what the last command was.
/// Only what changed reaches the terminal.
void
draw(sq::tui::Screen &screen, const State &state)
{
    const auto ink = [](std::uint32_t hex, bool bold)
    {
        sq::tui::Style style;
        style.foreground = sq::tui::rgb(hex);
        style.attributes.bold = bold;
        return style;
    };
    screen.clear();
    screen.box(screen.area(), ink(0x5a4fcf, false));
    screen.put(
        2,
        0,
        " {{project_name}} ",
        ink(0x00e5ff, true));
    screen.put(
        2,
        2,
        std::format("keys: {}", state.keys),
        ink(0xff2a6d, true));
    screen.put(2, 3, state.said, ink(0x9aa0a6, false));
}

} // namespace prompt
