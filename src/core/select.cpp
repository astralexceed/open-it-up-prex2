// The Premiere 2's selection: the stage's pictures (state 10), the mode carousel (11 to
// 14), the song list (15 to 17) and the start of a song (18).

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "core/machine.h"

namespace piu {
namespace {

constexpr int kSelectTrack = 2;
constexpr int kSoundMove = 3, kChannelMove = 2;    
constexpr int kSoundRepeat = 16, kChannelRepeat = 4;
constexpr int kSoundGo = 4, kChannelGo = 3;
// The mode cards of 99.dat, by mode.
constexpr const char* kModeCards[7] = {"mm_ez", "mm_h", "mm_cz", "mm_hd", "mm_fd", "mm_bt", "mm_dv"};
// The stage pictures of the first stage, by mode.
constexpr const char* kModePictures[7] = {"0971", "0972", "0975", "0973", "0974", "0976", "0977"};
// The list's background, by mode.
constexpr const char* kListBgas[7] = {"099ehc", "099ehc", "099ehc", "099hd", "099fd", "099b", "099dv"};
// The list of stage.cfg, by mode (BATTLE: by stage).
constexpr int kModeList[7] = {kListNormal, kListHard, kListCrazy, kListHalfDouble, kListDouble, kListHard, kListDivision};
// The jackets of 90.dat: four to a texture, top left, top right, bottom left, bottom right.
constexpr const char* kJacketNames[37] = {"cd01", "cd02", "cd03", "cd03", "cd04", "cd05", "cd06", "cd07", "cd08", "cd09",
                                          "cd11", "cd12", "cd13", "cd14", "cd15", "cd16", "cd18", "cd19", "cd20", "cd21",
                                          "cd22", "cd23", "cd24", "cd25", "cd26", "cd06", "cd11", "cd26", "cd27", "cd28",
                                          "cd29", "cd30", "cd31", "cd32", "cd33", "cd34", "cd35"};
constexpr int kJacketSongs[37][4] = {
    {101, 102, 103, 104}, {105, 106, 107, 108}, {109, 110, 111, 226}, {0, 0, 0, 112},     {113, 114, 115, 116},
    {117, 118, 119, 201}, {202, 203, 204, 205}, {206, 207, 208, 210}, {211, 212, 213, 214}, {215, 216, 217, 218},
    {224, 225, 301, 302}, {303, 304, 305, 306}, {307, 308, 309, 310}, {311, 312, 313, 314}, {315, 316, 317, 318},
    {319, 320, 321, 322}, {327, 401, 402, 403}, {404, 405, 406, 407}, {408, 409, 410, 411}, {412, 413, 414, 415},
    {501, 502, 503, 504}, {505, 506, 507, 508}, {509, 510, 511, 512}, {513, 514, 515, 516}, {517, 0, 0, 0},
    {0, 0, 0, 329},       {0, 330, 0, 0},       {0, 0, 701, 702},     {703, 704, 705, 706}, {707, 708, 709, 710},
    {711, 712, 713, 714}, {715, 716, 717, 718}, {719, 720, 721, 722}, {723, 724, 725, 726}, {727, 728, 729, 730},
    {731, 732, 733, 734}, {735, 736, 0, 0}};

int countdown(unsigned since_reset, int from) { return from - static_cast<int>(since_reset / 240); }

}  // namespace

StageCfg parse_stage_cfg(const std::string& text) {
  // strtok on " \n\r\t" for the first word of each line; a T line goes on with ":\n\r",
  // an S line with " \n\r\t". MODE keeps where each list starts (up to nine) and END closes them.
  StageCfg cfg;
  int modes = 0;
  int first[9] = {};
  std::size_t at = 0;
  const auto token = [](const std::string& line, std::size_t& i, const char* separators) {
    while (i < line.size() && std::strchr(separators, line[i]) != nullptr) ++i;
    std::size_t j = i;
    while (j < line.size() && std::strchr(separators, line[j]) == nullptr) ++j;
    std::string word = line.substr(i, j - i);
    i = j < line.size() ? j + 1 : j;
    return word;
  };
  while (at < text.size()) {
    std::size_t end = text.find('\n', at);
    if (end == std::string::npos) end = text.size();
    const std::string line = text.substr(at, end - at);
    at = end + 1;
    std::size_t i = 0;
    const std::string head = token(line, i, " \n\r\t");
    if (head == "S") {
      StageSong song;
      song.level = std::atoi(token(line, i, " \n\r\t").c_str()) & 0xff;
      // The level stays as written (DIVISION's songs are 99): this program has no "- 10"
      // for levels over 11.
      if (song.level != 0) {
        song.flag = 1;
        song.id = std::atoi(token(line, i, " \n\r\t").c_str()) & 0xffff;
      }
      cfg.songs.push_back(song);
    } else if (head == "T") {
      StageTitle title;
      title.id = std::atoi(token(line, i, ":\n\r").c_str());
      title.bpm = static_cast<float>(std::atof(token(line, i, ":\n\r").c_str()));
      title.name = token(line, i, ":\n\r");
      cfg.titles.push_back(title);
    } else if (head == "MODE") {
      if (modes <= 8) first[modes++] = static_cast<int>(cfg.songs.size());
    }
  }
  for (int k = 0; k < kLists; ++k) {
    if (k + 1 < modes) {
      cfg.first[k] = first[k];
      cfg.count[k] = first[k + 1] - first[k];
    }
  }
  return cfg;
}


// ---- State 10: the stage's picture, 90 frames.

void Machine::stage_picture(Gl2D& gl) {
  draw_bga(gl, picture_, frame_count_++);
  if (frame_count_ < 90) return;
  frame_count_ = 0;
  state_ = 24;
}

// ---- The mode carousel.

int Machine::card_count() const { return (players_ & 3) == 3 ? 5 : 6; }

int Machine::place_mode(int place) const {
  const int n = card_count();
  place = ((place % n) + n) % n;
  if ((players_ & 3) == 3) {
    if (place == 3) return kBattle;
    if (place == 4) return kDivision;
    return place;
  }
  return place == 5 ? kDivision : place;
}

void Machine::mode_load() {
  host_.stop_track();
  static const char* const kMenus[4] = {"0991", "0991", "0992", "0993"};
  const int lang = config_.language >= 0 && config_.language < 4 ? config_.language : 0;
  load_bga(menu_, kMenus[lang]);
  load_bga(screen_, "099");
  load_bga(mode_bga_, "099a");
  static const char* const kDigits[4] = {"02", "02", "02_p", "02_s"};
  digits_ = host_.texture(std::string("png/099/") + kDigits[lang]);
  if (!digits_.valid()) digits_ = host_.texture(std::string("png/") + kMenus[lang] + "/" + kDigits[lang]);
  if (!digits_.valid()) digits_ = host_.texture("png/099/02");
  for (int m = 0; m < 7; ++m) mode_cards_[m] = host_.texture(std::string("png/99/") + kModeCards[m]);
  host_.play_track(kSelectTrack);
  select_t_ = 0;
  select_move_ = 0;
  select_dir_ = 0;
  select_place_ = 0;
  select_marked_ = false;
  since_reset_ = 0;
  stage_ = 0;
  std::memset(code5_, 0, sizeof code5_);
  std::memset(code3_, 0, sizeof code3_);
  std::memset(code6_, 0, sizeof code6_);
  state_ = 12;
}

void Machine::draw_mode_card(Gl2D& gl, int place) {
  const Texture& t = mode_cards_[place_mode(place)];
  const Texture& card = t.valid() ? t : white_;
  gl.tile(card.id, card.width, card.height, {-115, -88, 0.0390625f, 0.69140625f}, {115, -88, 0.9375f, 0.69140625f}, {115, 88, 0.9375f, 0},
          {-115, 88, 0.0390625f, 0});
}

void Machine::draw_jacket(Gl2D& gl, int place) {
  const int song = list_song(place);
  for (int e = 0; e < 37; ++e) {
    for (int j = 0; j < 4; ++j) {
      if (kJacketSongs[e][j] != song) continue;
      const Texture& jacket = jackets_[e].valid() ? jackets_[e] : white_;
      const float u0 = static_cast<float>(j % 2) * 0.5f, u1 = u0 + 0.5f;
      const float v0 = static_cast<float>(j / 2) * 0.375f, v1 = v0 + 0.375f;
      gl.tile(jacket.id, jacket.width, jacket.height, {-110, -81, u0, v1}, {110, -81, u1, v1}, {110, 81, u1, v0},
              {-110, 81, u0, v0});
      return;
    }
  }
}

void Machine::draw_carousel(Gl2D& gl, bool list, int dir, float alpha, int entry) {
  // Modes or list: eight cards around the middle one, at y = 318. d is the
  // move under way: +1 a frame after a step to the left, -1 after a step to the right.
  const int d = dir;
  const int s = d > 0 ? 1 : d < 0 ? -1 : 0;
  const double f = static_cast<double>(d) / 20.0;
  const auto card = [&](int place) {
    if (list) {
      draw_jacket(gl, place);
    } else {
      draw_mode_card(gl, place);
    }
  };
  const auto one = [&](int i, int x, double sc) {
    const double a = i > 0 ? alpha - (f + i) * 0.25 : alpha - (std::abs(i) - f) * 0.25;
    gl.color(1, 1, 1, static_cast<float>(a));
    gl.push();
    // On entry the cards spread out from the middle over 30 frames.
    if (entry >= 0) x = 320 + (x - 320) * std::min(entry, 30) / 30;
    gl.translate(static_cast<float>(x), 318);
    gl.scale(static_cast<float>(sc), static_cast<float>(sc));
    card(i + select_place_ + s);
    gl.pop();
  };
  for (int i = 4; i > 0; --i) {
    int x = 0;
    switch (i) {
      case 4: x = (s < 0 ? 2 * d : d) + 580; break;
      case 3: x = (s < 0 ? 2 * d : d) + 540; break;
      case 2: x = (s > 0 ? 2 * d : s < 0 ? 3 * d : d) + 500; break;
      default: x = (s > 0 ? 3 * d : s < 0 ? 6 * d : d) + 440; break;
    }
    one(i, x, 1.0 - (i + f) / 10.0);
  }
  for (int i = -4; i <= 0; ++i) {
    int x = 0;
    switch (i) {
      case -4: x = (s < 0 ? 2 * d : d) + 80; break;
      case -3: x = (s != 0 ? 2 * d : d) + 100; break;
      case -2: x = (s > 0 ? 3 * d : s < 0 ? 2 * d : d) + 140; break;
      case -1: x = (s > 0 ? 6 * d : s < 0 ? 3 * d : d) + 200; break;
      default: x = (s != 0 ? 6 * d : d) + 320; break;
    }
    double sc = 1.0 - (std::abs(i) - f) / 10.0;
    if (i == 0) {
      if (s > 0) sc = 1.0 - (i + f) / 10.0;
      if (s == 0 && select_marked_) sc = 1.1;
    }
    one(i, x, sc);
  }
  if (s == 0 && entry < 0) {
    draw_layer(gl, screen_, 0, 38);
    gl.color(1, 1, 1, alpha);
    gl.push();
    gl.translate(320, 318);
    if (select_marked_) gl.scale(1.1f, 1.1f);
    card(select_place_);
    gl.pop();
  }
  gl.color(1, 1, 1, 1);
}

void Machine::draw_countdown(Gl2D& gl, int seconds) {
  // (The caller sets the colour and the blend.)
  // Two digits of 02.TGA, the units at x = 590 and the tens 38 to their left.
  if (!digits_.valid() || seconds < 0) return;
  int value = seconds;
  int x = 590;
  for (int i = 0; i < 2; ++i) {
    const int dg = value % 10;
    const float u0 = static_cast<float>(dg % 5) * 0.1875f;
    const float v0 = static_cast<float>(dg / 5) * 0.15625f + 0.6328125f;
    const float u1 = u0 + 0.1875f, v1 = v0 + 0.15625f;
    const auto fx = static_cast<float>(x);
    gl.tile(digits_.id, digits_.width, digits_.height, {fx, 437 + 40, u0, v0}, {fx, 437, u0, v1}, {fx + 48, 437, u1, v1}, {fx + 48, 437 + 40, u1, v0});
    value /= 10;
    x -= 38;
  }
}

void Machine::select_join() {
  // The other player joins with a credit, except in DOUBLE.
  if (doubles() || !has_credit()) return;
  for (int p = 0; p < 2; ++p) {
    if ((players_ & (1u << p)) != 0) continue;
    if ((pressed_ & (input::kCenter << (p * input::kPlayer2Shift))) == 0) continue;
    spend_credit();
    players_ |= 1u << p;
    host_.play_sound(kSoundMove, kChannelMove, false);
  }
}

void Machine::select_codes() {
  // Each new panel goes into three buffers of each player (the last 5, 3 and 6
  // panels), then the codes are looked for. Any panel of a pad sounds 3/2, on top
  // of the carousel's own sounds.
  static constexpr std::uint8_t kCodes5[5][5] = {{16, 16, 8, 16, 8}, {8, 8, 16, 8, 1}, {8, 8, 16, 8, 16},
                                                 {8, 16, 8, 2, 1},   {16, 16, 8, 16, 2}};
  static constexpr std::uint8_t kCodes3[2][3] = {{8, 8, 8}, {16, 16, 16}};
  static constexpr std::uint8_t kCode6[6] = {8, 16, 8, 16, 8, 16};
  for (int p = 0; p < 2; ++p) {
    const std::uint32_t pad = pressed_ >> (p * input::kPlayer2Shift) & 0x1f;
    if ((players_ & (1u << p)) != 0) {
      for (const std::uint8_t bit : {1, 2, 4, 8, 16}) {
        if ((pad & bit) == 0) continue;
        std::memmove(&code5_[p][0], &code5_[p][1], 4);
        code5_[p][4] = bit;
        std::memmove(&code3_[p][0], &code3_[p][1], 2);
        code3_[p][2] = bit;
        std::memmove(&code6_[p][0], &code6_[p][1], 5);
        code6_[p][5] = bit;
      }
    }
    if (pad == 0) continue;
    const std::uint32_t was_players = players_, was_mods = mods_[p];
    std::uint32_t& m = mods_[p];
    const auto clear = [&] {
      std::memset(code5_[p], 0, sizeof code5_[p]);
      std::memset(code3_[p], 0, sizeof code3_[p]);
      std::memset(code6_[p], 0, sizeof code6_[p]);
    };
    for (int c = 0; c < 5; ++c) {
      if (std::memcmp(code5_[p], kCodes5[c], 5) != 0) continue;
      switch (c) {
        case 0: m &= ~0x100u; m ^= 0x10; break;  // VANISH
        case 1: m ^= 0x20; break;                  // MIRROR
        case 2:                                    // RANDOM, not in DIVISION
          if (mode_ != kDivision) {
            m &= ~0x100u;
            m ^= 0x40;
          }
          break;
        case 3: m ^= 0x80; break;                  // the arrows unseen
        default: m &= ~0x0eu; m ^= 0x200; break;   // RANDOM speed
      }
      clear();
      break;
    }
    for (int c = 0; c < 2; ++c) {
      if (std::memcmp(code3_[p], kCodes3[c], 3) != 0) continue;
      if (c == 0) {
        // The speed: x1, x2, x3, x4, x1... and RANDOM speed off.
        const std::uint32_t old = m;
        m &= 0xfffffdf1u;
        if ((old & 8) == 0) m ^= (old & 4) != 0 ? 8u : (old & 2) != 0 ? 4u : 2u;
      } else if (state_ == 17 && mode_ <= kCrazy) {
        // In the list: NORMAL, HARD and CRAZY in turn, with their lists.
        mode_ = mode_ == kNormal ? kHard : mode_ == kHard ? kCrazy : kNormal;
        list_ = mode_ == kNormal ? kListNormal : mode_ == kHard ? kListHard : kListCrazy;
        players_ = (players_ & 0xfffff80fu) | (mode_ == kNormal ? play::kNormal : mode_ == kHard ? play::kHard : play::kCrazy);
        preview_on_ = false;
        host_.stop_track();
        build_list();
        select_place_ = 0;
        select_t_ = 0;
        host_.play_sound(2, 1, false);
      }
      clear();
    }
    if (std::memcmp(code6_[p], kCode6, 6) == 0) {
      players_ &= 0xfff;
      m = 0;
      clear();
    }
    if (was_players != players_ || was_mods != mods_[p]) host_.play_sound(2, 1, false);
    host_.play_sound(kSoundMove, kChannelMove, false);
  }
}

namespace {
// The layer of 099A (modes) or of the list's 099xx by mode.
int mode_layer(int mode) {
  switch (mode) {
    case kHard: return 33;
    case kCrazy: return 34;
    case kHalfDouble: return 35;
    case kDouble: return 36;
    case kDivision: return 39;
    case kBattle: return 40;
    default: return 32;
  }
}
}  // namespace

void Machine::draw_mode_frame(Gl2D& gl) {
  // 099's layers 29 to 49 at frame 0, but 32-34 and 45; 46 at frame 420; 38 only
  // while the carousel moves.
  for (int layer = 29; layer < 50; ++layer) {
    if (layer == 32 || layer == 33 || layer == 34 || layer == 45) continue;
    if (layer == 38 && select_dir_ == 0) continue;
    draw_layer(gl, screen_, layer == 46 ? 420 : 0, layer);
  }
}

void Machine::draw_select_frame(Gl2D& gl) {
  // 099's layers 0-11 and 16-25, then the pads' arrows: lit (frame t % 30 + 300)
  // while held.
  for (int layer = 0; layer < 26; ++layer) {
    if (layer >= 12 && layer <= 15) continue;
    draw_layer(gl, screen_, 0, layer);
  }
  const int lit = select_move_ % 30 + 300;
  if (select_marked_) {
    draw_layer(gl, screen_, lit, 28);
    draw_layer(gl, screen_, lit, 15);
  } else {
    draw_layer(gl, screen_, 0, 28);
  }
  const std::uint32_t held = (held_ | held_ >> input::kPlayer2Shift) & 0x1f;
  if ((held & input::kUpLeft) != 0) draw_layer(gl, screen_, lit, 11);
  if ((held & input::kUpRight) != 0) draw_layer(gl, screen_, lit, 12);
  if ((held & input::kDownLeft) != 0) {
    draw_layer(gl, screen_, lit, 13);
    draw_layer(gl, screen_, lit, 26);
    draw_layer(gl, screen_, lit, 13);
  } else {
    draw_layer(gl, screen_, 0, 26);
  }
  if ((held & input::kDownRight) != 0) {
    draw_layer(gl, screen_, lit, 14);
    draw_layer(gl, screen_, lit, 27);
    draw_layer(gl, screen_, lit, 14);
  } else {
    draw_layer(gl, screen_, 0, 27);
  }
}

void Machine::draw_select_players(Gl2D& gl, bool list) {
  // Modes and list: each player's state from 0991-0993, frame t % 30.
  // Joined: 20/21 (list 23/24), marked 26/27; in DOUBLE the other side 29/30 (list);
  // waiting with a credit 17/18, without 14/15.
  const int t = select_move_ % 30;
  for (int p = 0; p < 2; ++p) {
    int layer = 0;
    if ((players_ & (1u << p)) != 0) {
      layer = select_marked_ ? 26 + p : (list ? 23 : 20) + p;
    } else if (list && doubles()) {
      layer = 29 + p;
    } else {
      layer = (has_credit() ? 17 : 14) + p;
    }
    draw_layer(gl, menu_, t, layer);
  }
}

void Machine::draw_echo(Gl2D& gl, bool list) {
  // Three growing, fading copies of the middle card, under the caller's
  // scale of 1.1.
  // Half the move counter (it goes up by 2 a frame): one frame of the echo a frame.
  const int f = (select_move_ / 2) % 50;
  gl.push();
  gl.scale(1.1f, 1.1f);
  gl.translate(291, list ? 285.0f : 289.0f);
  struct Echo {
    int below;
    float grow, fade;
  };
  static constexpr Echo kEchoes[3] = {{60, 150, 30}, {40, 100, 20}, {20, 50, 10}};
  for (const Echo& e : kEchoes) {
    if (f >= e.below) continue;
    gl.push();
    const float sc = static_cast<float>(f) / e.grow + 1.0f;
    gl.scale(sc, sc);
    gl.color(1, 1, 1, 1.0f - static_cast<float>(f) / e.fade);
    if (list) {
      draw_jacket(gl, select_place_);
    } else {
      draw_mode_card(gl, select_place_);
    }
    gl.pop();
  }
  gl.pop();
  gl.color(1, 1, 1, 1);
}

void Machine::mode_in(Gl2D& gl) {
  // 87 frames of entry: 099A's layer 32, 099's layers (t % 438 + 360) but 32-34
  // and 45 (38 only unmarked), the countdown at 20, the cards spreading out and, from
  // frame 20, the players.
  if ((pressed_ & input::kTest) != 0) {
    state_ = 22;
    return;
  }
  draw_layer(gl, mode_bga_, select_t_ % 230 + 13, 32);
  for (int layer = 0; layer < 50; ++layer) {
    if ((layer >= 32 && layer <= 34) || layer == 45 || (layer == 38 && select_marked_)) continue;
    draw_layer(gl, screen_, select_t_ % 438 + 360, layer);
  }
  gl.color(1, 1, 0, 1);
  gl.set_additive(true);
  draw_countdown(gl, 20);
  gl.set_additive(false);
  draw_carousel(gl, false, 0, 1.0f, select_t_);
  if (select_t_ >= 20) draw_select_players(gl, false);
  draw_mods(gl);
  draw_hud(gl);
  if (++select_t_ >= 87) {
    select_t_ = 0;
    select_move_ = 0;
    since_reset_ = 0;
    state_ = 13;
  }
}

void Machine::mode_play(Gl2D& gl) {
  if ((pressed_ & input::kTest) != 0) {
    state_ = 22;
    return;
  }
  int left = countdown(since_reset_, 20);
  const int n = card_count();
  const auto step = [&](int dir, bool repeat) {
    select_marked_ = false;
    select_dir_ = dir;
    select_place_ = dir == 1 ? (select_place_ + n - 1) % n : (select_place_ + 1) % n;
    select_move_ = 0;
    if (repeat) {
      host_.play_sound(kSoundRepeat, kChannelRepeat, false);
    } else {
      host_.play_sound(kSoundMove, kChannelMove, false);
    }
  };
  for (int p = 0; p < 2; ++p) {
    if ((players_ & (1u << p)) == 0) continue;
    const int sh = p * input::kPlayer2Shift;
    if ((pressed_ & (input::kCenter << sh)) != 0) {
      if (select_marked_) left = 0;
      select_marked_ = true;
      select_dir_ = 0;
      host_.play_sound(kSoundMove, kChannelMove, false);
    }
    if ((pressed_ & (input::kDownLeft << sh)) != 0) step(1, false);
    if ((pressed_ & (input::kDownRight << sh)) != 0) step(2, false);
    if (select_move_ > 22) {
      if ((held_ & (input::kDownLeft << sh)) != 0) step(1, true);
      if ((held_ & (input::kDownRight << sh)) != 0) step(2, true);
    }
  }
  select_join();
  select_codes();
  // The mode follows the card in the middle.
  mode_ = place_mode(select_place_);
  int d = 0;
  if (select_move_ < 20) d = select_dir_ == 1 ? select_move_ : select_dir_ == 2 ? -select_move_ : 0;
  draw_layer(gl, mode_bga_, select_t_ % 230, mode_layer(mode_));
  draw_mode_frame(gl);
  // glColor4f(1, 1, 0, 1), added to the screen.
  gl.color(1, 1, 0, 1);
  gl.set_additive(true);
  draw_countdown(gl, left < 0 ? 0 : left);
  gl.set_additive(false);
  draw_carousel(gl, false, d, 1.0f);
  if (select_marked_) {
    draw_echo(gl, false);
    draw_layer(gl, screen_, select_t_ % 30 + 300, 40);
    draw_layer(gl, screen_, select_t_ % 30 + 300, 39);
  }
  draw_select_players(gl, false);
  draw_select_frame(gl);
  draw_mods(gl);
  draw_hud(gl);
  ++select_t_;
  select_move_ += 2;
  if (left < 1) {
    // The mode's bit joins the players' word, its picture is
    // loaded and 4/3 sounds.
    mode_ = place_mode(select_place_);
    static constexpr std::uint32_t kModeBits[7] = {play::kNormal, play::kHard,   play::kCrazy,   play::kHalfDouble,
                                                   play::kDouble, play::kBattle, play::kDivision};
    players_ |= kModeBits[mode_];
    host_.play_sound(kSoundGo, kChannelGo, false);
    frame_count_ = 0;
    load_bga(picture_, kModePictures[mode_]);
    state_ = 14;
  }
}

void Machine::mode_out(Gl2D& gl) {
  // The mode's picture, frames 0 to 55 (the list goes on from 55), then the list of the
  // first stage.
  if ((pressed_ & input::kTest) != 0) {
    state_ = 22;
    return;
  }
  draw_bga(gl, picture_, frame_count_);
  if (frame_count_++ < 55) return;
  frame_count_ = 0;
  stage_ = 0;
  select_place_ = 0;
  select_marked_ = false;
  host_.stop_track();
  state_ = 24;
}

// ---- The song list.

int Machine::list_wrap(int i) const {
  const int n = static_cast<int>(list_songs_.size());
  if (n == 0) return 0;
  if (i < 0) i += n;
  if (i >= n) i -= n;
  return ((i % n) + n) % n;
}

int Machine::list_song(int i) const {
  return list_songs_.empty() ? 0 : list_songs_[static_cast<std::size_t>(list_wrap(i))].id;
}

int Machine::list_level(int i) const {
  return list_songs_.empty() ? 0 : list_songs_[static_cast<std::size_t>(list_wrap(i))].level;
}

void Machine::build_list() {
  // The available songs of the list.
  list_songs_.clear();
  const int first = stage_cfg_.first[list_], count = stage_cfg_.count[list_];
  for (int i = 0; i < count; ++i) {
    const auto k = static_cast<std::size_t>(first + i);
    if (k < stage_cfg_.songs.size() && k < available_.size() && available_[k] != 0) {
      list_songs_.push_back(stage_cfg_.songs[k]);
    }
  }
}

void Machine::list_load() {
  select_marked_ = false;
  select_place_ = 0;
  select_dir_ = 0;
  preview_on_ = false;
  select_move_ = 0;
  select_t_ = 0;
  since_reset_ = 0;
  host_.stop_track();
  if (stage_ == 0) available_.assign(stage_cfg_.songs.size(), 1);
  load_bga(screen_, "099");
  digits_ = host_.texture("png/099/02");
  if (stage_ >= 1 && stage_ <= 3) {
    load_bga(picture_, "lt0" + std::to_string(stage_));
  } else if (stage_ == 0) {
    load_bga(picture_, kModePictures[mode_ >= 0 && mode_ < 7 ? mode_ : 0]);
  }
  static const char* const kMenus[4] = {"0991", "0991", "0992", "0993"};
  const int lang = config_.language >= 0 && config_.language < 4 ? config_.language : 0;
  load_bga(menu_, kMenus[lang]);
  for (int e = 0; e < 37; ++e) jackets_[e] = host_.texture(std::string("png/90/") + kJacketNames[e]);
  load_bga(list_bga_, kListBgas[mode_ >= 0 && mode_ < 7 ? mode_ : 0]);
  list_ = kModeList[mode_ >= 0 && mode_ < 7 ? mode_ : 0];
  if (mode_ == kBattle) list_ = stage_ <= 1 ? kListHard : stage_ <= 3 ? kListCrazy : kListNormal;
  if (mode_ == kDivision) {
    mods_[0] &= 0xbf;
    mods_[1] &= 0xbf;
  }
  build_list();
  state_ = 16;
}

void Machine::list_in(Gl2D& gl) {
  if ((pressed_ & input::kTest) != 0) {
    state_ = 22;
    return;
  }
  // The picture goes on: the mode's from frame 55 in the first stage, the stage's
  // (TRY NEXT STAGE) from frame 120 in the next three; after them, the list's background.
  if (stage_ == 0) {
    draw_bga(gl, picture_, select_t_ + 55);
  } else if (stage_ <= 3) {
    draw_bga(gl, picture_, select_t_ + 120);
  } else {
    draw_layer(gl, list_bga_, select_t_ % 230 + 13, mode_layer(mode_));
  }
  ++select_t_;
  const int length = stage_ == 0 ? 20 : stage_ <= 3 ? 30 : 87;
  if (select_t_ >= length) {
    select_move_ = 0;
    select_dir_ = 0;
    select_t_ = 0;
    since_reset_ = 0;
    state_ = 17;
  }
  select_move_ = 0;
}

void Machine::list_play(Gl2D& gl) {
  int left = countdown(since_reset_, 60);
  if ((pressed_ & input::kTest) != 0) {
    state_ = 22;
    return;
  }
  // The list's background (099xx, by mode), the list's frame, the countdown, the
  // carousel, the players, the pads' frame, the HUD and the level; the echo when marked.
  draw_layer(gl, list_bga_, select_t_ % 230 + 13, mode_layer(mode_));
  for (int layer = 29; layer <= 44; ++layer) draw_layer(gl, screen_, 0, layer);
  if (mode_ <= kCrazy) {
    draw_layer(gl, screen_, select_t_ < 12 ? select_t_ + 510 : 522, 47 + mode_);
  } else {
    draw_layer(gl, screen_, 400, 45);
  }
  // glColor4f(1, 1, 0, 1), added to the screen.
  gl.color(1, 1, 0, 1);
  gl.set_additive(true);
  draw_countdown(gl, left < 0 ? 0 : left);
  gl.set_additive(false);
  int d = 0;
  if (select_dir_ == 1 && select_move_ < 20) {
    d = select_move_;
  } else if (select_dir_ == 2 && select_move_ < 20) {
    d = -select_move_;
  } else if (select_move_ > 60 && !preview_on_) {
    preview_on_ = true;
    host_.stop_track();
    host_.play_preview(list_song(select_place_));
  }
  draw_carousel(gl, true, d, 1.0f);
  draw_select_players(gl, true);
  draw_select_frame(gl);
  draw_mods(gl);
  draw_hud(gl);
  draw_level(gl);
  if (select_marked_) {
    if (select_move_ > 10 && !preview_on_) {
      preview_on_ = true;
      host_.stop_track();
      host_.play_preview(list_song(select_place_));
    }
    draw_echo(gl, true);
    draw_layer(gl, screen_, select_t_ % 30 + 300, 40);
    draw_layer(gl, screen_, select_t_ % 30 + 300, 39);
  }
  const int n = static_cast<int>(list_songs_.size());
  if (select_move_ > 3 && n > 0) {
    const auto step = [&](int dir, bool repeat) {
      preview_on_ = false;
      host_.stop_track();
      select_marked_ = false;
      select_dir_ = dir;
      select_place_ = dir == 1 ? (select_place_ == 0 ? n : select_place_) - 1 : (select_place_ + 1) % n;
      select_move_ = 0;
      if (repeat) {
        host_.play_sound(kSoundRepeat, kChannelRepeat, false);
      } else {
        host_.play_sound(kSoundMove, kChannelMove, false);
      }
    };
    for (int p = 0; p < 2; ++p) {
      if ((players_ & (1u << p)) == 0) continue;
      const int sh = p * input::kPlayer2Shift;
      if ((pressed_ & (input::kCenter << sh)) != 0) {
        if (p == 1) select_move_ = 0;
        if (select_marked_) {
          left = 0;
        } else {
          host_.play_sound(kSoundMove, kChannelMove, false);
        }
        select_marked_ = true;
        select_dir_ = 0;
        // P1's center sounds a second time (the binary calls it twice).
        if (p == 0) host_.play_sound(kSoundMove, kChannelMove, false);
      }
      if ((pressed_ & (input::kDownLeft << sh)) != 0) step(1, false);
      if ((pressed_ & (input::kDownRight << sh)) != 0) step(2, false);
      if (select_move_ > 18) {
        if ((held_ & (input::kDownLeft << sh)) != 0) step(1, true);
        if ((held_ & (input::kDownRight << sh)) != 0) step(2, true);
      }
    }
  }
  select_join();
  select_codes();
  if (left < 1) {
    select_t_ = 0;
    select_move_ = 0;
    host_.stop_track();
    host_.play_sound(kSoundGo, kChannelGo, false);
    state_ = 18;
    return;
  }
  ++select_t_;
  select_move_ += 2;
}

void Machine::run_start() {
  // TEST in this one frame sets the state to 0x10000 instead of the service's 0x16: no
  // state has that number, so the machine stops there (a bug of the original, kept).
  if ((pressed_ & input::kTest) != 0) {
    state_ = 0x10000;
    return;
  }
  // "run %d <mode>" with the marked song, and its title T%03d.
  // The flag adds its bit to the players' word (which keeps the mode's from the carousel).
  const int song = list_song(select_place_);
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
  char name[16];
  std::snprintf(name, sizeof name, "t%03d", song);
  title_texture_ = host_.texture(std::string("png/title/") + name);
  title_ready_ = title_texture_.valid();
  if (!run(song, bits, false, kind)) state_ = 0;
}

}  // namespace piu

