// sq.gui's SearchBar (search_bar.cppm says what it is).

module sq.gui;

import sq.text;
import std;

namespace sq::gui
{

namespace
{

[[nodiscard]] std::unique_ptr<Widget> as_widget( std::unique_ptr<Actor> actor ) noexcept
{
    return std::unique_ptr<Widget>( static_cast<Widget *>( actor.release() ) );
}

} // namespace

SearchBar::SearchBar()
{
    auto column = std::make_unique<LinearLayout>( Direction::vertical );
    column->set_padding( 0.0F );
    column->set_spacing( 2.0F );
    column_ = column.get();

    auto row = std::make_unique<LinearLayout>( Direction::horizontal );
    row->set_padding( 0.0F );
    row->set_spacing( 6.0F );
    row_ = row.get();
    auto field = std::make_unique<TextField>();
    field_ = field.get();
    static_cast<void>( row->add( std::move( field ), 1.0F ) );
    auto clear = std::make_unique<Button>( "\u2715" ); // a cross
    clear->set_on_click( [this] { static_cast<void>( this->clear_search() ); } );
    static_cast<void>( row->add( std::move( clear ) ) );
    static_cast<void>( column->add( std::move( row ) ) );

    auto line = std::make_unique<Label>();
    line->set_muted( true );
    line->set_overflow( TextOverflow::ellipsis );
    line_ = line.get();
    static_cast<void>( column->add( std::move( line ) ) );
    static_cast<void>( add_actor( std::move( column ) ) );
    say();
}

SearchBar::~SearchBar() = default;

void SearchBar::set_leading( std::unique_ptr<Widget> widget )
{
    // The row again: the leading widget, the field, the cross.
    std::vector<std::unique_ptr<Widget>> kept;
    while( row_->child_count() > 0 ) {
        Actor &first = *row_->child_at( 0 );
        std::unique_ptr<Widget> taken = as_widget( row_->remove_actor( first ) );
        if( taken.get() != leading_ ) {
            kept.push_back( std::move( taken ) );
        }
    }
    leading_ = widget.get();
    if( widget ) {
        static_cast<void>( row_->add( std::move( widget ) ) );
    }
    for( std::unique_ptr<Widget> &child : kept ) {
        const bool is_field = child.get() == field_;
        static_cast<void>( row_->add( std::move( child ), is_field ? 1.0F : 0.0F ) );
    }
    invalidate_layout();
}

const std::string &SearchBar::text() const noexcept
{
    return field_->text();
}

void SearchBar::set_text( std::string_view line )
{
    field_->set_text( line );
    request_frame();
}

bool SearchBar::clear_search()
{
    if( field_->text().empty() ) {
        return false;
    }
    field_->set_text( "" );
    request_frame(); // told at the next frame, never inside the press
    return true;
}

void SearchBar::set_found( std::size_t count )
{
    found_ = count;
    say();
}

void SearchBar::set_hint( std::string hint )
{
    hint_ = std::move( hint );
    say();
}

void SearchBar::set_scope( std::string scope )
{
    scope_ = std::move( scope );
    say();
}

const std::string &SearchBar::said() const noexcept
{
    return line_->text();
}

void SearchBar::say()
{
    std::string line;
    if( query_.empty() ) {
        line = hint_.empty() ? std::string( default_hint ) : hint_;
    } else if( query_.kind() == text::Query::Kind::broken ) {
        line = query_.problem();
    } else {
        if( found_.has_value() ) {
            line = *found_ == 0 ? std::string( "nothing matches" )
                                : std::format( "{} found", *found_ );
        }
        if( !scope_.empty() ) {
            line += line.empty() ? scope_ : " " + scope_;
        }
        if( !query_.problem().empty() ) {
            line += line.empty() ? query_.problem() : "; " + query_.problem();
        }
    }
    if( line != line_->text() ) {
        line_->set_text( std::move( line ) );
    }
}

bool SearchBar::read()
{
    // A compare, nothing allocated, until what is typed changes.
    if( field_->text() == query_.line() ) {
        return false;
    }
    query_ = text::Query::parse( field_->text() );
    found_.reset();
    say();
    if( on_change_ != nullptr ) {
        on_change_( on_change_context_, *this );
    }
    return true;
}

Size SearchBar::preferred_size( Painter &painter, const Skin &skin ) const
{
    return column_->preferred_size( painter, skin );
}

Size SearchBar::minimum_size( Painter &painter, const Skin &skin ) const
{
    return column_->minimum_size( painter, skin );
}

void SearchBar::layout( Painter &painter, const Skin &skin )
{
    column_->set_bounds( 0.0F, 0.0F, width(), height() );
    column_->validate_layout( painter, skin );
}

void SearchBar::act( double delta_seconds )
{
    Widget::act( delta_seconds );
    static_cast<void>( read() );
}

} // namespace sq::gui
