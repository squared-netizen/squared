module sq.gui;

import sq.app;
import std;

namespace sq::gui
{

namespace
{

/// The first widget in `actor`, depth first, that is an `Wanted`.
template<class Wanted>
[[nodiscard]] Wanted *first_in( Actor &actor ) noexcept
{
    if( auto *found = actor_cast<Wanted>( &actor ) ) {
        return found;
    }
    auto *group = actor_cast<Group>( &actor );
    for( std::size_t i = 0; group != nullptr && i < group->child_count(); ++i ) {
        if( Wanted *found = first_in<Wanted>( *group->child_at( i ) ) ) {
            return found;
        }
    }
    return nullptr;
}

/// The room between two actions in the row.
constexpr float action_gap = 4.0F;

} // namespace

Sheet::Sheet()
{
    body_ = &static_cast<Table &>( add_actor( std::make_unique<Table>() ) );
    actions_row_ = &static_cast<Table &>( add_actor( std::make_unique<Table>() ) );
}

Sheet::~Sheet()
{
    if( slot_ != nullptr && slot_->sheet_ == this ) {
        slot_->sheet_ = nullptr;
    }
}

Sheet *Sheet::open( std::unique_ptr<Sheet> sheet, Widget &owner, Popups::Closed closed,
                    void *context )
{
    if( !sheet ) {
        return nullptr;
    }
    Popups *popups = popups_of( owner );
    if( popups == nullptr ) {
        return nullptr;
    }
    Sheet *shown = sheet.get();
    if( popups->open( owner, std::move( sheet ), root_bounds( owner ), PopupPlace::sheet, closed,
                      context ) == nullptr ) {
        return nullptr;
    }
    if( TextField *typed = shown->field() ) {
        static_cast<void>( popups->focus( *typed ) );
    }
    return shown;
}

void Sheet::set_title( std::string_view title )
{
    if( title_ == nullptr ) {
        if( title.empty() ) {
            return;
        }
        auto label = std::make_unique<Label>();
        label->set_overflow( TextOverflow::wrap );
        title_ = &static_cast<Label &>( add_actor( std::move( label ) ) );
    }
    title_->set_text( title );
    invalidate_layout();
}

std::string_view Sheet::title() const noexcept
{
    return title_ != nullptr ? std::string_view( title_->text() ) : std::string_view{};
}

Button &Sheet::add_button( std::uint32_t id, std::string_view label, bool stays )
{
    auto button = std::make_unique<Button>( std::string( label ),
                                            [this, id] { static_cast<void>( run( id ) ); } );
    Button &made = *button;
    actions_row_->add( std::move( button ) )
        .fill_x()
        .grow_x()
        .pad( Insets{ .left = action_gap, .right = action_gap } );
    actions_.push_back( { id, &made, stays } );
    invalidate_layout();
    return made;
}

Button &Sheet::add_action( std::uint32_t id, std::string_view label, SheetFlags flags )
{
    return add_button( id, label, flags.stays );
}

Button &Sheet::add_close( std::string_view label )
{
    return add_button( closes, label, false );
}

void Sheet::set_on_run( Ran acted, void *context ) noexcept
{
    ran_ = acted;
    context_ = context;
}

bool Sheet::run( std::uint32_t id )
{
    const auto found = std::ranges::find( actions_, id, &Action::id );
    if( found == actions_.end() || !found->button->enabled() ) {
        return false;
    }
    // The close is asked first and held until the action has been told:
    // the action reads the sheet as it was, a popup it opens stays (it is
    // opened after the close was asked), and the sheet goes after, once.
    // Nothing of the sheet is touched once the hold is let go.
    Popups *popups = popups_of( *this );
    const Ran ran = id != closes ? ran_ : nullptr;
    void *const context = context_;
    const bool stays = found->stays;
    if( popups == nullptr ) {
        if( ran != nullptr ) {
            ran( context, *this, id );
        }
        return true;
    }
    struct Hold
    {
            Popups &popups;
            explicit Hold( Popups &held ) noexcept
                : popups( held )
            {
                popups.hold_closes();
            }
            ~Hold() { popups.release_closes(); }
            Hold( const Hold & ) = delete;
            Hold &operator=( const Hold & ) = delete;
            Hold( Hold && ) = delete;
            Hold &operator=( Hold && ) = delete;
    } hold( *popups );
    if( !stays ) {
        close();
    }
    if( ran != nullptr ) {
        ran( context, *this, id );
    }
    return true;
}

void Sheet::close()
{
    Popups *popups = popups_of( *this );
    if( popups != nullptr && popups->is_open( *this ) ) {
        popups->close( *this );
    }
}

TextField *Sheet::field() noexcept
{
    return first_in<TextField>( *body_ );
}

Button *Sheet::action_at( std::size_t index ) noexcept
{
    return index < actions_.size() ? actions_[index].button : nullptr;
}

// ---- layout and drawing ----------------------------------------------------------------------

Size Sheet::preferred_size( Painter &painter, const Skin &skin ) const
{
    const Size body = body_->preferred_size( painter, skin );
    float width = body.width;
    float height = margin + body.height + margin;
    if( title_ != nullptr && !title_->text().empty() ) {
        const Size title = title_->preferred_size( painter, skin );
        width = std::max( width, title.width );
        height += title.height + title_gap;
    }
    if( !actions_.empty() ) {
        const Size row = actions_row_->preferred_size( painter, skin );
        width = std::max( width, row.width );
        height += row.height + margin;
    }
    return { width + ( 2.0F * margin ), height };
}

float Sheet::height_for_width( Painter &painter, const Skin &skin, float width ) const
{
    // As layout() places them: the body, the title and the actions at the
    // width inside the margins, so wrapped text is as tall as its lines.
    const float inner = std::max( 0.0F, width - ( 2.0F * margin ) );
    float height = margin + body_->height_for_width( painter, skin, inner ) + margin;
    if( title_ != nullptr && !title_->text().empty() ) {
        height += title_->height_for_width( painter, skin, inner ) + title_gap;
    }
    if( !actions_.empty() ) {
        height += actions_row_->preferred_size( painter, skin ).height + margin;
    }
    return height;
}

void Sheet::layout( Painter &painter, const Skin &skin )
{
    const float inner = std::max( 0.0F, width() - ( 2.0F * margin ) );
    float top = margin;
    if( title_ != nullptr ) {
        const bool shown = !title_->text().empty();
        const float high = shown ? title_->height_for_width( painter, skin, inner ) : 0.0F;
        title_->set_bounds( margin, top, inner, high );
        title_->validate_layout( painter, skin );
        top += shown ? high + title_gap : 0.0F;
    }
    float bottom = height() - margin;
    if( !actions_.empty() ) {
        const float high = actions_row_->preferred_size( painter, skin ).height;
        actions_row_->set_bounds( margin, bottom - high, inner, high );
        bottom -= high + margin;
    } else {
        actions_row_->set_bounds( margin, bottom, inner, 0.0F );
    }
    actions_row_->validate_layout( painter, skin );
    // The body has what is left: all of a list's room when the keyboard is up.
    body_->set_bounds( margin, top, inner, std::max( 0.0F, bottom - top ) );
    body_->invalidate_layout(); // what it holds may have changed, its size not
    body_->validate_layout( painter, skin );
}

void Sheet::paint( Painter &painter, const Skin &skin, float x, float y ) const
{
    if( const DrawablePtr &panel = skin.panel_style( "default" ).background ) {
        panel->draw( painter, { x, y, width(), height() } );
    }
}

bool Sheet::pointer_event( const PointerEvent & /*event*/ )
{
    return true;
}

void Sheet::input_capture( InputEvent &event )
{
    if( event.type == InputType::key_down && event.key == app::Key::enter && !event.repeat &&
        !event.modifiers.shift && !event.modifiers.alt && !event.modifiers.meta &&
        !actions_.empty() && actions_.front().button->enabled() ) {
        Actor *target = event.target();
        const bool one_line = actor_cast<TextField>( target ) != nullptr ||
                              actor_cast<NumberField>( target ) != nullptr;
        if( one_line || event.modifiers.control ) {
            event.handle();
            event.stop();
            static_cast<void>( run( actions_.front().id ) );
            return;
        }
    }
    Widget::input_capture( event );
}

SheetSlot::~SheetSlot()
{
    if( sheet_ == nullptr ) {
        return;
    }
    // Let go first: a close the Ui makes later frees a sheet that no longer
    // tells this slot.
    sheet_->slot_ = nullptr;
    Sheet *held = sheet_;
    sheet_ = nullptr;
    if( Popups *popups = owner_ != nullptr ? popups_of( *owner_ ) : nullptr ) {
        popups->close( *held );
    }
}

Sheet *SheetSlot::open( std::unique_ptr<Sheet> sheet, Widget &owner )
{
    close();
    if( !sheet ) {
        return nullptr;
    }
    sheet->slot_ = this;
    owner_ = &owner;
    Sheet *shown = Sheet::open( std::move( sheet ), owner );
    if( shown != nullptr ) {
        sheet_ = shown;
    }
    return shown;
}

void SheetSlot::close()
{
    if( sheet_ == nullptr || owner_ == nullptr ) {
        return;
    }
    if( Popups *popups = popups_of( *owner_ ) ) {
        popups->close( *sheet_ );
    }
}

} // namespace sq::gui
