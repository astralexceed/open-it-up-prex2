// PREX 2's song selection (states 24 to 27 of PIU.EXE), with the
// title cards of 90.DAT, SELECT.DAT's layers, the modes' carousel, the codes and the join.
#include <cmath>
#include <cstdio>
#include <cstring>

#include "core/machine.h"

namespace piu {

namespace {
// 90.DAT's CD01.TGA ... CD23.TGA: four title cards each.
constexpr int kCardSongs[23][4] = {
    {103, 104, 109, 113}, {203, 207, 208, 212}, {214, 112, 303, 310}, {312, 315, 318, 320}, {402, 403, 404, 405},
    {410, 414, 505, 506}, {509, 510, 511, 512}, {513, 514, 515, 516}, {701, 702, 703, 704}, {705, 706, 707, 708},
    {709, 710, 711, 712}, {713, 714, 715, 716}, {717, 718, 719, 720}, {721, 722, 723, 724}, {725, 726, 727, 728},
    {729, 730, 731, 732}, {733, 734, 735, 736}, {901, 902, 903, 904}, {905, 906, 907, 908}, {909, 910, 911, 912},
    {913, 914, 915, 916}, {917, 918, 919, 920}, {921, 922, 0, 0}};
// The modes of the carousel's neighbours (mode-sh/sd/sc/sb/sn: 45 HARD, 46 DOUBLE, 47 CRAZY,
// 48 BATTLE, 49 NORMAL).
constexpr int kLayerHard = 45, kLayerDouble = 46, kLayerCrazy = 47, kLayerBattle = 48, kLayerNormal = 49;
// The codes: the last 9, 5 and 6 panels.
constexpr std::uint8_t kCodes9[3][9] = {{8, 16, 8, 16, 8, 16, 8, 16, 4}, {2, 1, 16, 8, 2, 1, 16, 8, 4},
                                        {8, 16, 8, 16, 1, 2, 1, 2, 4}};
constexpr std::uint8_t kCodes5[2][5] = {{8, 16, 8, 16, 4}, {8, 16, 1, 2, 4}};
constexpr std::uint8_t kCode6[6] = {1, 2, 1, 2, 1, 2};
}  // namespace

// ---- Helpers.

int Machine::sel_wrap(int i) const {
  // One turn at most each way (an index further out stays out).
  const int n = static_cast<int>(list_songs_.size());
  if (i < 0) i += n;
  if (i >= n) i -= n;
  return i;
}

int Machine::sel_song(int i) const {
  const int k = sel_wrap(i);
  if (k < 0 || k >= static_cast<int>(list_songs_.size())) return 0;
  return list_songs_[static_cast<std::size_t>(k)].id;
}

int Machine::sel_level(int i) const {
  const int k = sel_wrap(i);
  if (k < 0 || k >= static_cast<int>(list_songs_.size())) return 0;
  return list_songs_[static_cast<std::size_t>(k)].level;
}

int Machine::sel_current() const { return sel_idx_[list_ & 7]; }

void Machine::sel_layer(Gl2D& gl, int t, int layer) { draw_layer(gl, select_bga_, t, layer); }

void Machine::sel_sound(int a, int b) { host_.play_sound(a, b, false); }

void Machine::sel_stop_music() { host_.stop_track(); }

void Machine::sel_preview(int song) { host_.play_preview(song); }

void Machine::draw_card(Gl2D& gl, int song) {
  // The song's quarter of its CD texture, 164x126 about the origin.
  static constexpr float kU[2] = {0.0f, 0.50390625f};
  static constexpr float kV[2] = {0.0f, 0.3828125f};
  if (song == 1 || song == 2) return;  // (looked for among the last two textures' first songs: none)
  for (int c = 0; c < 23; ++c) {
    for (int k = 0; k < 4; ++k) {
      if (kCardSongs[c][k] != song || !cd_tex_[c].valid()) continue;
      const float u = kU[k % 2], v = kV[k / 2];
      const float u1 = u + 0.49609375f, v1 = v + 0.375f;
      gl.tile(cd_tex_[c].id, cd_tex_[c].width, cd_tex_[c].height, {-82, -63, u, v1}, {82, -63, u1, v1}, {82, 63, u1, v}, {-82, 63, u, v});
    }
  }
}

void Machine::draw_sel_digit(Gl2D& gl, int x, int y, int d) {
  // A digit of TIME.TGA, 51 pixels square.
  if (!time_tex_.valid()) return;
  const auto u0 = static_cast<float>(static_cast<double>(d % 5) * 0.19921875);
  const auto v0 = static_cast<float>(static_cast<double>(d / 5) * 0.19921875);
  const float u1 = u0 + 0.19921875f, v1 = v0 + 0.19921875f;
  const auto fx = static_cast<float>(x), fy = static_cast<float>(y);
  gl.tile(time_tex_.id, time_tex_.width, time_tex_.height, {fx, fy + 51, u0, v0}, {fx, fy, u0, v1}, {fx + 51, fy, u1, v1}, {fx + 51, fy + 51, u1, v0});
}

void Machine::draw_sel_timer(Gl2D& gl, int value) {
  // Two digits, the units at (315, 25) and the tens 40 to their left.
  int x = 315;
  for (int i = 0; i < 2; ++i) {
    draw_sel_digit(gl, x, 25, value % 10);
    value /= 10;
    x -= 40;
  }
}

void Machine::draw_sel_stars(Gl2D& gl, int level) {
  // The level's stars of star.spr, from (316, -335), alternately right and left.
  gl.push();
  gl.translate(316, -335);
  gl.translate(level % 2 != 0 ? -13.0f : -26.0f, 0);
  for (int i = 0; i < level; ++i) {
    gl.push();
    gl.translate(i % 2 != 0 ? static_cast<float>(i) * 13.0f + 13.0f : static_cast<float>(-i) * 13.0f, 0);
    draw_spr(gl, star_);
    gl.pop();
  }
  gl.pop();
}

void Machine::sel_build_list() {
  // The available songs of the list.
  build_list();
}

void Machine::sel_set_mode(int mode) {
  // The players' word gets the mode's bit (0xf80f keeps the players and the flags).
  mode_ = mode;
  players_ &= 0xfffff80fu;
  switch (mode) {
    case kNormal: players_ |= play::kNormal; list_ = kListNormal; break;
    case kHard: players_ |= play::kHard; list_ = kListHard; break;
    case kCrazy: players_ |= play::kCrazy; list_ = kListCrazy; break;
    case kDouble: players_ |= play::kDouble; list_ = kListDouble; break;
    case kBattle: players_ |= play::kBattle; list_ = battle_list(); break;
    default: break;
  }
}

int Machine::battle_list() const {
  // BATTLE plays HARD's list on the first two stages and CRAZY's after.
  switch (stage_) {
    case 0:
    case 1: return kListHard;
    case 2:
    case 3: return kListCrazy;
    default: return kListNormal;
  }
}

// ---- The cards.

void Machine::draw_sel_intro_cards(Gl2D& gl, int s) {
  // The five cards slide in from the right one after the other; the marked one grows
  // to 1.5.
  int e = s - 20;
  if (e < 0) {
    gl.color(1, 1, 1, 0);
    e = 0;
  }
  const int at = sel_current();
  const auto place = [&](float x, int song) {
    gl.push();
    gl.translate(x, 240);
    draw_card(gl, song);
    gl.pop();
  };
  place(e > 5 ? -61.0f : static_cast<float>(639.0 - static_cast<double>(e * 140)), sel_song(at - 2));
  place(e > 10 ? 129.5f : static_cast<float>(829.5 - static_cast<double>((e - 5) * 140)), sel_song(at - 1));
  place(e > 25 ? 701.5f : static_cast<float>(1401.5 - static_cast<double>((e - 20) * 140)), sel_song(at + 2));
  place(e > 20 ? 510.5f : static_cast<float>(1210.5 - static_cast<double>((e - 15) * 140)), sel_song(at + 1));
  gl.push();
  gl.translate(e > 15 ? 320.0f : static_cast<float>(1020.0 - static_cast<double>((e - 10) * 140)), 240);
  const int u = sel_s_ - 104;
  if (u > 20) {
    const float k = u > 25 ? 1.5f : static_cast<float>((static_cast<double>(u) - 10.0) / 10.0);
    gl.scale(k, k);
  }
  draw_card(gl, sel_song(at));
  gl.pop();
}

void Machine::draw_sel_cards(Gl2D& gl, int dir) {
  // Seven cards in a row, sliding 9.525 a frame for 20 frames after a move; the marked
  // one grows back to 1.5 with its stars, and the effect while it is not chosen (layers 42,
  // 43, drawn from the screen's origin) or once chosen (38 to 40).
  float slide = 0;
  int shift = 0;
  if (sel_r_ <= 20) {
    if (dir == 1) {
      slide = static_cast<float>(-(static_cast<double>(sel_r_) * 9.524999618530273));
      shift = -1;
    } else if (dir == 2) {
      slide = static_cast<float>(static_cast<double>(sel_r_) * 9.524999618530273);
      shift = 1;
    }
  }
  const int at = sel_current() + shift;
  const auto place = [&](float x, int song) {
    gl.push();
    gl.translate(slide + x, 240);
    draw_card(gl, song);
    gl.pop();
  };
  place(-251.5f, sel_song(at - 3));
  place(-61.0f, sel_song(at - 2));
  place(129.5f, sel_song(at - 1));
  place(892.0f, sel_song(at + 3));
  place(701.0f, sel_song(at + 2));
  place(510.5f, sel_song(at + 1));
  gl.push();
  gl.translate(slide + 320.0f, 240);
  if (sel_r_ > 20) {
    if (sel_r_ > 25) {
      if (sel_chosen_ == 0) {
        gl.push();
        gl.identity();
        sel_layer(gl, sel_r_ % 89 + 133, 42);
        sel_layer(gl, sel_r_ % 89 + 133, 43);
        gl.pop();
      }
      gl.scale(1.5f, 1.5f);
      gl.color(1, 1, 1, 1);
    } else {
      const auto k = static_cast<float>((static_cast<double>(sel_r_) - 10.0) / 10.0);
      gl.scale(k, k);
    }
  }
  draw_card(gl, sel_song(at));
  gl.pop();
  if (sel_r_ > 20) draw_sel_stars(gl, sel_level(at));
  if (sel_chosen_ != 0) {
    sel_layer(gl, sel_r_ % 89 + 133, 38);
    sel_layer(gl, sel_r_ % 89 + 133, 39);
    sel_layer(gl, sel_r_ % 89 + 133, 40);
  }
}

// ---- Join and codes.

void Machine::sel_join() {
  // A player who is not in joins with his centre (paying a credit); in DOUBLE that
  // makes it BATTLE, from its first song. In EVENT the word gets 0x1000.
  if (!has_credit()) return;
  for (int p = 0; p < 2; ++p) {
    const std::uint32_t bit = 1u << p;
    if ((players_ & bit) != 0) continue;
    if ((pressed_ & (input::kCenter << (p * input::kPlayer2Shift))) == 0) continue;
    if (mode_ == kDouble) {
      players_ = (players_ & 0xfffff80fu) | play::kBattle;
      sel_prev_mode_ = kCrazy;
      mode_ = kBattle;
      list_ = battle_list();
      sel_build_list();
      sel_idx_[list_ & 7] = 0;
      sel_s_ = 0;
    }
    sel_sound(3, 2);
    spend_credit();
    players_ |= bit;
    if (config_.game_mode == 1) players_ |= 0x1000;
  }
}

void Machine::sel_codes() {
  // Each new panel of a player who plays goes into his last 9, 5 and 6; then (any
  // panel of a pad) the codes are looked for and a panel sounds 3/2.
  for (int p = 0; p < 2; ++p) {
    if ((players_ & (1u << p)) == 0) continue;
    const std::uint32_t pad = pressed_ >> (p * input::kPlayer2Shift) & 0x1f;
    for (const std::uint8_t bit : {1, 2, 4, 8, 16}) {
      if ((pad & bit) == 0) continue;
      std::memmove(&code9_[p][0], &code9_[p][1], 8);
      code9_[p][8] = bit;
      std::memmove(&code5_[p][0], &code5_[p][1], 4);
      code5_[p][4] = bit;
      std::memmove(&code6_[p][0], &code6_[p][1], 5);
      code6_[p][5] = bit;
    }
  }
  for (int p = 0; p < 2; ++p) {
    if ((pressed_ >> (p * input::kPlayer2Shift) & 0x1f) == 0) continue;
    const std::uint32_t was_players = players_, was_mods = mods_[p];
    std::uint32_t& m = mods_[p];
    const auto clear = [&] {
      std::memset(code9_[p], 0, sizeof code9_[p]);
      std::memset(code5_[p], 0, sizeof code5_[p]);
      std::memset(code6_[p], 0, sizeof code6_[p]);
    };
    for (int c = 0; c < 3; ++c) {
      if (std::memcmp(code9_[p], kCodes9[c], 9) != 0) continue;
      if (c == 0) {
        m &= ~0x0eu;  // RANDOM speed (the speeds off)
        m ^= 0x200;
      } else if (c == 1) {
        m ^= 0x20;  // MIRROR
      } else if (mode_ != kDivision) {
        m &= ~0x100u;  // RANDOM
        m ^= 0x40;
      }
      clear();
      break;
    }
    for (int c = 0; c < 2; ++c) {
      if (std::memcmp(code5_[p], kCodes5[c], 5) != 0) continue;
      if (c == 0) {
        // The speed: x1, x2, x3, x4, x1... and RANDOM speed off.
        const std::uint32_t old = m;
        m &= 0xfffffdf1u;
        if ((old & 8) == 0) m ^= (old & 4) != 0 ? 8u : (old & 2) != 0 ? 4u : 2u;
      } else if ((m & 0x10) != 0) {
        m &= 0xfffffeefu;  // VANISH off, the arrows unseen in turn
        m ^= 0x80;
      } else {
        m &= ~0x100u;  // VANISH
        m ^= 0x10;
      }
      clear();
    }
    if (std::memcmp(code6_[p], kCode6, 6) == 0) {
      players_ &= 0xfff;
      m = 0;
      clear();
    }
    if (was_players != players_ || was_mods != mods_[p]) sel_sound(2, 1);
    sel_sound(3, 2);
  }
}

// ---- State 24: the selection's start.

void Machine::select_load(Gl2D& gl) {
  sel_t_ = sel_s_ = sel_r_ = sel_c_ = 0;
  sel_chosen_ = sel_preview_ = 0;
  sel_timer_ = 0;
  sel_dir_ = 0;
  if (stage_ == 0) {
    for (int& i : sel_idx_) i = 0;
    mode_ = kNormal;
    available_.assign(stage_cfg_.songs.size(), 1);
    eeprom_save();
  }
  sel_stop_music();
  if (!select_bga_.bga) load_bga(select_bga_, "select");
  if (star_.pieces.empty()) load_spr(star_, "star", "select");
  if (!time_tex_.valid()) time_tex_ = host_.texture("png/select/time");
  players_ = (players_ & 0xfffff80fu) | play::kNormal;
  for (int p = 0; p < 2; ++p) {
    std::memset(code9_[p], 0, sizeof code9_[p]);
    std::memset(code5_[p], 0, sizeof code5_[p]);
    std::memset(code6_[p], 0, sizeof code6_[p]);
  }
  if (stage_ >= 1 && stage_ <= 3) {
    char name[8];
    std::snprintf(name, sizeof name, "lt%02d", stage_);
    load_bga(picture_, name);
  }
  for (int c = 0; c < 23; ++c) {
    if (cd_tex_[c].valid()) continue;
    char name[24];
    std::snprintf(name, sizeof name, "png/90/cd%02d", c + 1);
    cd_tex_[c] = host_.texture(name);
  }
  switch (mode_) {
    case kNormal: list_ = kListNormal; break;
    case kHard: list_ = kListHard; break;
    case kDouble: list_ = kListDouble; break;
    case kHalfDouble: list_ = kListHalfDouble; break;
    case kDivision: list_ = kListDivision; break;
    case kCrazy: list_ = kListCrazy; break;
    case kBattle: list_ = battle_list(); break;
    default: break;
  }
  sel_build_list();
  state_ = 25;
  select_intro(gl);
}

// ---- State 25: the selection comes in.

void Machine::draw_sel_neighbours(Gl2D& gl, int t_left, int t_right, bool fixed_crazy_right) {
  // The modes left and right of the carousel's: NORMAL < HARD < CRAZY < DOUBLE (BATTLE with
  // both players) < NORMAL.
  const bool both = (players_ & 3) == 3;
  const int dbl = both ? kLayerBattle : kLayerDouble;
  switch (mode_) {
    case kNormal:
      sel_layer(gl, t_left, dbl);
      sel_layer(gl, t_right, kLayerHard);
      break;
    case kHard:
      sel_layer(gl, t_left, kLayerNormal);
      sel_layer(gl, t_right, kLayerCrazy);
      break;
    case kCrazy:
      sel_layer(gl, t_left, kLayerHard);
      sel_layer(gl, both && fixed_crazy_right ? 55 : t_right, dbl);
      break;
    case kDouble:
    case kBattle:
      sel_layer(gl, t_left, kLayerCrazy);
      sel_layer(gl, t_right, kLayerNormal);
      break;
    default: break;
  }
}

void Machine::draw_sel_back(Gl2D& gl, int t) {
  sel_layer(gl, t % 94 + 39, 0);
  sel_layer(gl, t % 432, 1);
  sel_layer(gl, t % 432, 2);
  sel_layer(gl, t % 432, 5);
  sel_layer(gl, t % 432, 6);
}

void Machine::select_intro(Gl2D& gl) {
  if ((pressed_ & input::kTest) != 0) {
    select_run();
    state_ = 14;
    return;
  }
  if (sel_t_ > 0 || stage_ == 0) {
    gl.set_additive(false);
    gl.color(1, 1, 1, 1);
    const int t = sel_t_, s = sel_s_;
    draw_sel_back(gl, t);
    for (int layer = 29; layer <= 32; ++layer) sel_layer(gl, t, layer);
    if (s <= 52) {
      sel_layer(gl, s, 33);
    } else if (s < 76) {
      switch (mode_) {
        case kNormal: sel_layer(gl, s + 360, 34); break;
        case kHard: sel_layer(gl, s + 192, 34); break;
        case kCrazy: sel_layer(gl, s + 248, 34); break;
        case kDouble: sel_layer(gl, s + 304, 36); break;
        case kBattle: sel_layer(gl, s + 304, 34); break;
        default: break;
      }
    } else {
      switch (mode_) {
        case kNormal: sel_layer(gl, 212, 33); break;
        case kHard: sel_layer(gl, 381, 33); break;
        case kCrazy: sel_layer(gl, 324, 33); break;
        case kDouble: sel_layer(gl, 268, 35); break;
        case kBattle: sel_layer(gl, 268, 33); break;
        default: break;
      }
    }
    sel_layer(gl, t, 15);
    draw_sel_intro_cards(gl, s);
    switch (mode_) {
      case kNormal: sel_layer(gl, s, 20); break;
      case kHard: sel_layer(gl, s + 883, 16); break;
      case kCrazy: sel_layer(gl, s + 423, 18); break;
      case kDouble: sel_layer(gl, s + 647, 17); break;
      case kBattle: sel_layer(gl, s + 186, 19); break;
      default: break;
    }
    for (int layer = 7; layer <= 10; ++layer) sel_layer(gl, t, layer);
    if ((players_ & 1) != 0) sel_layer(gl, t, 24);
    if ((players_ & 2) != 0) sel_layer(gl, t, 23);
    sel_layer(gl, t, 25);
    sel_layer(gl, t, 26);
    sel_layer(gl, t, 27);
    if (t < 18) {
      draw_sel_neighbours(gl, t + 18, t + 55, true);
    } else {
      draw_sel_neighbours(gl, 36, 73, false);
    }
    gl.color(1, 1, 1, 1);
    draw_hud(gl);
    sel_join();
    sel_codes();
    draw_sel_timer(gl, t > 60 ? 60 : random_.next() % 60);
  } else {
    draw_bga(gl, picture_, sel_c_ + 120);
    gl.color(1, 1, 1, 1);
  }
  if (sel_t_ >= 134) {
    sel_s_ = 134;
    sel_clock_ = 0;
    sel_r_ = 134;
    state_ = 26;
    return;
  }
  if (stage_ == 0 || sel_c_ > 30) {
    ++sel_t_;
    ++sel_s_;
  }
  ++sel_c_;
}

// ---- State 26: the selection.

void Machine::draw_sel_sign(Gl2D& gl) {
  // The mode's sign once it has come in.
  switch (mode_) {
    case kNormal: sel_layer(gl, 212, 33); break;
    case kHard: sel_layer(gl, 381, 33); break;
    case kCrazy: sel_layer(gl, 324, 33); break;
    case kDouble: sel_layer(gl, 268, 35); break;
    case kBattle: sel_layer(gl, 268, 33); break;
    default: break;
  }
}

void Machine::draw_sel_mode_change(Gl2D& gl) {
  // After a change of mode (s < 134): the new mode's banner, the old sign going out (24
  // frames), then the new sign and, from s = 19, the neighbours.
  const int s = sel_s_, pm = sel_prev_mode_;
  switch (mode_) {
    case kNormal:
      sel_layer(gl, s, 20);
      if (s < 24) {
        if (pm == kHard) sel_layer(gl, s + 412, 33);
        else if (pm == kBattle) sel_layer(gl, s + 412, 34);
        else if (pm == kDouble) sel_layer(gl, s + 412, 36);
      }
      break;
    case kHard:
      sel_layer(gl, s + 883, 16);
      if (s < 24) {
        if (pm == kNormal) sel_layer(gl, s + 244, 34);
        else if (pm == kCrazy) sel_layer(gl, s + 356, 33);
      }
      break;
    case kCrazy:
      sel_layer(gl, s + 423, 18);
      if (s < 24) {
        if (pm == kHard) sel_layer(gl, s + 300, 34);
        else if (pm == kBattle) sel_layer(gl, s + 300, 33);
        else if (pm == kDouble) sel_layer(gl, s + 300, 35);
      }
      break;
    case kDouble:
      sel_layer(gl, s + 647, 17);
      if (s < 24) {
        if (pm == kNormal) sel_layer(gl, s + 244, 35);
        else if (pm == kCrazy) sel_layer(gl, s + 356, 36);
      }
      break;
    case kBattle:
      sel_layer(gl, s + 186, 19);
      if (s < 24) {
        if (pm == kCrazy) sel_layer(gl, s + 356, 34);
        else if (pm == kNormal) sel_layer(gl, s + 244, 33);
      }
      break;
    default: break;
  }
  if (s >= 24) draw_sel_sign(gl);
  if (s >= 19) draw_sel_neighbours(gl, 36, 73, false);
}

void Machine::draw_sel_arrows(Gl2D& gl) {
  // The four arrows; the one just pressed plays its flash (from r + 472) for 18 frames, and
  // after a change of mode the neighbours slide: the old ones out, the new ones in.
  const int a = (sel_t_ - 134) % 34 + 134;
  if (sel_r_ >= 18) {
    sel_arrow_ = 0;
    for (int layer = 7; layer <= 10; ++layer) sel_layer(gl, a, layer);
    return;
  }
  const int lit = sel_r_ + 472;
  sel_layer(gl, sel_arrow_ == 7 ? lit : a, 7);
  sel_layer(gl, sel_arrow_ == 9 ? lit : a, 8);
  sel_layer(gl, sel_arrow_ == 1 ? lit : a, 9);
  sel_layer(gl, sel_arrow_ == 3 ? lit : a, 10);
  if (sel_arrow_ != 7 && sel_arrow_ != 9) return;
  const bool both = (players_ & 3) == 3;
  const int dbl = both ? kLayerBattle : kLayerDouble;
  const int r = sel_r_;
  switch (sel_prev_mode_) {
    case kNormal:
      sel_layer(gl, r + 36, dbl);
      sel_layer(gl, r + 73, kLayerHard);
      break;
    case kHard:
      sel_layer(gl, r + 36, kLayerNormal);
      sel_layer(gl, r + 73, kLayerCrazy);
      break;
    case kCrazy:
      sel_layer(gl, r + 36, kLayerHard);
      sel_layer(gl, both ? 73 : r + 73, dbl);
      break;
    case kDouble:
    case kBattle:
      sel_layer(gl, r + 36, kLayerCrazy);
      sel_layer(gl, r + 73, kLayerNormal);
      break;
    default: break;
  }
  draw_sel_neighbours(gl, r + 18, r + 55, true);
}

void Machine::sel_input() {
  const std::uint32_t pad1 = (players_ & 1) != 0 ? pressed_ & 0x1f : 0;
  const std::uint32_t pad2 = (players_ & 2) != 0 ? pressed_ >> input::kPlayer2Shift & 0x1f : 0;
  const std::uint32_t held1 = (players_ & 1) != 0 ? held_ & 0x1f : 0;
  const std::uint32_t held2 = (players_ & 2) != 0 ? held_ >> input::kPlayer2Shift & 0x1f : 0;
  const bool both = (players_ & 3) == 3;
  // UR, UL: the next or the previous mode (held, again every frame after s = 60).
  const auto mode_key = [&](std::uint32_t bit) {
    return (pad2 & bit) != 0 || ((held2 & bit) != 0 && sel_s_ > 60) || (pad1 & bit) != 0 ||
           ((held1 & bit) != 0 && sel_s_ > 60);
  };
  const auto change = [&](int to, int arrow) {
    if (to >= 0) sel_set_mode(to);
    sel_arrow_ = arrow;
    sel_s_ = 0;
    sel_r_ = 0;
    sel_dir_ = 0;
    sel_build_list();
  };
  if (mode_key(input::kUpRight)) {
    if (sel_preview_ != 0) sel_stop_music();
    sel_chosen_ = sel_preview_ = 0;
    sel_sound(3, 2);
    sel_prev_mode_ = mode_;
    switch (mode_) {
      case kNormal: change(kHard, 9); break;
      case kHard: change(kCrazy, 9); break;
      case kCrazy: change(both ? kBattle : kDouble, 9); break;
      case kDouble:
      case kBattle: change(kNormal, 9); break;
      case kHalfDouble: change(-1, 9); break;
      default: break;
    }
  }
  if (mode_key(input::kUpLeft)) {
    if (sel_preview_ != 0) sel_stop_music();
    sel_chosen_ = sel_preview_ = 0;
    sel_sound(3, 2);
    sel_prev_mode_ = mode_;
    switch (mode_) {
      case kNormal: change(both ? kBattle : kDouble, 7); break;
      case kHard: change(kNormal, 7); break;
      case kCrazy: change(kHard, 7); break;
      case kDouble:
      case kBattle: change(kCrazy, 7); break;
      case kHalfDouble: change(-1, 7); break;
      default: break;
    }
  }
  const bool centre = ((pad2 | pad1) & input::kCenter) != 0;
  // The preview starts with a centre, or by itself after 40 frames still and the cards in.
  if (sel_preview_ == 0 && (centre || (sel_r_ > 40 && sel_s_ > 154))) {
    sel_preview_ = 1;
    sel_stop_music();
    sel_preview(sel_song(sel_current()));
  }
  if (centre) {
    if (sel_chosen_ != 0) {
      sel_timer_ = 0;  // a second centre: go
    } else {
      if (sel_preview_ == 0) {
        sel_stop_music();
        sel_preview(sel_song(sel_current()));
      }
      sel_chosen_ = 1;
      sel_sound(3, 2);
    }
  }
  // DL, DR: the previous or the next song (held, again every frame after 20).
  const auto song_key = [&](std::uint32_t bit) {
    return ((pad2 & bit) != 0 || ((held2 & bit) != 0 && sel_r_ >= 20) || (pad1 & bit) != 0 ||
            ((held1 & bit) != 0 && sel_r_ >= 20)) &&
           sel_s_ > 134;
  };
  const int n = static_cast<int>(list_songs_.size());
  int& at = sel_idx_[list_ & 7];
  if (song_key(input::kDownLeft)) {
    sel_arrow_ = 1;
    sel_r_ = 0;
    sel_dir_ = 2;
    if (sel_preview_ != 0) sel_stop_music();
    sel_chosen_ = sel_preview_ = 0;
    at = at == 0 ? n - 1 : at - 1;
    if (((pressed_ >> input::kPlayer2Shift) & 1) != 0 || (pressed_ & 1) != 0) sel_sound(3, 2);
    else sel_sound(16, 4);
  }
  if (song_key(input::kDownRight)) {
    sel_arrow_ = 3;
    sel_r_ = 0;
    sel_dir_ = 1;
    if (sel_preview_ != 0) sel_stop_music();
    sel_chosen_ = sel_preview_ = 0;
    ++at;
    if (at >= n) at = 0;
    if (((pressed_ >> input::kPlayer2Shift) & 2) != 0 || (pressed_ & 2) != 0) sel_sound(3, 2);
    else sel_sound(16, 4);
  }
}

void Machine::select_play(Gl2D& gl) {
  if ((pressed_ & input::kTest) != 0) {
    select_run();
    state_ = 14;
    return;
  }
  sel_timer_ = 60 - static_cast<int>(sel_clock_ / 240);
  const int t = sel_t_;
  draw_sel_back(gl, t);
  for (int layer = 29; layer <= 32; ++layer) sel_layer(gl, (t - 134) % 151 + 61, layer);
  if (sel_s_ < 134) {
    // After a change of mode: the new mode comes in.
    if (sel_s_ <= 18) sel_layer(gl, sel_s_ + 209, 15);
    sel_layer(gl, sel_s_ + 209, 14);
    draw_sel_intro_cards(gl, sel_s_);
    draw_sel_mode_change(gl);
  } else {
    sel_layer(gl, 134, 15);
    draw_sel_cards(gl, sel_dir_);
    draw_sel_sign(gl);
    if (mode_ != kHalfDouble && mode_ <= kBattle) draw_sel_neighbours(gl, 36, 73, false);
  }
  draw_sel_arrows(gl);
  sel_layer(gl, 134, 25);
  sel_layer(gl, 134, 26);
  sel_layer(gl, 134, 27);
  gl.color(1, 1, 1, 1);
  sel_input();
  draw_mods(gl);
  draw_hud(gl);
  sel_join();
  sel_codes();
  gl.color(1, 1, 1, 1);
  draw_sel_timer(gl, sel_timer_);
  if (sel_timer_ > 0) {
    ++sel_r_;
    ++sel_t_;
    ++sel_s_;
    return;
  }
  sel_clock_ = 0;
  sel_t_ = 0;
  sel_r_ = 0;
  sel_stop_music();
  sel_sound(4, 3);
  state_ = 27;
}

// ---- State 27: "run" with the marked song.

void Machine::select_run() {
  // 35980. TEST in this frame sets the state to 0x10000 (a bug of the original, kept).
  if ((pressed_ & input::kTest) != 0) {
    state_ = 0x10000;
    return;
  }
  const int song = sel_song(sel_current());
  std::uint32_t bits = players_;
  int kind = 1;
  switch (mode_) {
    case kHard: bits |= play::kHard; kind = 2; break;
    case kCrazy: bits |= play::kCrazy; kind = 4; break;
    case kHalfDouble: bits |= play::kHalfDouble; kind = 6; break;
    case kDouble: bits |= play::kDouble; kind = 5; break;
    case kBattle:
      if (stage_ <= 1) {
        bits |= play::kHard;
        kind = 2;
      } else {
        bits |= play::kCrazy;
        kind = 4;
      }
      break;
    case kDivision: bits |= play::kDivision; kind = 7; break;
    default: bits |= play::kNormal; break;
  }
  if (trace_ != nullptr) {
    static const char* const kFlags[7] = {"-n", "-h", "-c", "-hd", "-d", "-h", "-dv"};
    const char* flag = mode_ >= 0 && mode_ < 7 ? kFlags[mode_] : "-n";
    if (mode_ == kBattle) flag = stage_ <= 1 ? "-h" : "-c";
    trace_->push_back("RUN run " + std::to_string(song) + " " + flag);
    if (trace_layers_only_) return;
  }
  char name[16];
  std::snprintf(name, sizeof name, "t%03d", song);
  title_texture_ = host_.texture(std::string("png/title/") + name);
  title_ready_ = title_texture_.valid();
  sel_clock_ = 0;
  if (!run(song, bits, false, kind)) state_ = 0;
}

}  // namespace piu
