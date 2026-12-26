// {{project_name}}: the program's loop. It compiles the
// core's grammar, opens the terminal (raw mode and the
// alternate screen, both put back however the program
// ends), then draws, shows and waits for the next event
// until the prompt says to stop. Run it with `sqmake run`.

import command;
import prompt;
import sq.tui;
import std;

int
main()
{
    const auto parser = command::Parser::make();
    if (!parser.has_value())
    {
        std::println(
            std::cerr,
            "{{project_name}}: {}",
            parser.error().what());
        return 1;
    }
    auto terminal = sq::tui::Terminal::open();
    if (!terminal)
    {
        std::println(
            std::cerr,
            "{{project_name}}: {}",
            sq::tui::describe(terminal.error()));
        return 1;
    }
    sq::tui::Screen screen(
        terminal->columns(),
        terminal->rows());
    prompt::State state;
    while (!state.quit)
    {
        prompt::draw(screen, state);
        terminal->show(screen);
        // Wait for something to happen (a negative timeout
        // waits forever).
        const std::optional<sq::tui::Event> event
            = terminal->next(std::chrono::milliseconds{-1});
        if (!event)
        {
            continue;
        }
        if (const auto *key
            = std::get_if<sq::tui::Key>(&*event))
        {
            prompt::step(state, *key, *parser);
        }
        else if (
            const auto *size
            = std::get_if<sq::tui::Resize>(&*event))
        {
            screen.resize(size->columns, size->rows);
        }
    }
    return 0;
}
