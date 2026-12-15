// sq.text's changes: planned by line and over the whole text, made only over
// the text they were planned for, all or none.

#include <cstdio>

import std;
import sq.text;

namespace
{

int failures = 0;

void check( bool ok, std::string_view what )
{
    if( !ok ) {
        ++failures;
        std::fprintf( stderr, "FAIL %.*s\n", static_cast<int>( what.size() ), what.data() );
    }
}

} // namespace

int main()
{
    using namespace sq::text;
    const std::string text = "a = 1\nbb = 22\n";
    const auto pattern = Pattern::compile( "{:k: %a+ :} ' = ' {:v: %d+ :}" );
    const auto with = Replacement::compile( "{v}: {k}" );
    check( pattern.has_value() && with.has_value(), "the pattern and replacement read" );

    auto planned = plan_changes( text, *pattern, *with );
    check( planned.has_value() && planned->size() == 2, "plan: one change a line" );
    if( planned.has_value() && planned->size() == 2 ) {
        check( ( *planned )[1].begin == 6 && ( *planned )[1].end == 13 &&
                   ( *planned )[1].text == "22: bb",
               "plan: the second line's change, at its byte in the text" );
        auto made = apply_changes( text, stamp_of( text ), *planned );
        check( made.has_value() && *made == "1: a\n22: bb\n", "apply: every change made" );

        const std::string moved = "a = 1\nbb = 23\n";
        auto refused = apply_changes( moved, stamp_of( text ), *planned );
        check( !refused.has_value() && refused.error().code == ChangeErrorCode::Changed,
               "apply: a text that moved on is refused" );

        std::vector<TextChange> crossed = *planned;
        std::ranges::reverse( crossed );
        auto out_of_order = apply_changes( text, stamp_of( text ), crossed );
        check( !out_of_order.has_value() &&
                   out_of_order.error().code == ChangeErrorCode::Overlapping,
               "apply: changes out of order are refused" );

        std::vector<TextChange> past = { { .begin = 10, .end = 99, .text = "x" } };
        auto long_one = apply_changes( text, stamp_of( text ), past );
        check( !long_one.has_value() && long_one.error().code == ChangeErrorCode::OutOfRange &&
                   long_one.error().at == 10,
               "apply: a change past the end is refused, where" );
    }

    // By line, a match cannot take a newline; over the whole text it can.
    const auto across = Pattern::compile( "'1' %nl 'b'" );
    const auto x = Replacement::compile( "X" );
    auto by_line = plan_changes( text, *across, *x );
    check( by_line.has_value() && by_line->empty(), "plan by line: no match across lines" );
    auto whole = plan_changes( text, *across, *x, { .whole = true } );
    check( whole.has_value() && whole->size() == 1 && ( *whole )[0].begin == 4 &&
               ( *whole )[0].end == 7,
           "plan over the whole text: a match across lines" );

    // Empty matches insert nothing; a replacement's error is the error.
    auto empty = plan_changes( "abc", *Pattern::compile( "'x'?" ), *x );
    check( empty.has_value() && empty->empty(), "plan: empty matches skipped" );
    auto bad = plan_changes( "abc", *Pattern::compile( "%a" ), *Replacement::compile( "{1}" ) );
    check( !bad.has_value() && bad.error().code == PatternErrorCode::NoSuchCaptureNumber,
           "plan: a capture the match lacks is the error" );

    check( stamp_of( "" ).size == 0 && stamp_of( "a" ) != stamp_of( "b" ), "stamp: size and hash" );

    if( failures == 0 ) {
        std::puts( "change_test: ok" );
    }
    return failures == 0 ? 0 : 1;
}
