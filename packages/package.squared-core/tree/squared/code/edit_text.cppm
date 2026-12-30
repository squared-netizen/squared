export module sq.code:edit_text;

export import :mapped_text;
import sq.function;
import sq.gui;
import std;

export namespace sq::code
{

/** @brief Text from `from` up to `to` replaced by `text`, the positions as before any edit. */
struct TextEdit
{
        gui::TextPosition from;
        gui::TextPosition to;
        std::string text;
};

/**
 * @brief A file's lines, edited: the file mapped (MappedText) and the lines
 * edited laid over it, so a file of any size opens at once and an edit
 * costs what the lines it touches do, not the file.
 *
 * The text is a run of segments, each some of the file's lines in order or
 * some lines typed; an edit replaces the lines it touches with new ones
 * (kept, with the file's, until it is closed). A line is found by a binary
 * search of the segments' ends. Undo and redo step through edits as
 * TextBuffer's do. Edits wait for the file's lines all to be found
 * (`ready`): a file a second's walk long.
 *
 * `save` writes the text beside the file, flushes it to the disk, and
 * renames it over it, so the mapping (the old file, now unlinked) stays
 * good, and a crash or a power cut leaves the old file or the new, never
 * half of one. The file keeps its permissions (a script stays executable),
 * and a symbolic link stays a link: its target is written. A file with more
 * than one hard link is written in place from the copy beside it, so every
 * name keeps it (not all at once: a crash midway leaves the copy). Once
 * saved, the text reads from what was written: the typed lines and the old
 * file are let go of, and undo keeps its steps. Lines are written with the
 * ending the file's first line had ("\r\n" or "\n"). A file cut short on
 * the disk while open (`file().cut_short()`) is not saved: its unedited
 * lines read as zeros; reload it first.
 *
 * UI thread only (the MappedText's own thread aside).
 */
class EditText final : public gui::TextModel
{
    public:
        /** @brief Nothing: one empty line, ready. */
        EditText();
        /** @brief `file`'s lines, to edit once they are all found. */
        explicit EditText( std::unique_ptr<MappedText> file );

        [[nodiscard]] std::size_t line_count() const noexcept override;
        [[nodiscard]] std::string_view line( std::size_t index ) const noexcept override;
        [[nodiscard]] std::uint64_t version() const noexcept override;
        /** @brief Known for the last `recent_edits` edits (a view's colours kept above them). */
        [[nodiscard]] std::size_t unchanged_lines( std::uint64_t since ) const noexcept override;

        /** @brief Every line of the file found: it can be edited. */
        [[nodiscard]] bool ready() const noexcept;
        /** @brief The file under it (its size, how far it is found). */
        [[nodiscard]] const MappedText &file() const noexcept { return *file_; }

        /**
         * @brief `text` put in at `at` (kept inside the text); where it ends.
         * One undo step, but typing on from where the last insert ended
         * (one line, a word at a time: a space starts the next) adds to it.
         */
        gui::TextPosition insert( gui::TextPosition at, std::string_view text );
        /**
         * @brief From `from` up to `to` (either order) taken out. One undo
         * step, but erasing on back from where the last erase began (one
         * line, as Backspace does) adds to it.
         */
        void erase( gui::TextPosition from, gui::TextPosition to );
        /**
         * @brief From `from` up to `to` (either order) taken out and `text`
         * put in its place, as one undo step (typing over a selection);
         * where it ends. Typing on from there adds to the step.
         */
        gui::TextPosition replace_range( gui::TextPosition from, gui::TextPosition to,
                                         std::string_view text );
        /**
         * @brief Edits that do not overlap (a formatter's, a rename's), all
         * made as one undo step; where the last ends. None when there are
         * none or two overlap: nothing is changed then.
         */
        std::optional<gui::TextPosition> replace_all( std::span<const TextEdit> edits );
        /** @brief From `from` up to `to` (either order), lines joined by '\n'. */
        [[nodiscard]] std::string range( gui::TextPosition from, gui::TextPosition to ) const;
        [[nodiscard]] gui::TextPosition clamp( gui::TextPosition at ) const noexcept;

        std::optional<gui::TextPosition> undo();
        std::optional<gui::TextPosition> redo();
        [[nodiscard]] bool can_undo() const noexcept { return !undo_.empty(); }
        [[nodiscard]] bool can_redo() const noexcept { return !redo_.empty(); }

        /// An edit made (typed, erased, undone, redone): the text from `from`
        /// up to `to`, as it was, became `text`. What a language server is told.
        using Edited = sq::Callback<void( gui::TextPosition from, gui::TextPosition to,
                                          std::string_view text )>;
        void set_on_edit( Edited edited ) noexcept { edited_ = std::move( edited ); }

