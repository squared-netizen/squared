module sq.gui;

namespace sq::gui
{

Space::Space( Size size ) noexcept
    : size_( size )
{
    set_touchable( false );
}

Size Space::preferred_size( Painter &, const Skin & ) const
{
    return size_;
}

void Space::paint( Painter &, const Skin &, float, float ) const
{}

} // namespace sq::gui
