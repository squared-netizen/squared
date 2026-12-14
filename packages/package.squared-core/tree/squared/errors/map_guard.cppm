export module sq.errors:map_guard;

import std;

export namespace sq::errors
{

/**
 * @brief Keeps reads of a mapped file from crashing when the file is cut
 * short under the mapping.
 *
 * A mapping outlives the file's size: when another program truncates the
 * file, a read of a page past the new end raises SIGBUS, which ends the app.
 * While a guard watches the mapping, that page is swapped for a page of
 * zeros instead, the read goes on, and `cut_short()` says the bytes are no
 * longer the file's: the owner reads the file again.
 *
 * The guard's SIGBUS handler is installed with the first guard and stays;
 * it hands every other SIGBUS to the handler that was there before it. A
 * crash handler installed later calls `recover_fault` first, so the order
 * they were installed in does not matter (sq.dev's and sq.console's do).
 *
 * At most `most` mappings are watched at once (a fixed table, 1.5 KB, no
 * allocation, since the handler may not allocate). A guard made when the
 * table is full watches nothing: `watching()` says so, and the owner reads
 * the file into memory instead.
 *
 * Under lldb a SIGBUS stops the program first, as any signal does; continue
 * and the guard recovers it. `process handle SIGBUS -s false` stops lldb
 * from stopping.
 */
class MapGuard final
{
    public:
        /// The most mappings watched at once.
        static constexpr std::size_t most = 64;

        /** @brief Watching nothing. */
        MapGuard() noexcept = default;
        /** @brief Watch the mapped bytes `[data, data + size)`. */
        MapGuard( const void *data, std::size_t size ) noexcept;
        ~MapGuard();
        MapGuard( const MapGuard & ) = delete;
        MapGuard &operator=( const MapGuard & ) = delete;
        MapGuard( MapGuard &&other ) noexcept;
        MapGuard &operator=( MapGuard &&other ) noexcept;

        /** @brief Whether a mapping is watched (false when the table was full). */
        [[nodiscard]] bool watching() const noexcept { return slot_ >= 0; }

        /** @brief Whether a read went past the file's end: some bytes read as zeros. */
        [[nodiscard]] bool cut_short() const noexcept;

        /** @brief Stop watching; before the mapping is given back. */
        void reset() noexcept;

    private:
        std::int32_t slot_ = -1;
};

/**
 * @brief For a crash handler, before anything else: whether `signal` was a
 * read past the end of a watched mapping, now reading zeros, so the handler
 * returns and the read goes on. False for anything else: the handler goes on
 * as it would have. `info` is the handler's `siginfo_t *`. Safe in a signal
 * handler: no allocation, no lock, errno kept.
 */
[[nodiscard]] bool recover_fault( int signal, const void *info ) noexcept;

} // namespace sq::errors
