export module sq.memory:scratch;

export import :arena;
import std;

export namespace sq
{

/**
 * @brief The calling thread's scratch: memory for what this turn makes and
 * then forgets. On the UI thread a turn is a frame: from the start of
 * `App::update` to the start of the next, its input, layout and paint
 * included. On the model's thread it is a turn of the model (each
 * `receive`, `tick` and `due` in one). squared takes it all back when the
 * next turn starts, so nothing pushed here is freed by hand.
 *
 * What goes here is what one turn needs and the next does not: a
 * widget's working sizes while it lays out, a line of text being cut or
 * formatted, a list being gathered to send. What must last longer is kept
 * in the object's own members, as before.
 *
 * @code
 * std::string_view line = sq::scratch().format( "{} kg", grams / 1000 );
 * telegraph.send( keys::weight, line ); // copied by the send
 * @endcode
 *
 * For the UI thread and the model's. A thread of an app's own has
 * scratch while a `ScratchThread` it made lives, and calls
 * `reset_scratch()` at each of its turns; otherwise it owns an `Arena`.
 * Reaching it costs a comparison, and one more for each such thread that
 * runs (no `thread_local`: at Android API 28 that is a call each use).
 */
[[nodiscard]] Arena &scratch() noexcept;

/**
 * @brief Take back everything `scratch()` handed out on this thread. squared
 * calls it at the start of each frame and each model turn; a thread with a
 * `ScratchThread` calls it at each of its own.
 *
 * Gives the pages past one step back first if `trim_scratch()` asked since.
 */
void reset_scratch() noexcept;

/**
 * @brief Ask every thread's scratch to give its pages back (but one step) at
 * its next `reset_scratch()`: memory is short, or the app went to the
 * background. Any thread. `App` calls it at both.
 */
void trim_scratch() noexcept;

/** @brief How many threads of their own may have scratch at once (`ScratchThread`). */
inline constexpr std::size_t scratch_threads = 24;

/**
 * @brief Scratch of its own for the thread that makes it, for as long as it
 * lives: `scratch()` there is its own, and its pages go back to the system
 * when it ends. The model's runner makes one on the model's thread.
 *
 * Made on the thread it is for, and ended there. False from `claimed()`, and
 * the UI's scratch used instead (which a debug build stops at), when
 * `scratch_threads` already have one.
 */
class ScratchThread final
{
    public:
        ScratchThread() noexcept;
        ~ScratchThread();
        ScratchThread( const ScratchThread & ) = delete;
        ScratchThread &operator=( const ScratchThread & ) = delete;
        ScratchThread( ScratchThread && ) = delete;
        ScratchThread &operator=( ScratchThread && ) = delete;

        [[nodiscard]] bool claimed() const noexcept { return slot_ < scratch_threads; }

    private:
        std::size_t slot_ = scratch_threads;
};

} // namespace sq
