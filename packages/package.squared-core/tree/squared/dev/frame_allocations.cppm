export module sq.dev:frame_allocations;

import std;

export namespace sq::dev
{

/// What one thread's frame cost between frame_begin() and frame_end().
struct FrameAllocations
{
        std::uint64_t count = 0;   ///< Calls to operator new, every form.
        std::uint64_t bytes = 0;   ///< Bytes those calls asked for.
        std::uint64_t scratch = 0; ///< The most of `sq::scratch()` it held, in bytes.
        /// The thread's CPU time from frame_begin() to frame_end(): its work,
        /// not its waits (the driver's, a lock's, a sleep's).
        std::chrono::nanoseconds time{};
};

/**
 * @brief What a frame may cost before a development build says so
 * (docs/plans/frame-memory.md, Sprint 3). Heap allocations have no budget
 * of their own: every one is reported, as before.
 */
struct FrameBudget
{
        /// Of `sq::scratch()`, the most a frame holds at once.
        std::uint64_t scratch = std::uint64_t{ 1 } << 20U;
        /// Of the thread's CPU time from frame_begin() to frame_end(): the
        /// frame's own work (update and render), not a wait for the driver
        /// or the screen. One 60 Hz frame.
        std::chrono::nanoseconds time{ 16'000'000 };
};

/** @brief Change the budget: a game that wants 8 ms, a tool that loads in frames. */
void set_frame_budget( const FrameBudget &budget ) noexcept;

/** @brief The budget frames are held to. */
[[nodiscard]] FrameBudget frame_budget() noexcept;

/**
 * @brief Start counting heap allocations made by the calling thread.
 *
 * Linking this module replaces the global operator new and operator delete
 * with versions that count, then use malloc and free. Only allocations on the
 * thread that called frame_begin(), and only until frame_end(), are counted;
 * a loader or audio thread allocating meanwhile is not. Calling it twice
 * without frame_end() restarts the count.
 */
void frame_begin() noexcept;

/**
 * @brief Stop counting and report what the frame allocated, how much
 * scratch it held and how long it took.
 *
 * When a log sink is open (open_log_sink()), allocating frames are reported
 * through it: the first one at once, then at most one summary line every 120
 * frames, followed by the window's busiest call sites. Frames over the
 * budget (frame_budget()) are reported the same way: the first at once, then
 * a summary line every 120 frames that had any. Each call site is named
 * once, the first time it allocates, as the four innermost frames above
 * operator new, in the `library 0xoffset` form addr2line takes. A frame that
 * allocated nothing is never reported.
 *
 * @return This frame's count; zero when frame_begin() was not called on this
 * thread.
 */
FrameAllocations frame_end() noexcept;

/**
 * @brief Report every frame counted so far through log_line(): one summary
 * line (frames counted, how many allocated, allocations, bytes, the most in
 * one frame); what operator new holds now on every thread (KB and blocks,
 * by the allocator's measure, and the peak); the frames' scratch (the most a
 * frame held, what the calling thread's holds now); the budget and the
 * frames over it; then every site found, as the `site` lines name them.
 *
 * What the Console's `alloc` command runs. Call it on the thread that counts
 * frames. Allocates nothing.
 */
void report_allocations() noexcept;

} // namespace sq::dev
