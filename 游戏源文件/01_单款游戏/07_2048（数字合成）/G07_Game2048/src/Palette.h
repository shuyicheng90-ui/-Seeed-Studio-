#pragma once
enum Ink : uint8_t { C_BLACK,C_NAVY,C_DARKGREY,C_LIGHTGREY,C_WHITE,C_CYAN,C_GREEN,
  C_YELLOW,C_ORANGE,C_RED,C_MAGENTA,C_BLUE,C_BROWN,INK_SLATE,INK_DEEP,INK_TEAL,
  INK_PURPLE,INK_RED,INK_SKY,INK_GOLD,INK_DIM,INK_AQUA };
static uint16_t rgb[256]={
  0x0884,0x1128,0x222E,0x9DB9,0xF7DF,0x469F,0x57B1,
  0xFF09,0xFC87,0xFA6A,0xD43F,0x331F,0xAAF0,0x198B,0x08A6,0x11F0,
  0x414F,0x7089,0x1A77,0x82C4,0x6452,0x35F9
};

enum Art { EMPTY_ART,
 SP_BALL, SP_COIN, SP_PLAYER_JUMP, SP_PLATFORM_NORMAL, SP_PLATFORM_MOVE, SP_PLATFORM_BREAK, SP_BRICK_BASE, SP_BRICK_STEEL, SP_PADDLE, SP_BALL_SMALL, SP_BRICK_WALL, SP_STEEL_WALL, SP_BASE, SP_PLATFORM_SPRING, SP_BRICK_RED, SP_BRICK_BLUE, SP_BRICK_GREEN, SP_BRICK_YELLOW, SP_ITEM_EXPAND, SP_ITEM_MULTI, SP_ITEM_PIERCE, SP_TANK_PLAYER_UP, SP_TANK_ENEMY_UP, SP_EXPLOSION, SP_MENU_LOGO, SP_FOOD_APPLE, SP_SNAKE_HEAD, SP_SOLDIER, SP_ENEMY_SOLDIER, SP_PLANE_PLAYER, SP_PLANE_ENEMY, SP_PLANE_BOSS, ART_COUNT };
struct ArtSpec { const char* name;uint8_t w,h; };
static constexpr ArtSpec spec[]={ {"",0,0},
 {"ball",16,16},
 {"coin",16,16},
 {"player_jump",16,16},
 {"platform_normal",32,8},
 {"platform_move",32,8},
 {"platform_break",32,8},
 {"brick_base",16,8},
 {"brick_steel",16,8},
 {"paddle",32,8},
 {"ball_small",8,8},
 {"brick_wall",16,16},
 {"steel_wall",16,16},
 {"base",16,16},
 {"platform_spring",32,8},
 {"brick_red",16,8},
 {"brick_blue",16,8},
 {"brick_green",16,8},
 {"brick_yellow",16,8},
 {"item_expand",16,16},
 {"item_multi",16,16},
 {"item_pierce",16,16},
 {"tank_player_up",16,16},
 {"tank_enemy_up",16,16},
 {"explosion",16,16},
 {"menu_logo",160,48},
 {"food_apple",16,16},
 {"snake_head",16,16},
 {"soldier",16,16},
 {"enemy_soldier",16,16},
 {"plane_player",16,16},
 {"plane_enemy",16,16},
 {"plane_boss",32,32},
};
constexpr int poolSize=15424;
