export module sq.graphics:context;

export import :color;
export import :src.context_config;
import std;

export namespace sq::graphics
{

/**
 * @brief Own the native window and rendering context selected at link time.
 *
 * The generated platform layer owns this object. Application rendering code
 * receives higher-level graphics objects and does not present the window
 * directly.
 */
class Context final
{
    public:
        Context() noexcept = default;
        Context( const Context & ) = delete;
        Context &operator=( const Context & ) = delete;
        Context( Context && ) = delete;
        Context &operator=( Context && ) = delete;
        ~Context();

        /**
     * @brief Adopt or create a window and get it ready to draw.
     *
     * @param config Native window handle, or the size and title for a backend
     * that creates its own.
     * @return `true` when the window is ready to draw.
     */
        [[nodiscard]] bool create( const ContextConfig &config ) noexcept;

        /** @brief Destroy the context and window. */
        void destroy() noexcept;

        /**
     * @brief Release the native rendering context while retaining the window.
     *
     * Callers may release GPU objects before this call, while drawing is
     * still possible. On Android this is driven by the platform layer losing the
     * surface, not by application code.
     */
        void suspend() noexcept;

        /**
     * @brief Create a new rendering context for the retained window.
     *
     * A successful restoration advances `generation()`. Applications then
     * receive `surface_created()` and restore their GPU objects.
     *
     * @return `true` when a usable context was activated.
     */
        [[nodiscard]] bool resume() noexcept;

        /**
     * @brief Adopt a new native window before the next resume().
     * @param native_window Handle the platform layer received, or null.
     * @note Android destroys the window on backgrounding and hands back a
     * different one, so suspend() and resume() are not enough on their own:
     * the platform layer calls this between them. A backend with no such
     * concept ignores it.
     */
        void set_native_window( void *native_window ) noexcept;

        /** @brief Refresh drawable dimensions and the backend viewport. */
        void refresh_viewport() noexcept;

        /**
     * @brief Clear the active color buffer.
     * @param color Fill color for the clear.
     */
        void clear( Color color ) noexcept;

        /**
     * @brief Clear one area of the color buffer, the rest left as it is.
     * @param x, y Its top left, in pixels from the window's top left.
     */
        void clear_area( Color color, int x, int y, int width, int height ) noexcept;

        /**
     * @brief What was drawn this frame, read back: an area's pixels into
     * `rgba`, four bytes each, its top row first (1.79.0). It waits for the
     * GPU, so it is for a picture, never for each frame.
     * @param x, y Its top left, in pixels from the window's top left.
     * @return False when the area leaves the window, `rgba` is not its size,
     * or the backend cannot (only gles can).
     */
        [[nodiscard]] bool read_pixels( int x, int y, int width, int height,
                                        std::span<std::uint8_t> rgba ) const noexcept;

        /**
     * @brief How many frames old the buffer about to be drawn is: 1 for the
     * last frame's, 2 for the one before, 0 when it is unknown (draw all of
     * it). Ask before drawing anything this frame.
     */
        [[nodiscard]] int buffer_age() const noexcept;

        /**
     * @brief The area that changed this frame, in pixels from the window's
     * top left: the next present() tells the compositor only that much, where
     * the backend can. A width of 0 says the whole window.
     */
        void set_damage( int x, int y, int width, int height ) noexcept;

        /**
     * @brief Present the completed frame.
     * @return `false` when the surface was lost and the frame did not reach
     * the display. Stop drawing and wait for the platform layer to resume;
     * `generation()` tells you whether GPU objects have to be rebuilt.
     * @note The return value is the only notice some devices give that the
     * surface has gone, which is why it is [[nodiscard]]. Discarding it shows
     * up as an application frozen on its last frame after a phone call.
     */
        [[nodiscard]] bool present() noexcept;

        /**
     * @brief Return whether a usable context exists.
     * @return `true` after `create()` or a successful `resume()`.
     */
        [[nodiscard]] bool valid() const noexcept;

        /**
     * @brief Return the current framebuffer width in pixels.
     * @return Physical pixel width of the active drawable.
     */
        [[nodiscard]] int pixel_width() const noexcept;

        /**
     * @brief Return the current framebuffer height in pixels.
     * @return Physical pixel height of the active drawable.
     */
        [[nodiscard]] int pixel_height() const noexcept;

        /**
     * @brief Monotonic identity of the current native rendering context.
     * @return Generation counter advanced by every successful activation.
     */
        [[nodiscard]] std::uint64_t generation() const noexcept;

        /**
     * @brief Return whether the GPU objects an application owns are still
     * valid.
     *
     * @return `false` only when objects that existed before have been lost and
     * must be rebuilt.
     *
     * @note This answers the question a caller actually asks - "do I need to
     * rebuild?" - rather than "did a resume preserve anything". The two differ
     * exactly once, at the first `create()`: there was no previous context, so
     * nothing was lost, and this returns `true`. Reporting `false` there made
     * every application reload its assets before drawing its first frame.
     */
        [[nodiscard]] bool resources_preserved() const noexcept;

        /**
     * @brief Which native context this one holds, process-wide: a new number
     * each time any Context makes a native context (create(), or a resume()
     * that had to make one), 0 before it has one.
     *
     * @note resources_preserved() speaks for this Context's own objects. An
     * object that outlives the Context (Android makes a new activity, and so a
     * new Context, while the process and its statics live on) asks this: its
     * GPU name is good only in the context of the serial it was made under.
     */
        [[nodiscard]] std::uint64_t serial() const noexcept;

        /** @brief The serial of the native context made last in this process: the one an upload now goes into. */
        [[nodiscard]] static std::uint64_t latest_serial() noexcept;

    private:
        /** @brief A serial for a native context just made: latest_serial() from now on. */
        [[nodiscard]] static std::uint64_t next_serial() noexcept;

        void *window_{ nullptr };
        void *native_context_{ nullptr };
        int pixel_width_{ 0 };
        int pixel_height_{ 0 };
        std::uint64_t generation_{ 0 };
        std::uint64_t serial_{ 0 };
        bool resources_preserved_{ false };
};

} // namespace sq::graphics
