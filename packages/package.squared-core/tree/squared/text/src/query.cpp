// sq.text's Query (query.cppm says what it reads).

module sq.text;

import std;

namespace sq::text
{

std::vector<std::string> shell_words( std::string_view line, bool *unclosed )
{
    std::vector<std::string> words;
    std::string word;
    bool in_word = false;
    char quote = 0;
    for( std::size_t at = 0; at < line.size(); ++at ) {
        const char c = line[at];
        if( quote == '\'' ) {
            if( c == '\'' ) {
                quote = 0;
            } else {
                word += c;
            }
            continue;
        }
        if( quote == '"' ) {
            if( c == '"' ) {
                quote = 0;
            } else if( c == '\\' && at + 1 < line.size() &&
                       std::string_view( "\"\\$`" ).find( line[at + 1] ) !=
                           std::string_view::npos ) {
                word += line[++at];
            } else {
                word += c;
            }
            continue;
        }
        if( c == ' ' || c == '\t' || c == '\n' ) {
            if( in_word ) {
                words.push_back( std::move( word ) );
                word.clear();
                in_word = false;
            }
            continue;
        }
        in_word = true;
        if( c == '\'' || c == '"' ) {
            quote = c;
        } else if( c == '\\' && at + 1 < line.size() ) {
            word += line[++at];
        } else {
            word += c;
        }
    }
    if( unclosed != nullptr ) {
        *unclosed = quote != 0;
    }
    if( quote != 0 ) {
        return {};
    }
    if( in_word ) {
        words.push_back( std::move( word ) );
    }
    return words;
}

namespace
{

[[nodiscard]] bool blank( std::string_view line ) noexcept
{
    return line.find_first_not_of( " \t\n" ) == std::string_view::npos;
}

} // namespace

Query Query::parse( std::string_view line )
{
    Query query;
    query.line_ = std::string( line );
    if( blank( line ) ) {
        return query;
    }
    query.kind_ = Kind::words;
    // Nearly every line: words, with no quote to read and no command first.
    // Said without splitting it, as one is read at each key typed.
    if( line.find_first_of( "'\"\\" ) == std::string_view::npos ) {
        const std::size_t from = line.find_first_not_of( " \t\n" );
        const std::string_view first =
            line.substr( from, line.find_first_of( " \t\n", from ) - from );
        if( first != "sqedit" && first != "match" ) {
            return query;
        }
    }

    bool unclosed = false;
    std::vector<std::string> args = shell_words( line, &unclosed );
    if( unclosed ) {
        // A quote still open: the line's first words, split at spaces.
        const std::vector<std::string> first =
            shell_words( line.substr( 0, line.find_first_of( "'\"" ) ) );
        const bool starts =
            !first.empty() && ( first.front() == "sqedit" || first.front() == "match" );
        if( starts ) {
            // A pattern being typed: its quote not closed yet.
            query.kind_ = Kind::broken;
            query.problem_ = "a quote is not closed";
        }
        return query; // else words (an apostrophe: "don't")
    }
    // `sqedit` first: a command, and nothing else.
    const bool command = !args.empty() && args.front() == "sqedit";
    if( command ) {
        args.erase( args.begin() );
    }
    const bool match = !args.empty() && args.front() == "match";
    if( !command && !match ) {
        return query; // words
    }
    const auto broken = [&query]( std::string why ) {
        query.kind_ = Kind::broken;
        query.problem_ = std::move( why );
        return query;
    };
    if( !match ) {
        if( args.empty() ) {
            return broken( "sqedit: a search takes match PATTERN" );
        }
        return broken(
            std::format( "sqedit: a search takes match PATTERN, not {}", args.front() ) );
    }

    // match [options] PATTERN, as sqedit parses it.
    bool literal = false;
    bool whole = false;
    std::optional<std::string> source;
    std::size_t extra = 0;
    bool options = true;
    for( std::size_t at = 1; at < args.size(); ++at ) {
        const std::string &a = args[at];
        if( options && a == "--" ) {
            options = false;
            continue;
        }
        if( options && a.size() >= 2 && a[0] == '-' && a[1] != '-' ) {
            for( const char c : std::string_view( a ).substr( 1 ) ) {
                switch( c ) {
                    case 'v':
                        query.invert_ = true;
                        break;
                    case 'x':
                        whole = true;
                        break;
                    case 'F':
                        literal = true;
                        break;
                    case 'o':
                    case 'c':
                    case 'q':
                    case 'n':
                        break; // how sqedit prints: a search shows what it finds
                    default:
                        if( command ) {
                            return broken(
                                std::format( "sqedit: match: no option -{} in a search", c ) );
                        }
                        return query; // words
                }
            }
            continue;
        }
        if( options && a.size() > 2 && a[0] == '-' && a[1] == '-' ) {
            if( command ) {
                return broken( std::format( "sqedit: match: no option {} in a search", a ) );
            }
            return query;
        }
        if( !source ) {
            source = a;
        } else {
            ++extra;
        }
    }
    if( !source ) {
        if( command ) {
            return broken( "sqedit: match needs a PATTERN" );
        }
        return query; // `match` alone: the word
    }
    if( extra > 0 ) {
        if( command ) {
            return broken( "sqedit: match: a search takes one PATTERN, no files" );
        }
        return query;
    }
    if( literal ) {
        query.pattern_ = Pattern::literal( *source, { .to_end = whole } );
    } else {
        auto compiled = Pattern::compile( *source, {}, { .to_end = whole } );
        if( !compiled.has_value() ) {
            const PatternPlace at = pattern_place( compiled.error(), *source );
            std::string why =
                std::format( "pattern:{}:{}: {}", at.line, at.column, compiled.error().what() );
            if( command ) {
                return broken( std::move( why ) );
            }
            query.invert_ = false;
            query.problem_ = "read as words (" + why + ")";
            return query;
        }
        query.pattern_ = std::move( *compiled );
    }
    query.whole_ = whole;
    query.kind_ = Kind::pattern;
    return query;
}

bool Query::matches( std::span<const std::string_view> texts ) const
{
    switch( kind_ ) {
        case Kind::everything:
            return true;
        case Kind::broken:
            return false;
        case Kind::words:
            return words_match( line_, texts );
        case Kind::pattern:
            break;
    }
    if( !pattern_.has_value() ) {
        return false;
    }
    bool found = false;
    for( const std::string_view text : texts ) {
        // -x: from the text's start to its end, as sqedit's -x; else anywhere.
        auto hit = whole_ ? pattern_->match( text, 0, { .steps = steps_per_text } )
                          : pattern_->find( text, 0, { .steps = steps_per_text } );
        if( hit.has_value() && hit->has_value() ) {
            found = true;
            break;
        }
    }
    return found != invert_;
}

} // namespace sq::text
