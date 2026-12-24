export module sq.gui:margin_container;

export import :src.insets;
export import :src.size;
export import :widget;
import std;

export namespace sq::gui
{

class Painter;
class Skin;

/** @brief Container adding fixed insets around one child. */
class MarginContainer final : public Widget
{
    public:
        /**
     * @brief Construct a margin container.
     * @param margin Insets in logical units; non-negative.
     */
        explicit MarginContainer( Insets margin = {} ) noexcept;

        /**
     * @brief Set the single wrapped child.
     * @param content Widget to adopt; ownership transfers to the container.
     * @return Reference to the adopted content widget.
     */
        Widget &set_content( std::unique_ptr<Widget> content );

        /**
     * @brief Report the content size plus margins.
     * @param painter Active painter used for measurement.
     * @param skin Skin forwarded to the content widget.
     * @return Preferred extent in logical units.
     */
        [[nodiscard]] Size preferred_size( Painter &painter, const Skin &skin ) const override;
        /** @brief Its content's at the width inside the margins, and the margins. */
        [[nodiscard]] float height_for_width( Painter &painter, const Skin &skin,
                                              float width ) const override;

        /**
     * @brief Position the content inside the margin insets.
     * @note Parameters match Widget::layout: an active painter and the skin
     * providing style values.
     */
        void layout( Painter &, const Skin & ) override;

    protected:
        /// A child taken out by Group::remove_actor or clear(): its place here goes too.
        void subtree_leaving( const Actor &subtree ) noexcept override;

    private:
        Insets margin_;
        Widget *content_{ nullptr };
};

} // namespace sq::gui
