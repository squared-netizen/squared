module sq.gui;

import std;

namespace sq::gui
{

RadioGroup::RadioGroup( std::vector<std::string> items, std::size_t selected )
    : items_( std::move( items ) )
    , selected_( selected < items_.size() ? selected : none )
{
    flow_ = &static_cast<Flow &>( add_actor( std::make_unique<Flow>( Flow::Direction::column ) ) );
    build();
}

void RadioGroup::build()
{
    flow_->clear();
    buttons_.clear();
    buttons_.reserve( items_.size() );
    for( std::size_t i = 0; i < items_.size(); ++i ) {
        auto button = std::make_unique<RadioButton>( items_[i], i == selected_ );
        button->set_on_change( [this, i]( bool on ) { tapped( i, on ); } );
        buttons_.push_back( button.get() );
        static_cast<void>( flow_->add( std::move( button ) ) );
    }
    invalidate_layout();
}

void RadioGroup::set_items( std::vector<std::string> items )
{
    items_ = std::move( items );
    if( selected_ >= items_.size() ) {
        selected_ = none;
    }
    build();
}

void RadioGroup::show()
{
    showing_ = true;
    for( std::size_t i = 0; i < buttons_.size(); ++i ) {
        buttons_[i]->set_checked( i == selected_ );
    }
    showing_ = false;
}

void RadioGroup::tapped( std::size_t index, bool on )
{
    if( showing_ ) {
        return;
    }
    if( !on ) {
        show(); // the one chosen stays chosen
        return;
    }
    set_selected( index );
}

void RadioGroup::set_selected( std::size_t index )
{
    const std::size_t to = index < items_.size() ? index : none;
    const bool changed = to != selected_;
    selected_ = to;
    show();
    if( changed && callback_ != nullptr ) {
        callback_( context_, *this, selected_ );
    }
}

void RadioGroup::set_across( bool across )
{
    flow_->set_direction( across ? Flow::Direction::row : Flow::Direction::column );
    invalidate_layout();
}

bool RadioGroup::across() const noexcept
{
    return flow_->direction() == Flow::Direction::row;
}

Size RadioGroup::minimum_size( Painter &painter, const Skin &skin ) const
{
    return flow_->minimum_size( painter, skin );
}

Size RadioGroup::preferred_size( Painter &painter, const Skin &skin ) const
{
    return flow_->preferred_size( painter, skin );
}

float RadioGroup::height_for_width( Painter &painter, const Skin &skin, float width ) const
{
    return flow_->height_for_width( painter, skin, width );
}

void RadioGroup::layout( Painter &painter, const Skin &skin )
{
    flow_->set_bounds( 0.0F, 0.0F, width(), height() );
    flow_->validate_layout( painter, skin );
}

} // namespace sq::gui
