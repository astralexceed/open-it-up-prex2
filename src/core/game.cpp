// The Premiere 2's game: "run", the play with its scroll, judging, scoring and auto play,
// the ends of a stage, the results and the next stage.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include "core/machine.h"

namespace piu {
namespace {

// Judging windows by LEVEL, in 1/60 of a beat (distance = row - position).
constexpr int kWindows[3][4][2] = {{{-12, 7}, {-17, 12}, {-22, 17}, {-27, 22}},
                                   {{-10, 5}, {-15, 10}, {-20, 15}, {-25, 20}},
                                   {{-8, 3}, {-13, 8}, {-18, 13}, {-23, 18}}};
// The gain by LEVEL: minimum, maximum, first.
constexpr int kGain[3][3] = {{200, 1000, 500}, {100, 900, 300}, {0, 800, 100}};
constexpr int kGainLoss = -700;
constexpr int kLife = 500;
// The panels in the order the judge reads them: DL, DR, C, UL, UR, and their cells.
constexpr std::uint32_t kButtons[5] = {input::kDownLeft, input::kDownRight, input::kCenter, input::kUpLeft,
                                       input::kUpRight};
constexpr int kButtonCell[5] = {0, 4, 2, 1, 3};
// The cells' x (DL, UL, C, UR, DR) and their sprites (arrow542, 541, 545, 543, 544).
constexpr int kCellX[5] = {0, 48, 96, 144, 192};
constexpr int kCellSprite[5] = {2, 1, 5, 3, 4};
// The fields' x (single, then DOUBLE and HALFDOUBLE).
constexpr float kFieldX[2] = {28, 348};
constexpr float kDoubleFieldX[2] = {65, 312};
constexpr float kReceptorY = 376;
// Receptor flash and the judgment's scale over its 25 frames.
// (PREX 2's table: a quick flash that fades; its 9th value, the count 16's, is 0.)
constexpr float kFlashAlpha[9] = {0.0f, 1.0f, 0.9f, 0.8f, 0.7f, 0.6f, 0.4f, 0.2f, 0.0f};
constexpr float kJudgeScale[23] = {1.52f, 1.43f, 1.35f, 1.28f, 1.21f, 1.15f, 1.1f, 1.06f, 1.03f, 1.01f, 0.99f, 0.98f,
                                   0.97f, 0.98f, 0.99f, 1.35f, 1.3f, 1.25f, 1.2f, 1.15f, 1.1f, 1.05f, 1.0f};
constexpr int kJudgeX[3] = {160, 480, 320};

const Sp2& arrow_sheet(const Ui& ui, int cell) {
  switch (kCellSprite[cell % 5]) {
    case 1: return ui.arrow541;
    case 2: return ui.arrow542;
    case 3: return ui.arrow543;
    case 4: return ui.arrow544;
    default: return ui.arrow545;
  }
}

void sp2_piece(Gl2D& gl, const Sp2& sp2, int index) {
  if (index >= 0 && index < static_cast<int>(sp2.pieces.size())) draw_piece(gl, sp2.pieces[static_cast<std::size_t>(index)]);
}

int kind_of(std::uint32_t bits) {
  // The STX kinds: 1 -n, 2 -h, 4 -c, 5 -d, 6 -hd, 7 -dv.
  if ((bits & play::kDivision) != 0) return 7;
  if ((bits & play::kHalfDouble) != 0) return 6;
  if ((bits & play::kDouble) != 0) return 5;
  if ((bits & play::kCrazy) != 0) return 4;
  if ((bits & play::kHard) != 0) return 2;
  return 1;
}

}  // namespace

int Machine::column_player(int base) const {
  if (!doubles()) return base == 0 ? 0 : 1;
  return (players_ & play::kP1) != 0 ? 0 : 1;
}

int Machine::chart_rows() const {
  int n = 0;
  for (const auto& section : chart_.sections) {
    for (const StxPart& part : section) {
      for (const auto& row : part.rows) {
        for (const std::uint8_t c : row) {
          if (c != 0) {
            ++n;
            break;
          }
        }
      }
      break;  // the first part of each section
    }
  }
  return n;
}

// The modifiers change the whole chart before the song, one pass each over every row of
// every part (the parts of a section up to the first empty one; a part's count takes in its
// last, empty row), in the program's order. HALFDOUBLE: columns 0, 1, 8 and 9 cleared.
// COPY (of either player, not in the doubles): columns 0-4 copied over 5-9, whoever asked
// for it. MIRROR: in the doubles, of either player, 0<>8, 1<>9, 2<>7, 3<>5, 4<>6; otherwise
// P1 0<>3, 1<>4 and P2 5<>8, 6<>9. RANDOM (not in DIVISION): random_columns over the columns
// lo..hi, in the doubles once (DOUBLE 0-9, HALFDOUBLE 2-7) if either asked for it, otherwise
// P1 0-4 and P2 5-9 in turn.
void Machine::for_each_mod_row(const std::function<void(std::uint8_t*)>& fn) {
  for (auto& section : chart_.sections) {
    for (StxPart& part : section) {
      if (part.count() == 0) break;
      for (auto& row : part.rows) fn(row.data());
    }
  }
}

void Machine::random_columns(int lo, int hi) {
  // In each row five swaps of two columns drawn from lo..hi (two rand()s each, the
  // first column first); then the hold cells (11 body, 12 end) go back under a column whose
  // hold (10 start, 11 body) the row before left open, the first such column from lo, which
  // is then taken. The flags of the open holds carry over from row to row, part to part.
  const int n = hi - lo + 1;
  bool open[10] = {};
  for_each_mod_row([&](std::uint8_t* row) {
    for (int k = 0; k < 5; ++k) {
      const int a = lo + random_.next() % n;
      const int b = lo + random_.next() % n;
      std::swap(row[a], row[b]);
    }
    for (int c = lo; c <= hi; ++c) {
      if (row[c] != 11 && row[c] != 12) continue;
      for (int o = lo; o <= hi; ++o) {
        if (!open[o]) continue;
        open[o] = false;
        std::swap(row[c], row[o]);
        break;
      }
    }
    for (int c = lo; c <= hi; ++c) open[c] = row[c] == 10 || row[c] == 11;
  });
}

void Machine::clear_half_double() {
  if ((players_ & play::kHalfDouble) == 0) return;
  for_each_mod_row([](std::uint8_t* row) { row[0] = row[1] = row[8] = row[9] = 0; });
}

void Machine::apply_mods() {
  const std::uint32_t m1 = mods_[0], m2 = mods_[1];
  if ((m1 | m2) >> 8 & 0x10) {
    if (!doubles()) {
      for_each_mod_row([](std::uint8_t* row) { std::memcpy(row + 5, row, 5); });
    }
  }
  if (((m1 | m2) & 0x20) != 0) {
    if (doubles()) {
      for_each_mod_row([](std::uint8_t* row) {
        std::swap(row[0], row[8]);
        std::swap(row[1], row[9]);
        std::swap(row[2], row[7]);
        std::swap(row[3], row[5]);
        std::swap(row[4], row[6]);
      });
    } else {
      if ((m1 & 0x20) != 0) {
        for_each_mod_row([](std::uint8_t* row) {
          std::swap(row[0], row[3]);
          std::swap(row[1], row[4]);
        });
      }
      if ((m2 & 0x20) != 0) {
        for_each_mod_row([](std::uint8_t* row) {
          std::swap(row[5], row[8]);
          std::swap(row[6], row[9]);
        });
      }
    }
  }
  if (((m1 | m2) & 0x40) != 0 && mode_ != kDivision) {
    if (doubles()) {
      if ((players_ & play::kDouble) != 0) {
        random_columns(0, 9);
      } else {
        random_columns(2, 7);
      }
    } else {
      if ((m1 & 0x40) != 0) random_columns(0, 4);
      if ((m2 & 0x40) != 0) random_columns(5, 9);
    }
  }
}

bool Machine::run(int song, std::uint32_t bits, bool demo, int kind_override) {
  char name[16];
  std::snprintf(name, sizeof name, "%03d", song);
  const std::optional<std::string> json = host_.read_text(std::string("charts/") + name);
  if (!json) return false;
  players_ = bits;
  demo_ = demo;
  if (demo) players_ &= ~play::kDivision;
  std::optional<StxKind> kind = parse_stx(*json, kind_override > 0 ? kind_override : kind_of(players_));
  if (!kind) return false;
  chart_ = std::move(*kind);
  song_id_ = song;
  const int level = config_.level >= 0 && config_.level < 3 ? config_.level : 1;
  {
    // PREX 2 scales the windows with the first part's BPM over 120, so that they
    // keep their length in time: chopped, the first from the quotient as the FPU holds it,
    // the rest from it stored as a float (the same for every chart on the disc in double).
    const StxPart* first = chart_.part(0, 0);
    const double bpm = first != nullptr ? static_cast<double>(first->bpm()) : 120.0;
    const double ratio = bpm / 120.0;
    const double stored = static_cast<double>(static_cast<float>(ratio));
    for (int w = 0; w < 4; ++w) {
      for (int e = 0; e < 2; ++e) {
        const double k = (w == 0 && e == 0) ? ratio : stored;
        window_[w][e] = static_cast<int>(std::trunc(k * kWindows[level][w][e]));
      }
    }
  }
  gain_min_ = kGain[level][0];
  gain_max_ = kGain[level][1];
  gain_loss_ = kGainLoss;
  clear_half_double();
  load_bga(screen_, name);
  for (int k = 0; k < 2; ++k) {
    PlayerState& p = p_[k];
    // From the second stage on the totals stay (BATTLE starts every stage from nothing).
    const int total = stage_ != 0 && mode_ != kBattle ? p.total : 0;
    p = PlayerState{};
    p.total = total;
    // Only a player who plays starts with 500 of life; the other keeps 0.
    p.life = (players_ & (1u << k)) != 0 ? kLife : 0;
    p.gain = kGain[level][2];
    const StxPart* first = chart_.part(0, 0);
    p.factor = first != nullptr ? static_cast<double>(first->bpm()) * 60.0 / 14400.0 : 0.0;
    pos_[k] = 0;
    top_[k] = current_[k] = 0;
    found_section_[k] = 0;
    last_row48_[k] = -1;
    for (int& d : row_d_[k]) d = 200;  // a variable that is never written, plus 200
    speed_shown_[k] = 500;
    // Each player's speed from his modifiers (in DOUBLE both from the
    // player who plays); RANDOM speed changes them every 48 rows.
    const std::uint32_t m = mods_[doubles() ? column_player(0) : k];
    speed_random_[k] = (m & 8) != 0 ? 4000 : (m & 4) != 0 ? 3000 : (m & 2) != 0 ? 2000 : 1000;
  }
  // Every column's counters start at 0 (HALFDOUBLE: 24 for its unused columns).
  std::memset(flash_, 0, sizeof flash_);
  std::memset(press_, 0, sizeof press_);
  if ((players_ & play::kHalfDouble) != 0) {
    for (const int c : {0, 1, 8, 9}) flash_[c] = press_[c] = 24;
  }
  apply_mods();
  // PREX 2 puts TITLE\\Txxx.PNZ on the screen and then loads the song, so the
  // title stays up as long as the load takes; the port's load takes no time, so the title
  // stays for 1,200 ticks (5 s), then the music from 0. The demo shows no title and
  // starts at once.
  game_t_ = demo ? -4 : -1200;
  game_frames_ = 0;
  music_on_ = false;
  clock_running_ = false;
  last_song_ms_ = 0;
  ended_ = false;
  host_.stop_track();
  state_ = 12;
  return true;
}


void Machine::choose_part(PlayerState& p) {
  // The part of the next section whose ranges (head 0x10 to 0x5C, pairs other than 0, 0)
  // hold the player's counts; the last one wins.
  const int next = p.section_index + 1;
  if (next >= 50) return;
  const int values[10] = {p.section[0], p.section[1], p.section[2], p.section[3], p.section[4],
                          p.special2,   p.special3,   p.extra[0],   p.extra[1],   p.extra[2]};
  const auto& parts = chart_.sections[static_cast<std::size_t>(next)];
  for (std::size_t k = 0; k < parts.size(); ++k) {
    bool ok = true;
    for (int i = 0; i < 10 && ok; ++i) {
      const int lo = parts[k].field(0x10 + 8 * i), hi = parts[k].field(0x14 + 8 * i);
      if (lo == 0 && hi == 0) continue;
      if (values[i] < lo || values[i] > hi) ok = false;
    }
    if (ok) p.next_part = static_cast<int>(k);
  }
}

// The cells of a row of the part a player plays, or null past its end.
std::uint8_t* Machine::cell_row(const PlayerState& p, int r) {
  StxPart* part = chart_.part(p.section_index, p.part);
  if (part == nullptr || r < 0 || r >= part->count()) return nullptr;
  return part->rows[static_cast<std::size_t>(r)].data();
}

int Machine::part_count(const PlayerState& p) const {
  const StxPart* part = chart_.part(p.section_index, p.part);
  return part != nullptr ? part->count() : 0;
}

void Machine::judge(int player) {
  // The judge of a player (in DOUBLE and HALFDOUBLE, of the one who plays, over both
  // halves). The panels are the new presses of the frame (pad_new_, P1 in the low byte, P2 in
  // the next); a panel held (pad_held_) on a hold arrow (cells 10 start, 11 body, 12 end)
  // counts as a new press. Rows top..top+19 with their distances row_d_ (distance = row -
  // position, in 1/60 of a beat).
  const int h = 0;  // top, current and the distances are one set for both players
  PlayerState& p = p_[doubles() ? column_player(0) : player];
  p.judge = 0;
  const int top = top_[h];
  const int count = part_count(p);
  const auto d_of = [&](int r) { return row_d_[h][r - top]; };
  const auto in = [&](int w, int d) { return d > window_[w][0] && d < window_[w][1]; };
  if (doubles()) {
    for (int half = 0; half < 2; ++half) {
      for (int b = 0; b < 5; ++b) {
        const std::uint32_t bit = kButtons[b] << (half * input::kPlayer2Shift);
        const int cell = half * 5 + kButtonCell[b];
        if ((pad_held_ & bit) != 0) {
          // A held panel presses a hold arrow inside the PERFECT window.
          for (int r = top; r < top + 20; ++r) {
            if (!in(0, d_of(r))) continue;
            if (r >= count) break;
            const std::uint8_t v = cell_row(p, r)[cell];
            if (v == 10 || v == 11 || v == 12) {
              pad_new_ |= bit;
              break;
            }
          }
        }
        if ((pad_new_ & bit) == 0) continue;
        for (int r = top; r < top + 20; ++r) {
          const int d = d_of(r);
          int w = 0;
          while (w < 4 && !in(w, d)) ++w;
          if (w < 4 && r < count) {
            std::uint8_t* row = cell_row(p, r);
            const std::uint8_t v = row[cell];
            if (v != 0 && v < 128) {
              row[cell] = static_cast<std::uint8_t>(v + 128);
              // The row is complete when its ten cells are 0 or judged; else the press goes on
              // to the next row.
              bool complete = true;
              for (int k = 0; k < 10; ++k) {
                if (!(row[k] > 128 || row[k] == 0)) complete = false;
              }
              if (complete) {
                if (w < 2) {
                  // PERFECT and GREAT: the judged columns flash and the row is cleared.
                  for (int k = 0; k < 10; ++k) {
                    if (row[k] > 128) flash_[k] = 0;
                  }
                  for (int k = 0; k < 10; ++k) row[k] = 0;
                }
                p.judge = w + 1;
                break;
              }
            }
          }
          if (r >= count) break;
        }
      }
    }
    // MISS: the first of top..top+9 past the BAD window with a cell not judged.
    for (int r = top; r < top + 10 && r < count; ++r) {
      if (window_[3][0] <= d_of(r)) continue;
      std::uint8_t* row = cell_row(p, r);
      bool open = false;
      for (int k = 0; k < 10; ++k) {
        if (row[k] != 0 && row[k] < 128) open = true;
      }
      if (!open) continue;
      for (int k = 0; k < 10; ++k) {
        if (row[k] < 128) row[k] = static_cast<std::uint8_t>(row[k] + 128);
      }
      p.judge = 5;
      break;
    }
  } else if ((players_ & (play::kNormal | play::kHard | play::kDivision | play::kCrazy)) != 0) {
    const int base = player * 5;
    for (int b = 0; b < 5; ++b) {
      const std::uint32_t bit = kButtons[b] << (player * input::kPlayer2Shift);
      const int cell = base + kButtonCell[b];
      if ((pad_held_ & bit) != 0) {
        // A held panel presses a hold arrow that has reached the receptor (distance 0 or
        // less): unlike DOUBLE, not the PERFECT window.
        for (int r = top; r < top + 20; ++r) {
          if (d_of(r) > 0) continue;
          if (r >= count) break;
          const std::uint8_t v = cell_row(p, r)[cell];
          if (v == 10 || v == 11 || v == 12) {
            pad_new_ |= bit;
            break;
          }
        }
      }
      if ((pad_new_ & bit) == 0) continue;
      for (int r = top; r < top + 20; ++r) {
        const int d = d_of(r);
        int w = 0;
        while (w < 4 && !in(w, d)) ++w;
        if (w == 4) {
          if (r >= count) break;
          continue;
        }
        if (r >= count) break;
        std::uint8_t* row = cell_row(p, r);
        std::uint8_t& c = row[cell];
        if (c == 0 || c >= 128) continue;  // (the program reads the next row first)
        if (c == 2 || c == 3) {
          // DIVISION's special arrows: counted, the column flashes, the next section's part
          // is chosen and the cell is cleared.
          p.flag = 0;
          if (c == 2) ++p.special2;
          if (c == 3) ++p.special3;
          flash_[cell] = 0;
          p.next_part = 0;
          choose_part(p);
          c = 0;
        } else {
          c = static_cast<std::uint8_t>(c + 128);
        }
        bool complete = true;
        for (int k = base; k < base + 5; ++k) {
          const std::uint8_t v = row[k];
          if (!(v > 128 || v == 0 || v == 2 || v == 3 || v == 4)) complete = false;
        }
        const int j = w + 1;
        if (!complete) {
          p.pending = j;
          break;
        }
        p.judge = j;
        if (p.pending > p.judge) {
          p.judge = p.pending;
          p.pending = 0;
        }
        if (j <= 2 && (p.judge == 1 || p.judge == 2)) {
          for (int k = base; k < base + 5; ++k) {
            if (row[k] > 128) flash_[k] = 0;
          }
          // PERFECT clears every judged cell of the row, GREAT only the judged arrows (129).
          for (int k = base; k < base + 5; ++k) {
            if (j == 1 ? row[k] > 128 : row[k] == 129) row[k] = 0;
          }
        }
        break;
      }
    }
    // MISS: none while the row under the receptors is a section's first. The first of
    // top..top+8 past the BAD window with an arrow (1) or a hold cell not judged.
    for (int r = top; r < top + 9 && current_[h] != 0 && r < count; ++r) {
      if (window_[3][0] <= d_of(r)) continue;
      std::uint8_t* row = cell_row(p, r);
      bool open = false;
      for (int k = base; k < base + 5; ++k) {
        const std::uint8_t v = row[k];
        if (v == 1 || v == 10 || v == 11 || v == 12) open = true;
      }
      if (!open) continue;
      for (int k = base; k < base + 5; ++k) {
        if (row[k] < 128) row[k] = static_cast<std::uint8_t>(row[k] + 128);
      }
      p.judge = 5;
      p.pending = 0;
      break;
    }
  }
  if (p.seen2 != p.special2) p.judge = 6;
  if (p.seen3 != p.special3) p.judge = 7;
  p.seen2 = p.special2;
  p.seen3 = p.special3;
  score(p);
}

void Machine::score(PlayerState& p) {
  // The end of 2933c. PREX 2 dropped the Premiere 2's combo bonus (100 a step): a PERFECT
  // is 1,000 and a GREAT 500, each 1,000 more from a combo of 4. A GOOD keeps the combo.
  switch (p.judge) {
    case 1:
    case 2: {
      const int k = p.judge - 1;
      ++p.counts[k];
      ++p.section[k];
      ++p.combo;
      p.miss_combo = 0;
      if (p.combo >= 4) p.score += 1000;
      p.score += k == 0 ? 1000 : 500;
      p.life += p.gain * (k == 0 ? 12 : 10) / 1000;
      p.gain += k == 0 ? 20 : 16;
      break;
    }
    case 3:
      ++p.counts[2];
      ++p.section[2];
      p.miss_combo = 0;
      break;
    case 4:
      ++p.counts[3];
      ++p.section[3];
      p.combo = 0;
      p.miss_combo = 0;
      p.life -= 50;
      p.gain += gain_loss_ / 2;
      break;
    case 5:
      ++p.counts[4];
      ++p.section[4];
      p.combo = 0;
      ++p.miss_combo;
      p.life += -(p.life * 500 / 2000) - 20;
      p.gain += gain_loss_;  // the whole loss (a BAD takes half)
      break;
    default:
      break;
  }
  if (p.judge >= 1 && p.judge <= 7) {
    p.shown = p.judge;
    p.shown_timer = p.judge >= 6 ? 40 : 25;
  }
  if (p.combo > p.max_combo) p.max_combo = p.combo;
  if (p.gain < gain_min_) {
    p.gain = gain_min_;
  } else if (p.gain > gain_max_) {
    p.gain = gain_max_;
  }
  const int total = p.counts[0] + p.counts[1] + p.counts[2] + p.counts[3] + p.counts[4];
  if (total == 0) return;
  double sum = p.counts[0] + p.counts[1] * static_cast<double>(0.9f) + p.counts[2] * static_cast<double>(0.6f) +
               p.counts[3] * -0.5 + p.counts[4] * -1.0;
  if (config_.game_mode != 1) sum += p.max_combo * static_cast<double>(0.03f);
  p.ratio = static_cast<float>(sum / total);
}

void Machine::auto_play(int player) {
  // Every row of top..top+19 that has reached the receptor (distance 0 or less)
  // presses its arrows (1) and hold cells (10, 11, 12): in DOUBLE all ten columns, the
  // second half on P2's bits.
  const int h = 0;  // top, current and the distances are one set for both players
  const PlayerState& p = p_[doubles() ? column_player(0) : player];
  const int count = part_count(p);
  for (int r = top_[h]; r < top_[h] + 20 && r < count; ++r) {
    if (row_d_[h][r - top_[h]] > 0) continue;
    const std::uint8_t* row = cell_row(p, r);
    const int from = doubles() ? 0 : player * 5, to = doubles() ? 10 : from + 5;
    for (int k = from; k < to; ++k) {
      const std::uint8_t v = row[k];
      if (v != 1 && v != 10 && v != 11 && v != 12) continue;
      const int half = k / 5, cell = k % 5;
      for (int b = 0; b < 5; ++b) {
        if (kButtonCell[b] == cell) pad_new_ |= kButtons[b] << (half * input::kPlayer2Shift);
      }
    }
  }
}

void Machine::update_speed(int player) {
  // Each frame before the field: the factor of the part the player
  // plays (bpm * 60 / 14400, 1/60 of a beat a tick) and the speed the shown one goes to (the
  // part's speed per 1000 times the player's, chopped). In DOUBLE the other copies it.
  PlayerState& p = p_[player];
  const StxPart* part = chart_.part(p.section_index, p.part);
  if (part == nullptr) return;
  p.factor = static_cast<double>(part->bpm()) * 60.0 / 14400.0;
  const int speed = part->speed();
  speed_goal_[player] = speed == 0 ? speed_random_[player]
                                   : static_cast<int>(std::trunc(static_cast<double>(speed) / 1000.0 * speed_random_[player]));
  if (doubles()) speed_goal_[player ^ 1] = speed_goal_[player];
}

void Machine::draw_field(Gl2D* gl, int base) {
  // Called with the field's x already applied (28 / 348; DOUBLE 65): moves the
  // player's position, finds the row under the receptors (current) and keeps the
  // distances of 20 rows from top = current - 10 for the judge, drawing
  // every row down to y = -60. The rows of the next section follow the last one of this.
  // current, top and the distances are one set for both players, as in the program. With no
  // Gl2D it only moves (tests).
  static constexpr int kRowX[5] = {0, 49, 98, 147, 196};
  // The holds' strips of arrowETC.sp2: DL and DR blue (12, 13), UL and UR red (14, 15), C
  // yellow (16, 17); the first of each pair is the head's and the tail's, the second the body's.
  static constexpr int kHoldEnd[5] = {12, 14, 16, 14, 12};
  const int k_player = doubles() ? column_player(0) : base / 5;
  PlayerState& p = p_[k_player];
  double& pos = pos_[base / 5];
  const int speed = speed_shown_[base / 5];
  const auto spd_f = static_cast<double>(static_cast<float>(speed));
  if (gl != nullptr) gl->color(1, 1, 1, 1);
  int sec = p.section_index;
  int at = p.part;
  StxPart* cur = chart_.part(sec, at);
  pos += static_cast<double>(game_dt_) * p.factor;
  {
    const double from_start = cur != nullptr ? static_cast<double>(cur->start()) * 2.4 * p.factor : 0.0;
    int b = static_cast<int>(pos - from_start);
    while (b < 0) b += 60;
    b %= 60;
    const double rest = pos - from_start;
    beat_ = rest == 0.0 ? 0 : static_cast<int>(static_cast<float>(60.0 - static_cast<double>(b)));
  }
  // The arrows' frame: the position chopped, % 60 / 10 (negative positions would read before
  // the frames in the program; kept at 0..5).
  int phase = static_cast<int>(pos) % 60 / 10;
  if (phase < 0) phase += 6;
  phase_ = phase;
  if (cur == nullptr) return;
  int switched_start = 0;  // the start of the last section the rows went on into
  float found = 0;
  int idx = top_[0];
  float d = static_cast<float>(static_cast<double>(cur->start() + switched_start) * 2.4 * p.factor - pos +
                               static_cast<double>(idx) * 60.0 / static_cast<double>(cur->rows_per_beat()));
  const std::uint32_t mods = mods_[k_player];
  while (true) {
    if (d > -5.0f && d < 5.0f) {
      found = static_cast<float>(static_cast<double>(d) - 4.0);
      last_current_ = current_[0];
      current_[0] = idx;
      found_section_[0] = sec;
    }
    if (chart_.count(sec, at) == 0) break;
    if (chart_.count(sec + 1, 0) == 0 && chart_.count(sec, at) <= idx) break;
    top_[0] = current_[0] <= 10 ? 0 : current_[0] - 10;
    if (static_cast<unsigned>(current_[0] + 10) > static_cast<unsigned>(idx) &&
        static_cast<unsigned>(idx - top_[0]) < 20u) {
      row_d_[0][idx - top_[0]] = static_cast<int>(d);
    }
    const float y = static_cast<float>(376.0 - static_cast<double>(speed) * static_cast<double>(d) / 1000.0);
    StxPart* part = chart_.part(sec, at);
    const int rpb = part != nullptr ? part->rows_per_beat() : 1;
    std::uint8_t* row = part != nullptr && idx < part->count() ? part->rows[static_cast<std::size_t>(idx)].data() : nullptr;
    const std::uint8_t* prev = part != nullptr && idx >= 1 && idx - 1 < part->count() ? part->rows[static_cast<std::size_t>(idx - 1)].data() : nullptr;
    if (gl != nullptr) {
      gl->push();
      gl->translate(0, y);
      float alpha = 1.0f;
      if ((mods & 0x10) != 0 && y > 196.0f) alpha = static_cast<float>((256.0 - static_cast<double>(y)) / 60.0);  // VANISH
      gl->color(1, 1, 1, std::max(0.0f, std::min(1.0f, alpha)));
      if ((mods & 0x80) != 0) gl->color(1, 1, 1, 0);
    }
    if (row != nullptr && idx == current_[0]) {
      for (int k = 0; k < 5; ++k) {
        const std::uint8_t v = row[base + k];
        if (v == 2 || v == 130 || v == 3 || v == 131) p.flag = 0;
      }
    }
    for (int k = 0; k < 5 && row != nullptr; ++k) {
      if (gl != nullptr && k > 0) gl->translate(static_cast<float>(kRowX[k]), 0);
      std::uint8_t& v = row[base + k];
      if (v != 0) {
        const Sp2& sheet = arrow_sheet(ui_, k);
        if (v == 1 || v == 129) piece(gl, sheet, phase);
        if (v == 2 || v == 130) piece(gl, arrow_etc_, phase + 6);
        if (v == 3 || v == 131) piece(gl, arrow_etc_, phase);
        if (v == 4) {
          p.flag = 1;
          v = 0;
        }
        const int e = speed - 1000;
        const double r_ext = 60.0 / static_cast<double>(rpb);
        const auto r_f = static_cast<double>(static_cast<float>(r_ext));
        const auto tail_of = [&](double r) { return static_cast<int>(std::trunc(-(r * (static_cast<double>(e) / 1000.0)) - 1.0)); };
        // The head: its strip from r up to one row's length below, then the arrow. The center's
        // is only drawn while not judged (10, not 138), and UR's reaches speed / 1000 lower
        // instead of 1 (both as the program has them).
        if (v == 10 || (v == 138 && k != 2)) {
          const int low = k == 3 ? static_cast<int>(std::trunc(-(r_ext * (static_cast<double>(e) / 1000.0)) - static_cast<double>(speed) / 1000.0))
                                 : tail_of(r_ext);
          strip(gl, arrow_etc_, kHoldEnd[k], static_cast<int>(std::trunc(r_f)), low);
          piece(gl, sheet, phase);
        }
        const int before = prev != nullptr ? prev[base + k] : 0;
        const auto clip = [&](int end_piece, int body_piece) {
          // The row before is empty (the hold's start was judged and cleared, or is gone): the
          // strip is cut at the receptor (390 and 407 from this row's y). Only while the row
          // is still above it (d > 0) and over the first limit.
          const float rr = static_cast<float>(60.0 / static_cast<double>(static_cast<float>(rpb)));
          const double len = static_cast<double>(rr) * spd_f / 1000.0;
          const float ny = -y;
          const auto lim1 = static_cast<float>(static_cast<double>(ny) + 390.0 - len);
          const auto lim2 = static_cast<float>(static_cast<double>(ny) + 407.0 - len);
          if (!(d > lim1) || !(0.0f < d)) return false;
          if (gl != nullptr) gl->translate(0, static_cast<float>(len));
          const int a = static_cast<int>(std::trunc(lim1));
          strip(gl, arrow_etc_, body_piece, tail_of(r_ext), a);
          strip(gl, arrow_etc_, end_piece, static_cast<int>(std::trunc(lim2)), a);
          if (gl != nullptr) gl->translate(0, -static_cast<float>(r_ext * spd_f / 1000.0));
          return true;
        };
        const auto joined = [&](int strip_piece) {
          // The row before has a cell: the strip from this row up to it.
          const auto up = static_cast<float>(r_ext * spd_f / 1000.0);
          if (gl != nullptr) gl->translate(0, up);
          strip(gl, arrow_etc_, strip_piece, tail_of(r_f), static_cast<int>(std::trunc(r_ext)));
          if (gl != nullptr) gl->translate(0, -up);
        };
        if ((v == 11 || v == 139) && before != 10 && before != 138) {
          // The body (not drawn under the head, whose strip covers it).
          if (before != 0) {
            joined(kHoldEnd[k] + 1);
          } else {
            clip(kHoldEnd[k], kHoldEnd[k] + 1);
          }
        }
        if (v == 12 || v == 140) {
          // The tail: like the body with the head's strip (twice when cut), then the arrow.
          bool arrow = true;
          if (before != 0) {
            joined(kHoldEnd[k]);
          } else {
            arrow = clip(kHoldEnd[k], kHoldEnd[k]);
          }
          if (arrow) piece(gl, sheet, phase);
        }
      }
      if (gl != nullptr && k > 0) gl->translate(-static_cast<float>(kRowX[k]), 0);
    }
    if (gl != nullptr) gl->pop();
    ++idx;
    if (y <= -60.0f) break;
    if (chart_.count(sec, 0) <= idx && chart_.count(sec + 1, 0) != 0) {
      // The rows of the next section, in the part the player will play (DIVISION's bug: the
      // end is the count of part 0).
      at = p.next_part;
      idx = 0;
      ++sec;
      const StxPart* np = chart_.part(sec, at);
      switched_start = np != nullptr ? np->start() : 0;
      d = static_cast<float>(static_cast<double>(switched_start) * 2.4 + static_cast<double>(d));
    } else {
      d = static_cast<float>(60.0 / static_cast<double>(rpb) + static_cast<double>(d));
    }
  }
  // Every 48 rows, RANDOM speed draws a new speed (both from either player in DOUBLE).
  if (current_[0] % 48 == 0 && current_[0] != last_current_) {
    const bool r1 = (mods_[0] >> 8 & 2) != 0, r2 = (mods_[1] >> 8 & 2) != 0;
    if (doubles()) {
      if (r1 || r2) speed_random_[0] = speed_random_[1] = (random_.next() % 4 + 1) * 1000;
    } else {
      if (r1) speed_random_[0] = (random_.next() % 4 + 1) * 1000;
      if (r2) speed_random_[1] = (random_.next() % 4 + 1) * 1000;
    }
  }
  // The next section starts when its first row is under the receptors.
  if (current_[0] == 0 && found_section_[0] != p.section_index && (!doubles() || base == 0)) {
    ++p.section_index;
    p.part = p.next_part;
    current_[0] = top_[0] = 0;
    const double restart = -3.0 - static_cast<double>(found) + static_cast<double>(switched_start) * 2.4;
    if (doubles()) pos_[0] = pos_[1] = restart;
    pos = restart;
    if ((players_ & play::kP1) != 0) update_speed(0);
    if ((players_ & play::kP2) != 0) update_speed(1);
    p.lead = 0;
    if ((players_ & play::kDivision) != 0) {
      if (const StxPart* np = chart_.part(p.section_index, p.part)) {
        if (np->field(0x38) > np->field(0x40)) p.lead = 1;
        if (np->field(0x38) < np->field(0x40)) p.lead = 2;
      }
    }
    // A variable plus 200, but the variable is never written, so 200.
    for (int& v : row_d_[0]) v = 200;
    top_[0] = current_[0] = 0;
    std::memset(p.section, 0, sizeof p.section);
    p.special2 = p.special3 = 0;
    p.extra[0] = p.extra[1] = p.extra[2] = 0;
    p.seen2 = p.seen3 = 0;
    p.next_part = 0;
  }
}

void Machine::piece(Gl2D* gl, const Sp2& sheet, int index) {
  if (gl != nullptr) sp2_piece(*gl, sheet, index);
}

void Machine::strip(Gl2D* gl, const Sp2& sheet, int index, int a, int b) {
  // The piece's columns stretched from y = b (its top texture row) to y = a.
  if (gl != nullptr && index >= 0 && index < static_cast<int>(sheet.pieces.size())) {
    draw_strip(*gl, sheet.pieces[static_cast<std::size_t>(index)], a, b);
  }
}

void Machine::draw_receptors(Gl2D& gl, int base) {
  // Called with the field's receptors already at (x, 376). For 16 frames after a press,
  // the column's piece 6 grown from 0.8 by 0.01875 a frame about its centre, alpha
  // kFlashAlpha[count / 2]; the blend is the caller's (normal). Then, for 24 frames after a
  // PERFECT or GREAT, added to the screen at alpha 1 - n/24 and grown by 1 + n/100, arrowf's
  // ring of the column (about (32, 32)) and the column's arrow in its current frame (about
  // (27, 27)), both from (2, 5). The program counts the stars up first, then draws them.
  static constexpr int kPressX[5] = {3, 51, 101, 145, 194};
  static constexpr int kPressY[5] = {3, 3, 2, 3, 3};
  static constexpr int kPressCentre[5][2] = {{25, 25}, {22, 25}, {25, 25}, {25, 25}, {25, 30}};
  static constexpr int kStarDraw[5] = {0, 2, 4, 3, 1};
  static constexpr int kArrowNudge[5][2] = {{-1, -1}, {-2, -3}, {-2, -3}, {-4, -4}, {-2, -2}};
  static constexpr int kRowX[5] = {0, 49, 98, 147, 196};
  gl.push();
  for (const int k : {0, 2, 4, 3, 1}) {
    if (press_[base + k] >= 16) continue;
    const int c = ++press_[base + k];
    gl.color(1, 1, 1, kFlashAlpha[c / 2]);
    gl.push();
    gl.translate(static_cast<float>(kPressX[k]), static_cast<float>(kPressY[k]));
    const auto s = static_cast<float>(static_cast<double>(c) * 0.01875 + 0.8);
    gl.translate(static_cast<float>(kPressCentre[k][0]), static_cast<float>(kPressCentre[k][1]));
    gl.scale(s, s);
    gl.translate(-static_cast<float>(kPressCentre[k][0]), -static_cast<float>(kPressCentre[k][1]));
    sp2_piece(gl, arrow_sheet(ui_, k), 6);
    gl.pop();
  }
  gl.color(1, 1, 1, 1);
  gl.pop();
  for (const int k : {0, 2, 4, 3, 1}) {
    if (flash_[base + k] < 24) ++flash_[base + k];
  }
  gl.push();
  gl.translate(2, 5);
  gl.set_additive(true);
  for (const int k : kStarDraw) {
    const int n = flash_[base + k];
    if (n >= 24) continue;
    gl.push();
    gl.translate(static_cast<float>(kRowX[k]), 0);
    gl.color(1, 1, 1, static_cast<float>(1.0 - static_cast<double>(n) / 24.0));
    const auto s = static_cast<float>(static_cast<double>(n) / 100.0 + 1.0);
    gl.push();
    gl.translate(32, 32);
    gl.scale(s, s);
    gl.translate(-32, -32);
    if (k < static_cast<int>(arrowf_.pieces.size())) draw_spr_piece_up(gl, arrowf_.pieces[static_cast<std::size_t>(k)]);
    gl.pop();
    gl.push();
    gl.translate(static_cast<float>(kArrowNudge[k][0]), static_cast<float>(kArrowNudge[k][1]));
    gl.translate(27, 27);
    gl.scale(s, s);
    gl.translate(-27, -27);
    sp2_piece(gl, arrow_sheet(ui_, k), phase_);
    gl.pop();
    gl.pop();
  }
  gl.set_additive(false);
  gl.color(1, 1, 1, 1);
  gl.pop();
}

void Machine::draw_battle(Gl2D& gl) {
  // BATTLE's board under the fields. BT_MC01 (its first piece's size, w x h) at
  // (320 - w/2, -340), stretched 1.2 tall about its centre; then, with its texture
  // (BT_MC.tga), three numbers under it, bobbing with the beat: P1's max combo at
  // (256, 70 + beat % 60 / 10), the sign of who leads at (337, 70 + (60 - beat) % 60 / 10)
  // (0 behind, 1 even, 2 ahead) and P2's max combo at (408, 70 + beat % 60 / 10).
  // Digits: 40x48, 6 a row from v = 0.63672, three of them 34 apart to the left.
  const Spr& board = battle_[1];
  if (board.pieces.empty()) return;
  const SprPiece& first = board.pieces[0];
  const float w = std::floor(first.w / 2), h = std::floor(first.h / 2);
  gl.color(1, 1, 1, 1);
  gl.push();
  gl.translate(320 - w, -340);
  gl.translate(w, h);
  gl.scale(1, 1.2f);
  gl.translate(-w, -h);
  draw_spr(gl, board);
  gl.pop();
  const TextureId tex = first.texture.id;
  if (!first.texture.valid()) return;
  const auto cell = [&](float u0, float v0, float u1, float v1) {
    gl.tile(tex, first.texture.width, first.texture.height, {0, 48, u0, v0}, {0, 0, u0, v1}, {40, 0, u1, v1},
            {40, 48, u1, v0});
  };
  const auto number = [&](int value) {
    gl.push();
    for (int i = 0; i < 3; ++i) {
      const int d = value % 10;
      const float u0 = static_cast<float>(d % 6) * 0.15625f, v0 = static_cast<float>(d / 6) * 0.1875f + 0.63672f;
      cell(u0, v0, u0 + 0.15625f, v0 + 0.1875f);
      value /= 10;
      gl.translate(-34, 0);
    }
    gl.pop();
  };
  const int a = p_[0].max_combo, b = p_[1].max_combo;
  gl.push();
  gl.translate(256, 70.0f + static_cast<float>(beat_ % 60 / 10));
  number(a);
  gl.pop();
  gl.push();
  gl.translate(337, 70.0f + static_cast<float>((60 - beat_) % 60 / 10));
  gl.translate(-34, 0);
  const int sign = a < b ? 0 : a == b ? 1 : 2;
  const float u0 = sign == 0 ? 0.625f : 0.78125f;
  const float u1 = sign == 2 ? u0 - 0.15625f : u0 + 0.15625f;
  cell(u0, 0.82421875f, u1, 0.82421875f + 0.1875f);
  gl.pop();
  gl.push();
  gl.translate(408, 70.0f + static_cast<float>(beat_ % 60 / 10));
  number(b);
  gl.pop();
}

void Machine::draw_stage(Gl2D& gl) {
  // In the game: the stage's sign at the top, m01.spr on the 1st stage (m05 in EVENT),
  // m02 on the 2nd, m04 on the 3rd (m03 is never shown) and m05 on the extra one; in DOUBLE
  // 279 further left. In the demo, arrow542's DEMO PLAY at (120, 20) and (520, 20), blinking.
  const Spr* sign = nullptr;
  switch (stage_) {
    case 0: sign = config_.game_mode == 1 ? &stage_sign_[5] : &stage_sign_[1]; break;
    case 1: sign = &stage_sign_[2]; break;
    case 2: sign = &stage_sign_[4]; break;
    case 3: sign = &stage_sign_[5]; break;
    default: break;
  }
  if (sign != nullptr) {
    gl.push();
    if ((players_ & play::kHalfDouble) == 0 && (players_ & play::kDouble) != 0) gl.translate(-279, 0);
    draw_spr(gl, *sign);
    gl.pop();
  }
  if (demo_ && 21 < static_cast<int>(ui_.arrow542.pieces.size())) {
    if (steady_hud_) {
      // Anti screen burn: blends like the two frames together (0.5 * yellow + 0.5 * half black).
      gl.color(0.6667f, 0.6667f, 0.1333f, 0.75f);
    } else if ((game_frames_ & 1) != 0) {
      gl.color(1, 1, 0.2f, 1);
    } else {
      gl.color(0, 0, 0, 0.5f);
    }
    gl.push();
    gl.translate(120, 20);
    draw_piece(gl, ui_.arrow542.pieces[21]);
    gl.translate(400, 0);
    draw_piece(gl, ui_.arrow542.pieces[21]);
    gl.pop();
  }
}

void Machine::draw_frame(Gl2D& gl, int base) {
  // The receptors' frame. Single: 01.spr (P2's moved 320 to the right) and, while the
  // beat has more than 40 of its 60 to go, 02.spr added on top. DOUBLE: w01.spr and w02.spr,
  // the whole of both halves; the program draws them once for each half (twice, kept).
  // HALFDOUBLE: none.
  gl.color(1, 1, 1, 1);
  gl.push();
  if (doubles()) {
    if ((players_ & play::kDouble) != 0) {
      draw_spr(gl, hud_w_[1]);
      if (beat_ > 40) draw_spr(gl, hud_w_[2], -1, true);
    }
  } else {
    if (base >= 5) gl.translate(320, 0);
    draw_spr(gl, hud_[1]);
    if (beat_ > 40) draw_spr(gl, hud_[2], -1, true);
  }
  gl.pop();
}

void Machine::draw_judgment(Gl2D& gl, int player) {
  // 28878. Arrow542's PERFECT ... MISS (pieces 7 to 11) at (160 | 480 | 320, 240), at 0.8. For
  // 25 frames (40 for the special arrows' 6 and 7) it shrinks in through kJudgeScale; from
  // 10 frames left it stands still, and in the last 8 it fades (alpha t / 8) added to the
  // screen and stretched by its own table (0 at 8: one frame unseen). COMBO (piece 12)
  // comes with a combo or a run of MISSes of 4 or more, then their numbers 70 pixels lower,
  // the MISSes in red. The numbers are drawn in the same matrix: they shrink in, stretch
  // and fade with the word. DIVISION's special arrows (6, 7) keep their 40 frames but show
  // nothing: PREX 2 has no DVM signs.
  static constexpr float kStretch[9] = {1.35f, 1.3f, 1.25f, 1.2f, 1.15f, 1.1f, 1.05f, 1.0f, 0.0f};
  PlayerState& p = p_[player];
  if (p.shown_timer <= 0) return;
  const int t = --p.shown_timer;
  const bool special = p.shown == 6 || p.shown == 7;
  const int x = doubles() ? kJudgeX[2] : kJudgeX[player];
  gl.push();
  gl.translate(static_cast<float>(x), 240);
  float sc = 1.0f;
  if (t > 10) sc = special ? (t > 25 ? kJudgeScale[40 - t] : kJudgeScale[14]) : kJudgeScale[25 - t];
  gl.scale(sc, sc);
  // Above 8 the alpha (t / 8) is over 1: full.
  const float alpha = std::min(1.0f, static_cast<float>(t) * 0.125f);
  if (t <= 8) {
    gl.color(1, 1, 1, alpha);
    gl.scale(kStretch[t], 1);
    gl.set_additive(true);
  } else {
    gl.color(1, 1, 1, 1);
  }
  gl.push();
  gl.scale(0.8f, 0.8f);
  if (!special) {
    sp2_piece(gl, ui_.arrow542, 6 + p.shown);
    if (p.combo >= 4 || p.miss_combo >= 4) sp2_piece(gl, ui_.arrow542, 12);
  }
  gl.pop();
  if (!special && combo_texture_.valid()) {
    // Three digits of dec00.tga (44x45 cells, 5 a row from v = 0.65625), from (24, -70)
    // scaled 1.1, 40 pixels apart to the left.
    gl.translate(0, -70);
    const auto digits = [&](int value) {
      gl.translate(24, 0);
      gl.scale(1.1f, 1.1f);
      for (int i = 0; i < 3; ++i) {
        const int d = value % 10;
        const float u0 = static_cast<float>(d % 5) * 0.171875f, v0 = static_cast<float>(d / 5) * 0.17578125f + 0.65625f;
        const float u1 = u0 + 0.171875f, v1 = v0 + 0.17578125f;
        gl.tile(combo_texture_.id, combo_texture_.width, combo_texture_.height, {0, 45, u0, v0}, {0, 0, u0, v1}, {44, 0, u1, v1}, {44, 45, u1, v0});
        value /= 10;
        gl.translate(-40, 0);
      }
    };
    if (p.combo >= 4) {
      gl.color(1, 1, 1, alpha);
      digits(p.combo);
    }
    if (p.miss_combo >= 4) {
      gl.color(1, 0.2f, 0.2f, alpha);
      digits(p.miss_combo);
    }
  }
  gl.set_additive(false);
  gl.pop();
  gl.color(1, 1, 1, 1);
}

void Machine::draw_life(Gl2D& gl, int player) {
  // The life bar at the top. Its length is life / 1000 less (1 - wave) / 10 (DOUBLE
  // and HALFDOUBLE: / 20), the wave falling over each beat (kWave[60 - beat]), clamped to
  // 0..1 and snapped to 6 pixels of 256. Single: 04.spr's strip, P1's growing to the left
  // from (22 + 256, 443), P2's to the right from (365, 443); full (the last 6 pixels), 05.spr
  // flashes every third frame; below 180 of life it blinks in red every other frame (P2's
  // moved 320 to the right). DOUBLE: w03.spr's two strips one after the other from
  // (67, 438), with w05.spr; HALFDOUBLE: font.tga's at 0.59 of the length from (175, 445),
  // with no flashes. In DOUBLE and HALFDOUBLE the life is the player's who plays.
  // On a beat's exact start (beat 0: also the very first frame after power on, before any
  // field has moved) the wave reads one past the table, a NaN: the length's integer is then
  // 0x80000000 and the strip runs off the screen to the left (kept; clipped to the screen).
  static constexpr float kWave[60] = {1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   0.6f, 0.6f, 0.6f, 0.6f, 0.6f,
                                      0.6f, 0.6f, 0.6f, 0.6f, 0.6f, 0.3f, 0.3f, 0.3f, 0.3f, 0.3f, 0.3f, 0.3f, 0.3f, 0.3f,
                                      0.3f, 0.1f, 0.1f, 0.1f, 0.1f, 0.1f, 0.1f, 0.1f, 0.1f, 0.1f, 0.1f, 0,    0,    0,
                                      0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,
                                      0,    0,    0};
  const bool wide = (players_ & (play::kDouble | play::kHalfDouble)) != 0;
  const bool full_double = (players_ & play::kDouble) != 0;
  const PlayerState& p = p_[wide ? ((players_ & play::kP1) != 0 ? 0 : 1) : player];
  const int k = 60 - beat_;
  const double wave = k >= 0 && k < 60 ? static_cast<double>(kWave[k]) : std::numeric_limits<double>::quiet_NaN();
  auto f = static_cast<float>(static_cast<double>(p.life) / 1000.0 - (1.0 - wave) / (wide ? 20.0 : 10.0));
  if (f < 0.0f) f = 0.0f;
  if (f > 1.0f) f = 1.0f;  // a NaN stays (its sign bit is set: the program's integer test keeps it)
  double scaled = static_cast<double>(f);
  if (wide && !full_double) {
    scaled *= static_cast<double>(0.59f);
  }
  scaled *= 256.0;
  std::int32_t t = std::isnan(scaled) ? INT32_MIN : static_cast<std::int32_t>(std::trunc(scaled));
  const std::int32_t six = static_cast<std::int32_t>(static_cast<std::uint32_t>(t / 6) * 6u);
  const auto low = static_cast<std::int32_t>(253u - static_cast<std::uint32_t>(six));
  const float u0 = static_cast<float>(low) * 0.00390625f;
  const auto high = static_cast<std::int32_t>(static_cast<std::uint32_t>(six) + 2u);
  // A strip from x to the left edge of the screen at most (the NaN frame).
  const auto strip = [&](const Texture& tex, double xa, double ua, double xb, double ub, float va, float vb, float left) {
    if (xa < left && xb > xa) {
      ua += (left - xa) * (ub - ua) / (xb - xa);
      xa = left;
    } else if (xb < left && xa > xb) {
      ub += (left - xb) * (ua - ub) / (xa - xb);
      xb = left;
    }
    const auto x0 = static_cast<float>(xa), x1 = static_cast<float>(xb);
    const auto u0f = static_cast<float>(ua), u1f = static_cast<float>(ub);
    gl.tile(tex.id, tex.width, tex.height, {x0, 22, u0f, va}, {x0, 6, u0f, vb}, {x1, 6, u1f, vb}, {x1, 22, u1f, va});
  };
  const bool blink = steady_hud_ || (game_frames_ & 1) == 0;
  const bool flash = steady_hud_ || game_frames_ % 3 == 0;
  // Anti screen burn: every frame, at the alpha the eye sees of the blinking.
  const float flash_alpha = steady_hud_ ? 1.0f / 3.0f : 1.0f, blink_alpha = steady_hud_ ? 0.5f : 1.0f;
  gl.color(1, 1, 1, 1);
  gl.push();
  if (wide) {
    const auto width = static_cast<std::int32_t>(static_cast<std::uint32_t>(high) * 2u);
    const auto u = static_cast<float>((1.0 - static_cast<double>(u0)) * 2.0);
    const float u_first = u < 1.0f ? u : 1.0f;
    const std::int32_t x_first = width < 255 ? width : 255;
    if (full_double) {
      gl.push();
      gl.translate(67, 438);
      const SprPiece* bar = hud_w_[3].pieces.empty() ? nullptr : &hud_w_[3].pieces[0];
      if (bar != nullptr && bar->texture.valid()) {
        strip(bar->texture, -1, 0, x_first, u_first, 0.71484375f, 0.7734375f, -67);
        if (width >= 255) {
          gl.translate(244, 0);
          strip(bar->texture, -2, 0, static_cast<double>(width) - 256.0, static_cast<double>(u) - 1.0, 0.78125f,
                0.83984375f, -311);
        }
      }
      gl.pop();
      if (width > 507 && flash) {
        gl.color(1, 1, 1, flash_alpha);
        draw_spr(gl, hud_w_[5]);
      }
      if (p.life < 180 && blink) {
        gl.color(1, 0, 0, blink_alpha);
        draw_spr(gl, hud_w_[5]);
      }
      gl.color(1, 1, 1, 1);
    } else if (ui_.font.valid()) {
      gl.translate(175, 445);
      strip(ui_.font, -1, 0, x_first, u_first, 0.84765625f, 0.91796875f, -175);
      if (width >= 255) {
        gl.translate(244, 0);
        strip(ui_.font, -1, 0, static_cast<double>(width) - 255.0, static_cast<double>(u) - 1.0, 0.56640625f, 0.625f,
              -419);
      }
    }
  } else {
    const SprPiece* bar = hud_[4].pieces.empty() ? nullptr : &hud_[4].pieces[0];
    gl.push();
    gl.translate(player == 0 ? 22.0f : 365.0f, 443);
    if (bar != nullptr && bar->texture.valid()) {
      if (player == 0) {
        strip(bar->texture, low, u0, 256, 1, 0.56640625f, 0.625f, -22);
      } else {
        strip(bar->texture, high, u0, -1, 1, 0.56640625f, 0.625f, -365);
      }
    }
    gl.pop();
    if (player == 1) {
      gl.push();
      gl.translate(320, 0);
    }
    if ((player == 0 ? low < 2 : high > 253) && flash) {
      gl.color(1, 1, 1, flash_alpha);
      draw_spr(gl, hud_[5]);
    }
    if (p.life < 180 && blink) {
      gl.color(1, 0, 0, blink_alpha);
      draw_spr(gl, hud_[5]);
    }
    gl.color(1, 1, 1, 1);
    if (player == 1) gl.pop();
  }
  gl.pop();
}

void Machine::game_play(Gl2D& gl) {
  if ((pressed_ & input::kTest) != 0) {
    game_stop();
    state_ = 14;
    return;
  }
  // The ticks since the last frame (the 240 Hz clock): with a platform clock, a
  // fixed 240 Hz clock kept in step with the music; else 4 a frame.
  int dt = 4;
  if (music_on_ && timed_) {
    if (!clock_running_) {
      song_clock_.start(now_ms_, has_music_ ? song_ms_ : 0.0);
      clock_running_ = true;
    } else if (has_music_) {
      song_clock_.resync(now_ms_, song_ms_);
    }
    dt = song_clock_.advance(now_ms_, has_music_ ? FixedClock::kNoCatchUpLimit : FixedClock::kMaxCatchUp);
  }
  if (game_t_ < 0) {
    if (title_ready_ && !demo_) {
      gl.color(1, 1, 1, 1);
      gl.quad(title_texture_.id, {0, 480, 0, 0}, {640, 480, 1, 0}, {640, 0, 1, 1}, {0, 0, 0, 1});
    }
    game_t_ += 4;
    if (game_t_ >= 0) {
      game_t_ = 0;
      music_on_ = true;
      if (!demo_ || config_.demo_sound != 0) host_.play_track(song_id_);
    }
    return;
  }
  game_t_ += dt;
  const bool p1 = (players_ & play::kP1) != 0, p2 = (players_ & play::kP2) != 0;
  // Each player's factor and speed goal from the part he plays, the ticks of the
  // frame (the fields move the positions by them) and the speeds shown 50 nearer the goals.
  if (p1) update_speed(0);
  if (p2) update_speed(1);
  game_dt_ = dt;
  for (int h = 0; h < 2; ++h) {
    const int diff = speed_goal_[h] - speed_shown_[h];
    speed_shown_[h] += diff > 50 ? 50 : diff < -50 ? -50 : diff;
  }
  // Before anything is drawn, the end of the song: it goes on while, for each player who
  // plays, the row under the receptors is before the end of his section (part 0's count) or
  // the next section has rows.
  const auto playing = [&](int k) {
    const PlayerState& p = p_[doubles() ? column_player(0) : k];
    return chart_.count(p.section_index, 0) > current_[0] || chart_.count(p.section_index + 1, 0) != 0;
  };
  const bool on1 = !p1 || playing(0), on2 = !p2 || playing(1);
  if (!(on1 && on2)) {
    frame_count_ = 0;
    const bool demo = demo_;
    game_stop();
    if (demo) return;
    state_ = 21;
    return;
  }
  // The demo ends with a coin (at once in FREE PLAY and EVENT) or after 8,400 ticks.
  if (demo_ && (coin_count() != 0 || game_t_ >= 8400)) {
    game_stop();
    return;
  }
  const auto give_up = [&]() {
    host_.stop_track();
    host_.play_sound(7, 7, false);
    frame_count_ = 0;
    state_ = 19;
  };
  // STAGE BREAK: in DOUBLE and HALFDOUBLE the life of the player who plays; else both
  // lives (a player who does not play has 0).
  const int sb = config_.stage_break;
  if (sb != 0 && stage_ >= sb - 1 && (mode_ != 0 || stage_ != 0)) {
    bool broken = false;
    if (doubles()) {
      broken = p_[p1 ? 0 : 1].life < 1;
    } else {
      broken = p_[0].life < 1 && p_[1].life < 1;
    }
    if (broken) {
      give_up();
      return;
    }
  }
  // More than 50 MISSes in a row (with two players, both).
  if (p1 && p2 ? p_[0].miss_combo > 50 && p_[1].miss_combo > 50 : p_[p1 ? 0 : 1].miss_combo > 50) {
    give_up();
    return;
  }
  // The game draws the BGA, then each field with its HUD: DOUBLE and HALFDOUBLE the life of the
  // player who plays, w03.spr (DOUBLE), the receptors' frame and both halves; single, BATTLE's
  // board, then for P1 and P2 in turn the life, 03.spr (P2's 320 to the right), the
  // receptors' frame and the field.
  draw_bga(gl, screen_, game_t_ / 4);
  draw_game_back(gl);
  // Judging: the new panels of the frame and the panels held; AUTO PLAY (and the demo) adds
  // its presses to the player's, then each player who plays is judged.
  pad_new_ = pressed_ & 0x1f1f;
  pad_held_ = held_ & 0x1f1f;
  if (auto_play_ || demo_) {
    if (p1) auto_play(0);
    if (p2) auto_play(1);
  }
  if (p1) judge(0);
  if (p2) judge(1);
  draw_game_front(gl);
}

void Machine::draw_game_back(Gl2D& gl) {
  const bool wide = doubles();
  const auto field = [&](int h) {
    gl.push();
    gl.translate(wide ? kDoubleFieldX[h] : kFieldX[h], 0);
    if (!hud_only_) draw_field(&gl, h * 5);
    gl.pop();
  };
  if (wide) {
    draw_life(gl, column_player(0));
    if ((players_ & play::kDouble) != 0) {
      gl.color(1, 1, 1, 1);
      draw_spr(gl, hud_w_[3]);
    }
    draw_frame(gl, 0);
    draw_frame(gl, 5);
    field(0);
    field(1);
  } else {
    if (mode_ == kBattle && !demo_) draw_battle(gl);
    for (int h = 0; h < 2; ++h) {
      if ((players_ & (1u << h)) == 0) continue;
      draw_life(gl, h);
      gl.push();
      if (h == 1) gl.translate(320, 0);
      draw_spr(gl, hud_[3]);
      gl.pop();
      draw_frame(gl, h * 5);
      field(h);
    }
  }
}

void Machine::draw_game_front(Gl2D& gl) {
  // After the judge: each player's judgment, the modifiers and the stage's sign, the credits,
  // then each field's presses and stars (DOUBLE both halves).
  const bool wide = doubles();
  for (int k = 0; k < 2; ++k) {
    if ((players_ & (1u << k)) != 0) draw_judgment(gl, k);
  }
  gl.color(1, 1, 1, 1);
  draw_mods(gl);
  draw_stage(gl);
  draw_hud(gl);
  gl.color(1, 1, 1, 1);
  for (int h = 0; h < 2; ++h) {
    if (!wide && (players_ & (1u << h)) == 0) continue;
    gl.push();
    gl.translate(wide ? kDoubleFieldX[h] : kFieldX[h], kReceptorY);
    draw_receptors(gl, h * 5);
    gl.pop();
  }
  // At the end of the frame, every new panel (holds and AUTO PLAY included) starts its
  // column's press over; HALFDOUBLE's unused columns (P1's DL and UL, P2's UR and DR) never
  // do. Then the frame is counted.
  const bool half = (players_ & play::kHalfDouble) != 0;
  for (int b = 0; b < 5; ++b) {
    for (int half_pad = 0; half_pad < 2; ++half_pad) {
      if ((pad_new_ & kButtons[b] << (half_pad * input::kPlayer2Shift)) == 0) continue;
      const int cell = half_pad * 5 + kButtonCell[b];
      if (half && (cell <= 1 || cell >= 8)) continue;
      press_[cell] = 0;
    }
  }
  ++game_frames_;
}

void Machine::game_stop() {
  host_.stop_track();
  demo_ = false;
  state_ = 0;
}

void Machine::end_play(Gl2D& gl) {
  // The end screens (the frame is counted before it is drawn).
  const int t = frame_count_++;
  switch (state_) {
    case 17:  // 83.dat from frame 180, to the song's end.
      draw_bga(gl, bga83_, t + 180);
      if (frame_count_ > 162) {
        frame_count_ = 0;
        state_ = 21;
      }
      break;
    case 18:  // 83.dat 0 to 118, then the game over.
      draw_bga(gl, bga83_, t);
      if (frame_count_ > 118) {
        frame_count_ = 0;
        state_ = 20;
      }
      break;
    case 19:  // STAGE BREAK (50 MISSes): 083.dat 0 to 173.
      draw_bga(gl, bga083_, t);
      if (frame_count_ > 173) {
        frame_count_ = 0;
        state_ = 20;
      }
      break;
    default:  // Game over: 083.dat from 173 for 220 frames (at once in any mode but the first).
      draw_bga(gl, bga083_, t + 173);
      if (frame_count_ <= 220 && config_.game_mode == 0) return;
      frame_count_ = 0;
      demo_ = false;  // the stop, then everything reset
      game_reset();
      state_ = 0;
      break;
  }
}

void Machine::song_end(Gl2D& gl) {
  // The totals of the stages, the stage's clear (0.6 of either player), the results'
  // music (select.AUD), and the results at once.
  frame_count_ = 0;
  p_[0].total += p_[0].score;
  p_[1].total += p_[1].score;
  stage_clear_ = p_[0].ratio >= 0.6f || p_[1].ratio >= 0.6f;
  host_.stop_track();
  host_.play_track(kTrackSelect);
  state_ = 22;
  results_play(gl);
}

void Machine::draw_big_number(Gl2D& gl, int x, int y, int value, int digits) {
  // Font.tga's big digits (32x31, 8 a row from v = 0.2969 in PREX 2), a fixed count
  // of them from the right, 22 pixels apart.
  if (!ui_.font.valid()) return;
  for (int i = 0; i < digits; ++i) {
    const int d = value % 10;
    const float u0 = static_cast<float>(d % 8) * 0.125f, v0 = static_cast<float>(d / 8) * 0.12109375f + 0.296875f;  // PREX 2: from 0.2969
    const float u1 = u0 + 0.125f, v1 = v0 + 0.12109375f;
    const auto fx = static_cast<float>(x), fy = static_cast<float>(y);
    gl.tile(ui_.font.id, ui_.font.width, ui_.font.height, {fx, fy + 31, u0, v0}, {fx, fy, u0, v1}, {fx + 32, fy, u1, v1}, {fx + 32, fy + 31, u1, v0});
    value /= 10;
    x -= 22;
  }
}

void Machine::results_play(Gl2D& gl) {
  // 83.dat from frame 0 (fading out over its last 20 frames after 500), each player's
  // counts one by one (from 55, every 5: PERFECT ... MISS, the max combo, the score and the
  // stages' total), his grade (from 110, 35 frames of growing, at half the fade), the CLEAR or
  // FAILED banner from 315, when everything slides out to the left 32 pixels a frame.
  if ((pressed_ & input::kTest) != 0) {
    stage_end();
    state_ = 14;
    return;
  }
  float fade = 1.0f;
  if (frame_count_ > 500) fade = static_cast<float>(static_cast<double>(520 - frame_count_) / 20.0);
  const int t0 = frame_count_++;
  draw_bga(gl, bga83_, t0, fade);
  const int t = frame_count_;
  const float alpha = fade;
  const auto counts = [&](int k, int x, int x7) {
    const PlayerState& p = p_[k];
    static constexpr int kY[6] = {333, 295, 257, 219, 181, 143};
    const int values[6] = {p.counts[0], p.counts[1], p.counts[2], p.counts[3], p.counts[4], p.max_combo};
    gl.color(1, 1, 1, alpha);
    if (t < 315) {
      for (int i = 0; i < 6; ++i) {
        if (t > 55 + 5 * i) draw_big_number(gl, x, kY[i], values[i], 3);
      }
      if (t > 85) draw_big_number(gl, x7, 105, p.score, 7);
      if (t > 90) draw_big_number(gl, x7, 67, p.total, 7);
    } else {
      const int shift = (315 - t) * 32;
      for (int i = 0; i < 6; ++i) draw_big_number(gl, x + shift, kY[i], values[i], 3);
      draw_big_number(gl, x7 + shift, 105, p.score, 7);
      draw_big_number(gl, x7 + shift, 67, p.total, 7);
    }
  };
  const auto grade = [&](int k) {
    if (t <= 110 || t >= 335) return;
    const PlayerState& p = p_[k];
    const PlayerState& o = p_[k ^ 1];
    gl.push();
    if (t > 315) gl.translate(static_cast<float>((315 - t) * 32), 0);
    gl.color(1, 1, 1, alpha * 0.5f);
    const int frame = std::min(t - 110, 35) + (k == 0 ? 450 : 570);
    int layer;
    if (mode_ == kBattle) {
      // The higher max combo wins; with the same, the score (P1 wins a tie).
      const bool win = k == 0 ? (p.max_combo > o.max_combo || (p.max_combo == o.max_combo &&
                                                             static_cast<unsigned>(p.score) >= static_cast<unsigned>(o.score)))
                              : (o.max_combo < p.max_combo || (o.max_combo == p.max_combo &&
                                                             static_cast<unsigned>(o.score) < static_cast<unsigned>(p.score)));
      layer = win ? 27 : 26;
    } else if (p.ratio >= 1.0f && p.counts[4] == 0) {
      layer = 25;
    } else if (p.ratio >= 0.9f) {
      layer = 20;
    } else if (p.ratio >= 0.8f) {
      layer = 21;
    } else if (p.ratio >= 0.7f) {
      layer = 22;
    } else if (p.ratio >= 0.6f) {
      layer = 23;
    } else {
      layer = 24;
    }
    // (The layers take the alpha given to the BGA at the start: the fade, not this colour.)
    draw_layer(gl, bga83_, frame, layer, fade);
    gl.pop();
  };
  if ((players_ & 1) != 0) {
    counts(0, 140, 140);
    grade(0);
  }
  if ((players_ & 2) != 0) {
    counts(1, 515, 603);
    grade(1);
  }
  if (t > 315) {
    draw_layer(gl, bga83_, t + 345, stage_clear_ ? 13 : 11, fade);
    draw_layer(gl, bga83_, t + 345, stage_clear_ ? 14 : 12, fade);
  }
  if (t >= 55 && t <= 90 && t % 5 == 0) host_.play_sound(8, 1, false);
  if (t == 115) host_.play_sound(9, 2, false);
  if (t == 115 && (players_ & play::kBattle) == 0) {
    const float best = std::max(p_[0].ratio, p_[1].ratio);
    const int voice = best >= 0.9f ? 23 : best >= 0.8f ? 24 : best >= 0.7f ? 25 : best >= 0.6f ? 26 : 27;
    host_.play_sound(voice, 6, false);
  }
  const bool center = (pressed_ & (input::kCenter | input::kCenter << input::kPlayer2Shift)) != 0;
  if (t > 449 || (t > 350 && center)) {
    state_ = 23;
    stage_end();
  }
}

void Machine::stage_end() {
  // The stage's ratios are kept; without the clear, the game over; with it, the next
  // stage's picture (EVENT: one song a credit), the extra one with 0.9 in the three stages
  // from either player.
  host_.stop_track();
  if ((players_ & 1) != 0 && stage_ < 4) stage_ratio_[stage_][0] = p_[0].ratio;
  if ((players_ & 2) != 0 && stage_ < 4) stage_ratio_[stage_][1] = p_[1].ratio;
  frame_count_ = 0;
  demo_ = false;  // the stop (it does not stop the music again)
  state_ = 0;
  if (!stage_clear_) {
    state_ = 20;
    return;
  }
  const auto next = [&](const char* picture) {
    load_bga(picture_, picture);
    state_ = 10;
    ++stage_;
  };
  switch (stage_) {
    case 0:
      if (config_.game_mode == 1) {
        state_ = 0;
      } else {
        next("lt01");
      }
      break;
    case 1: next("lt02"); break;
    case 2: {
      const auto all = [&](int k) {
        return stage_ratio_[0][k] >= 0.9f && stage_ratio_[1][k] >= 0.9f && stage_ratio_[2][k] >= 0.9f;
      };
      if (all(0) || all(1)) {
        next("lt03");
      } else {
        state_ = 20;
      }
      break;
    }
    case 3: state_ = 20; break;
    default: break;  // (stays: the program has no case for it)
  }
}

}  // namespace piu
