export module sq.console:renderer;

export import :console;
export import :src.frame;
export import :src.quad;
import sq.graphics;
import std;

export namespace sq::console
{

/**
 * @brief Draws a Console with sq.graphics: one 8 KB font texture and one
 * sprite batch of 128 characters (16 KB), refilled as often as a frame needs.
 *
 * Built with every graphics backend: it is a SpriteBatch drawing 8x8 glyphs
 * from one Alpha8 texture, so whatever draws sprites draws the console.
 * Everything it needs is made in create(), with the graphics Context ready to
 * draw; draw() allocates nothing. It draws with blending on and no clip, as
 * the sprite batch does.
 *
 * ```cpp
 * sq::console::Renderer renderer;
 * if( !renderer.create() ) { ... }                    // once the Context is ready
 * renderer.draw( console, frame, pixel_width, pixel_height ); // after the app's frame
 * ```
 *
 * When the Context is lost with its objects, call invalidate() and then
 * create() again; destroy() releases them while the Context is ready.
 */
class Renderer final
{
    public:
        /** @brief Characters (sprites) in one batch; a frame with more draws more than once. */
        static constexpr std::size_t batch_quads = 128;

        Renderer() noexcept = default;
        ~Renderer();

        Renderer( const Renderer & ) = delete;
        Renderer &operator=( const Renderer & ) = delete;
        Renderer( Renderer && ) = delete;
        Renderer &operator=( Renderer && ) = delete;

        /**
         * @brief Make the batch and upload the font. Needs the Context ready to
         * draw. False if either failed; nothing is left behind.
         */
        [[nodiscard]] bool create() noexcept;

        /**
         * @brief Draw `console` into `frame`; the viewport is `width` by `height`
         * pixels. Does nothing until create() has succeeded.
         */
        void draw( const Console &console, const Frame &frame, int width, int height ) noexcept;

        /** @brief The Context has gone with its objects: forget them without deleting. */
        void invalidate() noexcept;

        /** @brief Release the batch and the font. The Context must be ready to draw. */
        void destroy() noexcept;

        [[nodiscard]] bool valid() const noexcept { return batch_.valid() && atlas_.valid(); }

    private:
        sq::graphics::SpriteBatch batch_;
        sq::graphics::Texture atlas_;
};

/**
 * @brief Add the `gl` command: the driver's vendor, renderer, version and
 * shading language, and the limits that decide what a program can draw
 * (texture and renderbuffer size, viewport, vertex attributes, texture
 * units), plus the extension count, where it must run where the context
 * is current, as commands typed into the Console do. With another backend
 * (vulkan, null) `gl` says the build does not draw with OpenGL ES.
 */
[[nodiscard]] Commands::AddResult add_gl_command( Console &console ) noexcept;

} // namespace sq::console
