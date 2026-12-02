export module sq.app:src.system_gesture_service;

import std;

export namespace sq::app
{

/** @brief A rectangle of the window, in pixels from its top left. */
struct PixelRect final
{
        std::int16_t left{ 0 };
        std::int16_t top{ 0 };
        std::int16_t width{ 0 };
        std::int16_t height{ 0 };

        [[nodiscard]] friend constexpr bool operator==( const PixelRect &,
                                                        const PixelRect & ) noexcept = default;
};

/**
 * @brief The platform's system gestures, where the application asks them to
 * stand aside: on Android 10 and later, the back gesture's edges
 * (`View.setSystemGestureExclusionRects`). A drawer's tag sits on an edge,
 * and a pull on it would be taken for "back" without this.
 *
 * Implemented by the platform adapter; an application gets it through
 * Application::set_system_gesture_service (a squared App passes it to its
 * Stage, which tells it each drawer tag's touch area). Android honours 200 dp
 * of each edge at most. Called on the application thread.
 */
class SystemGestureService
{
    public:
        virtual ~SystemGestureService() = default;

        /** @brief These, and only these, are the application's: the previous ones are let go. */
        virtual void exclude_gestures( std::span<const PixelRect> rects ) noexcept = 0;
};

} // namespace sq::app
