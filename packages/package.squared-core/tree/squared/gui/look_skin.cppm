export module sq.gui:look_skin;

export import :skin;
export import :tokens;
import sq.graphics;
import std;

export namespace sq::gui
{

/**
 * @brief A skin of another look beside the window's own (1.79.0): what an
 * editor shows an app in when the two look different
 * (`LayoutView::set_skin`). The window's skin (its font and what tokens do
 * not name) with the look's tokens over it, and the look's art in a texture
 * of its own.
 *
 * Make it where there is a graphics context, and tell it when that is made
 * again (`restore`, from `Stage::on_surface`).
 */
class LookSkin final
{
    public:
        LookSkin( const Skin &window, const Tokens &tokens );

        /** @brief Whether its art was made; without it, use the window's skin. */
        [[nodiscard]] bool ok() const noexcept { return art_ != nullptr; }
        [[nodiscard]] const Skin &skin() const noexcept { return skin_; }
        [[nodiscard]] const Tokens &tokens() const noexcept { return tokens_; }

        /** @brief The art again, in a context made again. */
        void restore( graphics::Context &graphics );

    private:
        Skin skin_;
        Tokens tokens_;
        std::unique_ptr<graphics::Texture> art_;
};

} // namespace sq::gui
