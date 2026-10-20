#include "stdafx.h"
#include "LevelArt.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace
{
    using Rows = std::vector<const char*>;
    const Rows astronaut = {"     ######     ",
                            "    #wwwwww#    ",
                            "   #wwwwwwww#   ",
                            "  #ww######ww#  ",
                            "  #w#ncccccn#w# ",
                            "  #w#ncccnnn#w# ",
                            "  #w#nnnnnnn#w# ",
                            "   #ww####ww#   ",
                            "    ##wwww##    ",
                            "  ###dddddd###  ",
                            " #bw#wwwww#wbb# ",
                            " #bw#wwyww#bbb# ",
                            " #bw#wwwww#d##  ",
                            "  ##dd###dd##   ",
                            "   #ww# #ww#    ",
                            "   #ww# #ww#    ",
                            "   #dd# #dd#    ",
                            "  ##### #####   "};
    const Rows drone = {"    #     #    ",
                        "    #y   y#    ",
                        "    #######    ",
                        "  ##bbbbbbb##  ",
                        " #bb#######bb# ",
                        " #b#rrr#rrr#b# ",
                        " #bb#######bb# ",
                        "  ##bddddb##   ",
                        " ###bbbbb###   ",
                        "#dd#ddddd#dd#  ",
                        " ## ## ## ##   ",
                        "   #d# #d#     ",
                        "  ##d# #d##    ",
                        " ##### #####   "};
    const Rows guardian = {"      ##    ##      ",
                           "     #rr#  #rr#     ",
                           "      ########      ",
                           "    ##wwwwwwww##    ",
                           "   #bb########bb#   ",
                           "  #bb#rrr##rrr#bb#  ",
                           "  #bb##########bb#  ",
                           "   ##bbbbbbbbbb##   ",
                           " ###w########w###   ",
                           "#bbb#wwwwwwww#bbb#  ",
                           "#bwb#ww#yy#ww#bwb#  ",
                           "#bwb#wwyyyyww#bwb#  ",
                           "#bwb#ww#yy#ww#bwb#  ",
                           "#bbb#wwwwwwww#bbb#  ",
                           " ##dd########dd##   ",
                           "  #bb#      #bb#    ",
                           "  #bb#      #bb#    ",
                           " ##dd##    ##dd##   ",
                           "#######    #######  "};
    const Rows ore = {"        ##      ",
                      "       #cc#     ",
                      "   ##  #cw#     ",
                      "  #bc###cc#     ",
                      "  #bcc#bcb##    ",
                      " ##bcc#bcccb#   ",
                      "#bbbccbbbccb##  ",
                      "#ddddbbbbbbbd#  ",
                      " ############   "};
    const Rows salvage = {"     ####       ",
                          "    #bbww#      ",
                          "    #bddb#      ",
                          " ###########    ",
                          "#bbwwbbwwbbb#   ",
                          "#wwwwbbwwbdd#   ",
                          "#bb##dd##bbb##  ",
                          "#dd#yyyy#dddb#  ",
                          " ############   "};
    const Rows plant = {"       ##       ",
                        "  ##  #gg#      ",
                        " #gg# #gg# ##   ",
                        "  #gg##g# #gg#  ",
                        "   ##ggg###g#   ",
                        "     #gggg##    ",
                        "     #gg##      ",
                        "   ###gg###     ",
                        "  #bbbbbbbb#    ",
                        "  #bddddddb#    ",
                        "   ########     "};
    const Rows rock = {"      ####      ",
                       "   ###bbbb##    ",
                       "  #bbwwbbbbb#   ",
                       " #bbwbbbbdddb#  ",
                       "#bbbbbbddddddb# ",
                       "#bbbdddddddddd# ",
                       " #############  "};
    const Rows habitat = {"         #         ",
                          "        #c#        ",
                          "        ###        ",
                          "     #########     ",
                          "   ##wwwwwwwww##   ",
                          "  #wwbbbbbbbbwww#  ",
                          " #wwb########bwww# ",
                          "#wwb#cccccccc#bww# ",
                          "#wwb#cbbbbbbc#bww# ",
                          "#wwb#cbbbbbbc#bww# ",
                          "#wwb#cbbbbbbc#bww# ",
                          "#wwb#cccccccc#bww# ",
                          "#wwbb########bbww# ",
                          "#wwww#dddddd#wwww# ",
                          "#wwww#dddddd#wwww# ",
                          "################## ",
                          "   #bbbbbbbbbb#    ",
                          "  ##############   "};
    const Rows beacon = {
        "  ###  ", " #cyc# ", " #cyc# ", "  ###  ", "  #b#  ", "  #b#  ", " ##### "};
    const Rows loot = {"  ####  ", " #wwww# ", "#bbccbb#", "#bbccbb#", "#bbbbbb#", " ###### "};

    Color Palette(char symbol)
    {
        switch (symbol)
        {
            case '#':
                return {.035f, .045f, .055f};
            case 'd':
                return {.14f, .18f, .20f};
            case 'b':
                return {.32f, .40f, .42f};
            case 'n':
                return {.065f, .15f, .18f};
            case 'w':
                return {.78f, .78f, .65f};
            case 'c':
                return {.35f, .87f, .83f, 1, .8f};
            case 'y':
                return {1.f, .56f, .18f, 1, 1.3f};
            case 'r':
                return {.97f, .25f, .15f, 1, .9f};
            case 'g':
                return {.46f, .62f, .42f};
            default:
                return {};
        }
    }
}

