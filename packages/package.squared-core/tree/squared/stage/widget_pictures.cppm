export module sq.stage:widget_pictures;

import std;

export namespace sq
{

/**
 * @brief One of the app's own widgets as it stands on the screen, drawn
 * alone (`Stage::picture_widgets`, 1.79.0): what a GUI editor shows for a
 * `custom` node, whose C++ runs only in the app.
 */
struct WidgetPicture final
{
        /** @brief The name its layout calls it by (`Stage::custom`). */
        std::string name;
        /** @brief Its size on the screen, in logical units. */
        float across = 0.0F;
        float down = 0.0F;
        /** @brief The picture's, in pixels; at most `picture_side` on its longer side. */
        int width = 0;
        int height = 0;
        /** @brief Four bytes a pixel, the top row first; see-through where it draws nothing. */
        std::vector<std::uint8_t> rgba;
};

inline constexpr int picture_side = 1024;

/**
 * @brief Write each picture as `NAME.png` into `directory`, made if it is
 * not there, and beside it, where there is none yet, `NAME.json`: the
 * widget's name and size, which puts it in the GUI editor's palette. The
 * name of each written; one that could not be is left out.
 */
std::vector<std::string> save_widget_pictures( std::span<const WidgetPicture> pictures,
                                               const std::filesystem::path &directory );

} // namespace sq
