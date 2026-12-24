// sq.settings' plugin health (plugin_health.cppm says what it is).

module sq.settings;

import std;
import sq.gui;
import sq.tool;

namespace sq
{

namespace
{

[[nodiscard]] std::string_view level_word( tool::HealthLevel level ) noexcept
{
    switch( level ) {
        case tool::HealthLevel::ok:
            return "OK";
        case tool::HealthLevel::warn:
            return "Warning";
        case tool::HealthLevel::error:
            return "Error";
        case tool::HealthLevel::info:
            break;
    }
    return "Note";
}

} // namespace

std::string health_text( const PluginHealth &health )
{
    std::string out;
    const auto line = [&out]( std::string_view text ) {
        out += out.empty() ? "" : "\n";
        out += text;
    };
    if( !health.program.empty() ) {
        if( !health.program_found ) {
            line( std::format( "Error: its program, {}, is not installed.", health.program ) );
        } else if( health.version.empty() ) {
            line( std::format( "Program: {}.", health.program ) );
        } else if( !health.versions.empty() &&
                   !tool::version_in( health.version, health.versions ) ) {
            line( std::format( "Warning: {} {} is installed; this plugin was made for {}.",
                               health.program, health.version, health.versions ) );
        } else {
            line( std::format( "Program: {} {}.", health.program, health.version ) );
        }
    }
    if( !health.library.empty() ) {
        switch( health.library_state ) {
            case LibraryState::loaded:
                line( std::format( "Library: {}, loaded.", health.library ) );
                break;
            case LibraryState::off:
                line( std::format( "Warning: its library, {}, is off.", health.library ) );
                break;
            case LibraryState::not_loaded:
            case LibraryState::none:
                line( std::format( "Error: its library, {}, is not loaded.", health.library ) );
                break;
        }
        if( !health.library_note.empty() ) {
            line( "  " + health.library_note );
        }
    }
    line( health.key.empty()
              ? std::string( "Key: not signed." )
              : std::format( "Key: {}, from {}.", health.key,
                             health.repo.empty() ? std::string( "no repo" ) : health.repo ) );
    if( !health.failure.empty() ) {
        line( std::format( "Error: {}", health.failure ) );
    } else if( !health.answered && !health.program.empty() && health.program_found ) {
        line( "Asking..." );
    } else if( health.answered && health.lines.empty() ) {
        line( "OK: it found nothing wrong." );
    }
    for( const tool::HealthLine &one : health.lines ) {
        line( std::format( "{}: {}", level_word( one.level ), one.text ) );
        if( !one.advice.empty() ) {
            line( "  " + one.advice );
        }
    }
    return out;
}

std::unique_ptr<gui::Widget> make_health_view( std::span<const PluginHealth> all )
{
    auto view = std::make_unique<gui::Table>();
    if( all.empty() ) {
        view->add( std::make_unique<gui::Label>( "No plugins." ) ).fill_x().grow_x().pad( 4.0F );
        return view;
    }
    for( const PluginHealth &health : all ) {
        view->add( std::make_unique<gui::Label>( health.title ) ).fill_x().grow_x().pad( 4.0F );
        view->row();
        // One block to read, select and copy (the text selection rule).
        view->add( std::make_unique<gui::SelectableText>( health_text( health ) ) )
            .fill_x()
            .grow_x()
            .pad( 4.0F );
        view->row();
    }
    return view;
}

} // namespace sq
