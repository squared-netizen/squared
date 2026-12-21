export module sq.declare:declarations;

import std;
import sq.data;

export namespace sq::declare
{

/**
 * @brief One declared thing: its kind (`command`, `setting`), its id within
 * the kind, its other fields, and the source that added it.
 */
struct Item
{
        std::string kind;
        std::string id;
        /** @brief Its fields as merged, an object without `id`, `overwrite` or `disable`. */
        data::JsonValue fields;
        /** @brief The source that added it (or replaced it whole). */
        std::string source;
        /** @brief Later sources that patched its fields, in the order they came. */
        std::vector<std::string> patched_by;

        /** @brief The field named `name`, or null. */
        [[nodiscard]] const data::JsonValue *field( std::string_view name ) const noexcept
        {
            return fields.find( name );
        }
};

/** @brief Why an item, or a source's declarations, was skipped. */
struct Problem
{
        std::string source;
        /** @brief Empty when the declarations as a whole were wrong. */
        std::string kind;
        /** @brief Empty when there was no id to name it by. */
        std::string id;
        std::string why;
};

/**
 * @brief Declarations merged from sources in the order they are added: the
 * app's own, then installed cartridges, then the workspace's.
 *
 * Each source's declarations are an object of arrays, one per kind:
 * `{"command": [{"id": "map.open", ...}], "setting": [...]}`. An item new by
 * kind and id is added; one already there is patched, field by field, unless
 * it says `"overwrite": true` (replaced whole) or `"disable": true`
 * (removed). A bad item is skipped and told in problems(); the rest of its
 * source is kept. Kinds it does not know are kept as any other: the app
 * says which it uses.
 */
class Declarations final
{
    public:
        /** @brief `declares`, from `source`, merged over what is there. */
        void add( std::string_view source, const data::JsonValue &declares );

        /** @brief Every item, in the order first added. */
        [[nodiscard]] std::span<const Item> items() const noexcept { return items_; }
        /** @brief The items of `kind`, in the order first added. */
        [[nodiscard]] std::vector<const Item *> items( std::string_view kind ) const;
        /** @brief The item of `kind` named `id`, or null. */
        [[nodiscard]] const Item *find( std::string_view kind, std::string_view id ) const noexcept;
        /** @brief What was skipped, in the order it was met. */
        [[nodiscard]] std::span<const Problem> problems() const noexcept { return problems_; }

        /** @brief Nothing kept: as new. */
        void clear() noexcept;

    private:
        std::vector<Item> items_;
        std::vector<Problem> problems_;
};

/**
 * @brief An id as declarations take one: 1 to 64 of a-z, 0-9, '.', '-' and
 * '_', starting with a letter or a digit.
 */
[[nodiscard]] bool valid_id( std::string_view id ) noexcept;

/** @brief A cartridge manifest's declarations (`consumers.squared.declares`), or null. */
[[nodiscard]] const data::JsonValue *declares_of( const data::JsonValue &manifest ) noexcept;

} // namespace sq::declare