        /**
         * @brief A place kept through every edit (a snippet's stop, its start
         * or end): moved on as text is put in or taken out before it; taken
         * to the edit's start when its text is taken out. Text put in exactly
         * at it goes before it when `after` (an end, which grows as typing
         * fills it), else after it (a start, which stays). Its id.
         */
        std::size_t add_mark( gui::TextPosition at, bool after = false );
        [[nodiscard]] gui::TextPosition mark( std::size_t id ) const noexcept
        {
            return id < marks_.size() ? marks_[id].at : gui::TextPosition{};
        }
        /** @brief Every mark let go of (their ids then name none). */
        void clear_marks() noexcept { marks_.clear(); }

        /**
         * @brief Lines [`first`, `first + count`) replaced by `lines`, as
         * another editor that owns the text changed them (Vim mode: nvim's
         * buffer, mirrored). No undo step (the other editor keeps its own);
         * told to `set_on_edit` as an edit is. A first past the end adds.
         * Lines at either end that are as they were are left alone: lines
         * all as they were change nothing (not even `modified`).
         */
        void replace_lines( std::size_t first, std::size_t count, std::vector<std::string> lines );
        /** @brief The text is as its file now (the other editor wrote it). */
        void mark_saved() noexcept
        {
            saved_ = state();
            saved_outside_ = outside_;
        }

        /** @brief Changed since it was opened or last saved. */
        [[nodiscard]] bool modified() const noexcept
        {
            return saved_ != state() || saved_outside_ != outside_;
        }
        /**
         * @brief Written to `path` (beside it, flushed, then renamed over
         * it; a link's target, with its permissions; in place when it has
         * more than one hard link), then read from; false, with `why`, when
         * not.
         */
        bool save( const std::string &path, std::string &why );

    private:
        struct Segment
        {
                /// The file's lines from `start`, or typed lines from `start` in `typed_`.
                bool typed = false;
                std::size_t start = 0;
                std::size_t count = 0;
        };
        struct Edit
        {
                gui::TextPosition at;
                std::string removed;
                std::string inserted;
                /// Which state of the text it leads to (0: as opened).
                std::uint64_t id = 0;
        };
        /// The state the text is in: the last edit's, 0 as opened (or the
        /// last edit let go of, past the most undo keeps).
        [[nodiscard]] std::uint64_t state() const noexcept
        {
            return undo_.empty() ? floor_ : undo_.back().id;
        }
        /// The last undo step, when a new edit may add to it: no redo kept,
        /// and it is not the saved state (which must stay as it was saved).
        [[nodiscard]] Edit *last_open() noexcept;
        /// A new undo step kept; the oldest let go of past the most kept.
        void keep( Edit edit );

        /// Lines [`first`, `first + count`) replaced by `lines`.
        void replace( std::size_t first, std::size_t count, std::vector<std::string> lines );
        /// The segment line `index` is in, and the line's place in it.
        [[nodiscard]] std::pair<std::size_t, std::size_t> find( std::size_t index ) const noexcept;
        /// The segments' ends made again from `from` on.
        void sum( std::size_t from ) noexcept;
        /// Line `index` when it is a typed one, to change in place; else null.
        [[nodiscard]] std::string *typed_line( std::size_t index ) noexcept;
        /// The edits' own: put in, taken out (no undo kept).
        gui::TextPosition put( gui::TextPosition at, std::string_view text );
        void take( gui::TextPosition from, gui::TextPosition to );
        [[nodiscard]] gui::TextPosition after( gui::TextPosition at,
                                               std::string_view text ) const noexcept;
        /// The file found whole: one segment of all its lines.
        void settle() noexcept;
        /// `file`, the same lines as the text (as saved), read from now on.
        void read_from( std::unique_ptr<MappedText> file ) noexcept;

        std::unique_ptr<MappedText> file_;
        bool settled_ = false;
        std::vector<Segment> segments_;
        /// Each segment's end: the lines up to and through it.
        std::vector<std::size_t> ends_;
        /// The lines typed: added to, never taken from (a deque: they stay put).
        std::deque<std::string> typed_;
        /// Edits another editor made (replace_lines), and how many at the last save.
        std::uint64_t outside_ = 0;
        std::uint64_t saved_outside_ = 0;
        Edited edited_;
        struct Mark
        {
                gui::TextPosition at;
                bool after = false;
        };
        std::vector<Mark> marks_;
        /// An edit told: the marks moved, then `edited_`.
        void told( gui::TextPosition from, gui::TextPosition to, std::string_view text );
        std::uint64_t next_id_ = 0;
        std::uint64_t saved_ = 0;
        /// The state the text is in with every kept edit undone.
        std::uint64_t floor_ = 0;
        std::vector<Edit> undo_;
        std::vector<Edit> redo_;
        /// How many edits have been made, undone ones too: the version's part.
        std::uint64_t changes_ = 0;
        static constexpr std::size_t recent_edits = 16;
        /// The first line edit `n` changed, at `n % recent_edits`.
        std::array<std::size_t, recent_edits> recent_{};
        /// Edit `changes_` made from line `first` on.
        void changed( std::size_t first ) noexcept
        {
            recent_[static_cast<std::size_t>( changes_ % recent_edits )] = first;
            ++changes_;
        }
};

} // namespace sq::code
