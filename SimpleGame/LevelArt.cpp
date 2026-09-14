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
    for (float y = -ry; y < ry; y += 3.f)
    {
        const float fraction = (y + 1.5f) / ry;
        const float width =
            std::floor(rx * std::sqrt((std::max)(0.f, 1.f - fraction * fraction)) / 3.f) * 3.f;
        renderer.Rect(center.x - width, center.y + y, width * 2, 3, color);
    }
}

void LevelArt::Draw(
    Renderer& renderer, Sprite sprite, Point feet, float pixel, bool flip, float flash)
{
    const Rows* images[] = {
        &astronaut, &drone, &guardian, &ore, &salvage, &plant, &rock, &habitat, &beacon, &loot};
    const Rows& rows = *images[static_cast<int>(sprite)];
    const float width = static_cast<float>(std::strlen(rows.front()));
    feet.x = std::floor(feet.x);
    feet.y = std::floor(feet.y);
    for (size_t y = 0; y < rows.size(); ++y)
    {
        for (size_t x = 0; x < std::strlen(rows[y]); ++x)
        {
            if (rows[y][x] == ' ')
            {
                continue;
            }
            Color color = Palette(rows[y][x]);
            if (flash > 0)
            {
                color.r = .95f;
                color.g = .87f;
                color.b = .75f;
            }
            const float column = flip ? width - 1 - static_cast<float>(x) : static_cast<float>(x);
            renderer.Rect(feet.x + (column - width / 2) * pixel,
                          feet.y +
                              (static_cast<float>(y) - static_cast<float>(rows.size())) * pixel,
                          pixel,
                          pixel,
                          color);
        }
    }
}