void LevelArt::Disc(Renderer& renderer, Point center, float rx, float ry, Color color)
{
    if (rx <= 0 || ry <= 0)
    {
        return;
    }
    const auto mesh = renderer.CacheMesh(
        MeshCache::GeometryKey("pixel-disc", {rx, ry}),
        [rx, ry]
        {
            MeshData data;
            for (float y = -ry; y < ry; y += 3.f)
            {
                const float fraction = (y + 1.5f) / ry;
                const float width =
                    std::floor(rx * std::sqrt((std::max)(0.f, 1.f - fraction * fraction)) / 3.f) *
                    3.f;
                if (width > 0)
                {
                    Renderer::AppendQuad(
                        data, {-width, y}, {width, y}, {width, y + 3}, {-width, y + 3});
                }
            }
            return data;
        });
    renderer.DrawMesh(mesh, center, 1, 1, color);
}

void LevelArt::Draw(
    Renderer& renderer, Sprite sprite, Point feet, float pixel, bool flip, float flash)
{
    static const Rows* images[] = {
        &astronaut, &drone, &guardian, &ore, &salvage, &plant, &rock, &habitat, &beacon, &loot};
    // Include source rows and palette in the persistent key so art edits invalidate old files.
    static const std::vector<std::string> keys = []
    {
        std::vector<std::string> result;
        for (const Rows* rows : images)
        {
            std::string source = "sprite-horizontal-runs:v1:";
            for (const char* row : *rows)
            {
                source += row;
                source += '\n';
            }
            for (char symbol : std::string("#dbnwcy rg"))
            {
                const Color color = Palette(symbol);
                const float values[] = {color.r, color.g, color.b, color.a, color.emission};
                source.append(reinterpret_cast<const char*>(values), sizeof(values));
            }
            result.push_back("sprite:" + std::to_string(result.size()) + ":" +
                             std::to_string(MeshCache::Hash(source.data(), source.size())));
        }
        return result;
    }();
    const std::size_t index = static_cast<std::size_t>(sprite);
    if (index >= keys.size())
    {
        return;
    }
    const Rows& rows = *images[index];
    const auto mesh = renderer.CacheMesh(
        keys[index],
        [&rows]
        {
            MeshData data;
            const float width = static_cast<float>(std::strlen(rows.front()));
            for (std::size_t y = 0; y < rows.size(); ++y)
            {
                const std::size_t length = std::strlen(rows[y]);
                for (std::size_t x = 0; x < length;)
                {
                    const char symbol = rows[y][x];
                    std::size_t end = x + 1;
                    while (end < length && rows[y][end] == symbol)
                    {
                        ++end;
                    }
                    if (symbol != ' ')
                    {
                        const float left = static_cast<float>(x) - width / 2;
                        const float right = static_cast<float>(end) - width / 2;
                        const float top = static_cast<float>(y) - static_cast<float>(rows.size());
                        Renderer::AppendQuad(data,
                                             {left, top},
                                             {right, top},
                                             {right, top + 1},
                                             {left, top + 1},
                                             Palette(symbol));
                    }
                    x = end;
                }
            }
            return data;
        });
    renderer.DrawMesh(
        mesh, {std::floor(feet.x), std::floor(feet.y)}, flip ? -pixel : pixel, pixel, {}, flash);
}