namespace piu {

void Machine::draw_level(Gl2D& gl) {
  // At (328, 154) scaled 0.7, the game draws the marked song's level with font.tga's
  // big digits (32x31 cells of 8 a row from v = 0.3047), two digits 22 pixels apart.
  // Level 99 (DIVISION) is a picture of its own: two cells at u 0.8633-0.9414, v 0.1836-0.2539.
  if (!ui_.font.valid() || list_songs_.empty()) return;
  const int level = list_level(select_place_);
  gl.push();
  gl.translate(328, 154);
  gl.scale(0.7f, 0.7f);
  gl.color(1, 1, 1, 1);
  if (level == 99) {
    for (const int x : {5, -13}) {
      const auto fx = static_cast<float>(x);
      gl.tile(ui_.font.id, ui_.font.width, ui_.font.height, {fx, 31, 0.86328125f, 0.18359375f}, {fx, -5, 0.86328125f, 0.25390625f},
              {fx + 32, -5, 0.94140625f, 0.25390625f}, {fx + 32, 31, 0.94140625f, 0.18359375f});
    }
  } else {
    int value = level, x = 0;
    for (int i = 0; i < 2; ++i) {
      const int dg = value % 10;
      const float u0 = static_cast<float>(dg % 8) * 0.125f, v0 = static_cast<float>(dg / 8) * 0.12109375f + 0.3046875f;
      const float u1 = u0 + 0.125f, v1 = v0 + 0.12109375f;
      const auto fx = static_cast<float>(x);
      gl.tile(ui_.font.id, ui_.font.width, ui_.font.height, {fx, 31, u0, v0}, {fx, 0, u0, v1}, {fx + 32, 0, u1, v1}, {fx + 32, 31, u1, v0});
      value /= 10;
      x -= 22;
    }
  }
  gl.pop();
}

}  // namespace piu
