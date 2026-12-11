// Challengewerk – native Win32 front end (Direct2D + DirectWrite).
// One window, no browser engine, no timers or animations while idle: the app only works when you click.
#include "core.h"

#include <d2d1.h>
#include <d2d1helper.h>
#include <dwmapi.h>
#include <dwrite.h>
#include <dwrite_1.h>
#include <shobjidl.h>
#include <wincodec.h>
#include <windowsx.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <deque>
#include <map>
#include <memory>
#include <numeric>
#include <unordered_map>

// =====================================================================================
// Look & feel
// =====================================================================================
enum : uint32_t {
  K_BG = 0x0F1218, K_SIDE = 0x12161D, K_SURF = 0x161B23, K_SURF2 = 0x1C222C, K_HOVER = 0x232A35, K_LINE = 0x262E3A,
  K_TEXT = 0xE8ECF2, K_MUTED = 0x8B94A3, K_SUBTLE = 0x5D6675, K_GOLD = 0xD6B36A, K_TEAL = 0x2EC4B6,
  K_GREEN = 0x3DD68C, K_RED = 0xF0616D, K_AMBER = 0xF2B544, K_INK = 0x15171C, K_BLACK = 0x000000, NOCOL = 0xFFFFFFFF
};
static const uint32_t LEVEL_COLOR[L_COUNT] = {0x5D6675, 0x8A817C, 0xB8794F, 0xAEBBC7, 0xE0B04A,
                                              0x3FC1AE, 0x7C8CFF, 0xB66DE0, 0xE5534B, 0xF5D76E};
static const uint32_t MODE_COLOR[M_COUNT] = {0xD6B36A, 0xF0616D, 0x3DD68C, 0xF2B544, 0x5AA9FF,
                                             0xE27BF2, 0x8B94A3, 0x2EC4B6, 0xB4A7F5};
static const wchar_t* const MODE_HINT[M_COUNT] = {L"alle Spielmodi",     L"Solo/Duo & Flex", L"Normal & Ranked",
                                                  L"Schnellspiel",       L"Heulender Abgrund", L"Duo-Kämpfe",
                                                  L"Koop vs. KI",        L"URF, Zauberbuch, Nexus-Blitz …",
                                                  L"Sammlung & allgemein"};
enum { FI_OPEN, FI_NOTSTARTED, FI_DONE, FI_FAV, FI_ALL, FI_COUNT };
static const wchar_t* const FILTER_LABEL[FI_COUNT] = {L"Noch offen", L"Nicht begonnen", L"Maximiert", L"", L"Alle"};
enum { SO_CLOSEST, SO_REMAINING, SO_STEP, SO_LEVEL, SO_NAME, SO_COUNT };
static const wchar_t* const SORT_LABEL[SO_COUNT] = {L"Am nächsten dran", L"Wenigste verbleibend", L"Fortschritt in der Stufe",
                                                    L"Stufe (niedrig zuerst)", L"Name"};
static const int AUTO_VALUE[] = {0, 2, 5, 15};
static const wchar_t* const AUTO_LABEL[] = {L"Aus (nur manuell)", L"alle 2 Minuten", L"alle 5 Minuten", L"alle 15 Minuten"};
enum { DD_CAT, DD_CAP, DD_SORT, DD_AUTO };
static const wchar_t* const RULES_URL = L"https://support.riotgames.com/en-us/riot/events/third-party-applications";
static const wchar_t* const LEGAL =
    L"Challengewerk isn't endorsed by Riot Games and doesn't reflect the views or opinions of Riot Games or anyone "
    L"officially involved in producing or managing Riot Games properties. Riot Games, and all associated properties "
    L"are trademarks or registered trademarks of Riot Games, Inc.";

// Layout (device independent pixels)
static const float SIDE_W = 256, TOP_H = 64, PAD = 28, TOOL_H = 78, CARD_H = 108, CARD_GAP = 10, NEAR_H = 68, NEAR_GAP = 12;
static const float CELL_W = 64, CELL_H = 76, CELL_GAP_X = 6, CELL_GAP_Y = 6, ICON_DIP = 44;

enum { ST_IDLE, ST_OK, ST_OFFLINE, ST_NOTFOUND, ST_LOADING, ST_INGAME };
enum { FO_NONE, FO_SEARCH, FO_CHAMP, FO_DIR };
enum Act : uint8_t {
  A_NONE, A_BLOCK, A_MODE, A_FILTER, A_SEARCH, A_CLEAR_SEARCH, A_DROPDOWN, A_DD_ITEM, A_DD_CLOSE, A_REFRESH,
  A_SETTINGS, A_NEAR, A_STAR, A_CHAMP_TOGGLE, A_CHAMP_SEARCH, A_CHAMP_CLEAR, A_THUMB, A_TRACK, A_DIR, A_PICK,
  A_CHECK, A_RULES, A_DONE, A_CANCEL, A_TIP, A_CARD, A_COUNT
};
static const char* const ACT_NAME[A_COUNT] = {"none", "block", "mode", "filter", "search", "clearsearch", "dropdown",
                                              "dditem", "ddclose", "refresh", "settings", "near", "star", "champtoggle",
                                              "champsearch", "champclear", "thumb", "track", "dir", "pick", "check",
                                              "rules", "done", "cancel", "tip", "card"};

#define WM_APP_LOADED (WM_APP + 1)
#define WM_APP_ICON (WM_APP + 2)
#define WM_APP_START (WM_APP + 3)
enum { TIMER_AUTO = 1, TIMER_TRIM = 2, TIMER_TEST = 3 };

// =====================================================================================
// Globals
// =====================================================================================
static HINSTANCE g_inst;
static HWND g_hwnd;
static bool g_test = false, g_soft = true, g_demo = false;
static std::wstring g_demoPath, g_snapPath;
static float g_dpi = 96.f, g_w = 1280, g_h = 820;

static ID2D1Factory* g_d2d;
static IDWriteFactory* g_dw;
static ID2D1RenderTarget* g_rt;
static ID2D1HwndRenderTarget* g_hrt;
static ID2D1SolidColorBrush* g_br;
static ID2D1StrokeStyle* g_round;
static std::unordered_map<uint32_t, ID2D1SolidColorBrush*> g_brushes;
static IWICImagingFactory* g_wic;  // snapshots (test mode)
static IWICBitmap* g_wicBmp;

enum { F_TITLE, F_HEAD, F_BRAND, F_H, F_BODY, F_BODYB, F_SMALL, F_SMALLB, F_TAG, F_CAP, F_TINY, F_RING, F_ICON, F_ICONL, F_ICONS, F_COUNT };
static IDWriteTextFormat* g_fmt[F_COUNT];
static IDWriteInlineObject* g_ell[F_COUNT];

struct Snapshot {
  int status = ST_OFFLINE;
  bool demo = false, hasPlayer = false, champsFetched = false;
  std::wstring gameName, tagLine, title;
  int overall = -1;
  double points = -1;
  std::vector<Challenge> ch;
  std::vector<Champion> champs;
};

static Settings g_set, g_tmp;
static std::unique_ptr<Snapshot> g_data;  // last successful load
static int g_status = ST_IDLE;
static bool g_loading = false, g_refreshAgain = false;
static std::wstring g_stamp;
static std::vector<Champion> g_champs;
static std::vector<std::wstring> g_champLow;
static std::unordered_map<int, int> g_champIdx;
static std::atomic<bool> g_inGame{false};

// view state
static int g_mode = M_ALL, g_filter = FI_OPEN, g_cat = -1, g_sort = SO_CLOSEST;
static std::wstring g_q;
static int g_qCaret = 0, g_cqCaret = 0, g_dirCaret = 0;
static std::vector<int64_t> g_open;  // expanded champion panels
static std::map<int64_t, std::wstring> g_champQ;
static float g_scroll = 0;
static int64_t g_flash = 0;

// derived
struct VState { bool maxed, capped, ladder; float pct, stepPct; double remaining; };
static std::vector<VState> g_v;
static std::vector<int> g_nameRank, g_list, g_near, g_inMode;
static std::vector<int> g_cats;
static int g_modeOpen[M_COUNT], g_modeTotal[M_COUNT];

// interaction
static int g_focus = FO_NONE;
static int64_t g_focusArg = 0;
static int g_dd = -1;
static D2D1_RECT_F g_ddAnchor;
static bool g_setOpen = false;
static uint8_t g_hovAct = A_NONE;
static int64_t g_hovArg = 0, g_hovCard = 0;
static std::wstring g_tip;
static float g_tipX = 0, g_tipY = 0, g_mx = -1, g_my = -1;
static bool g_drag = false, g_tracking = false;
static float g_dragOff = 0;

// icons (UI thread side)
struct IconState { ID2D1Bitmap* bmp = nullptr; uint8_t st = 0; };  // st: 1 queued, 2 ready, 3 failed
static std::unordered_map<int, IconState> g_icons;
// icon worker
struct IconJob { int key, px; };
struct IconPix { int key, px; std::vector<uint32_t> pix; };
static CRITICAL_SECTION g_iconCs;
static std::deque<IconJob> g_iconQ;
static bool g_iconRunning = false;
static std::wstring g_iconDir;  // copy of the League folder for the worker (guarded by g_iconCs)

// =====================================================================================
// Drawing helpers
// =====================================================================================
typedef D2D1_RECT_F RF;
static inline RF R(float l, float t, float r, float b) { return RF{l, t, r, b}; }
static inline RF inset(RF r, float d) { return RF{r.left + d, r.top + d, r.right - d, r.bottom - d}; }
static inline bool inR(const RF& r, float x, float y) { return x >= r.left && x < r.right && y >= r.top && y < r.bottom; }
static inline D2D1_COLOR_F col(uint32_t c, float a = 1.f) {
  return D2D1_COLOR_F{((c >> 16) & 0xFF) / 255.f, ((c >> 8) & 0xFF) / 255.f, (c & 0xFF) / 255.f, a};
}
static std::wstring ic(wchar_t c) { return std::wstring(1, c); }

static void setColor(uint32_t c, float a = 1.f) {
  D2D1_COLOR_F cc = col(c, a);
  g_br->SetColor(&cc);
}
static void fill(RF r, uint32_t c, float a = 1.f) {
  setColor(c, a);
  g_rt->FillRectangle(&r, g_br);
}
static void fillR(RF r, float rad, uint32_t c, float a = 1.f) {
  setColor(c, a);
  D2D1_ROUNDED_RECT rr{r, rad, rad};
  g_rt->FillRoundedRectangle(&rr, g_br);
}
static void strokeR(RF r, float rad, uint32_t c, float w = 1.f, float a = 1.f) {
  setColor(c, a);
  D2D1_ROUNDED_RECT rr{r, rad, rad};
  g_rt->DrawRoundedRectangle(&rr, g_br, w);
}
static void line(float x0, float y0, float x1, float y1, uint32_t c, float w = 1.f, float a = 1.f) {
  setColor(c, a);
  g_rt->DrawLine(D2D1::Point2F(x0, y0), D2D1::Point2F(x1, y1), g_br, w);
}
static void circle(float cx, float cy, float rad, uint32_t c, float a = 1.f) {
  setColor(c, a);
  D2D1_ELLIPSE e{D2D1::Point2F(cx, cy), rad, rad};
  g_rt->FillEllipse(&e, g_br);
}
static void diamond(float cx, float cy, float side, uint32_t c, float fillA, float strokeW, uint32_t strokeC = NOCOL) {
  D2D1_MATRIX_3X2_F rot = D2D1::Matrix3x2F::Rotation(45.f, D2D1::Point2F(cx, cy));
  g_rt->SetTransform(&rot);
  RF r = R(cx - side / 2, cy - side / 2, cx + side / 2, cy + side / 2);
  D2D1_ROUNDED_RECT rr{r, side * 0.2f, side * 0.2f};
  if (fillA > 0) {
    setColor(c, fillA);
    g_rt->FillRoundedRectangle(&rr, g_br);
  }
  if (strokeW > 0) {
    setColor(strokeC == NOCOL ? c : strokeC);
    g_rt->DrawRoundedRectangle(&rr, g_br, strokeW);
  }
  D2D1_MATRIX_3X2_F id = D2D1::Matrix3x2F::Identity();
  g_rt->SetTransform(&id);
}
static void shadow(RF r, float rad) {
  for (int i = 1; i <= 3; i++) fillR(R(r.left - i * 2.f, r.top - i * 2.f + 5, r.right + i * 2.f, r.bottom + i * 2.f + 7), rad + i * 2.f, K_BLACK, 0.10f);
}
static void ring(float cx, float cy, float rad, float pct, uint32_t c) {
  setColor(K_LINE);
  D2D1_ELLIPSE e{D2D1::Point2F(cx, cy), rad, rad};
  g_rt->DrawEllipse(&e, g_br, 4.f);
  if (pct <= 0.001f) return;
  setColor(c);
  if (pct >= 0.999f) {
    g_rt->DrawEllipse(&e, g_br, 4.f);
    return;
  }
  ID2D1PathGeometry* g = nullptr;
  ID2D1GeometrySink* s = nullptr;
  if (FAILED(g_d2d->CreatePathGeometry(&g))) return;
  if (SUCCEEDED(g->Open(&s))) {
    const float a0 = -1.5707963f, a1 = a0 + pct * 6.2831853f;
    s->BeginFigure(D2D1::Point2F(cx + rad * std::cos(a0), cy + rad * std::sin(a0)), D2D1_FIGURE_BEGIN_HOLLOW);
    D2D1_ARC_SEGMENT arc = D2D1::ArcSegment(D2D1::Point2F(cx + rad * std::cos(a1), cy + rad * std::sin(a1)), D2D1::SizeF(rad, rad), 0.f,
                                            D2D1_SWEEP_DIRECTION_CLOCKWISE, pct > 0.5f ? D2D1_ARC_SIZE_LARGE : D2D1_ARC_SIZE_SMALL);
    s->AddArc(&arc);
    s->EndFigure(D2D1_FIGURE_END_OPEN);
    s->Close();
    s->Release();
    g_rt->DrawGeometry(g, g_br, 4.f, g_round);
  }
  g->Release();
}
static void bar(float x, float y, float w, float pct, uint32_t c, float a = 1.f) {
  fillR(R(x, y, x + w, y + 6), 3, K_LINE);
  if (pct > 0) fillR(R(x, y, x + std::max(6.f, w * std::min(1.f, pct)), y + 6), 3, c, a);
}

// ---- text ----
enum { AL_L, AL_C, AL_R };
struct Rich {
  struct Sp { UINT32 a, n; uint32_t c; bool b; };
  std::wstring s;
  std::vector<Sp> sp;
  Rich() {}
  explicit Rich(const std::wstring& t, uint32_t c = NOCOL, bool b = false) { add(t, c, b); }
  Rich& add(const std::wstring& t, uint32_t c = NOCOL, bool b = false) {
    if (c != NOCOL || b) sp.push_back({(UINT32)s.size(), (UINT32)t.size(), c, b});
    s += t;
    return *this;
  }
};

static ID2D1SolidColorBrush* brushFor(uint32_t c) {
  auto it = g_brushes.find(c);
  if (it != g_brushes.end()) return it->second;
  ID2D1SolidColorBrush* b = nullptr;
  D2D1_COLOR_F cc = col(c);
  g_rt->CreateSolidColorBrush(&cc, nullptr, &b);
  g_brushes[c] = b;
  return b;
}

static IDWriteTextLayout* layoutOf(const std::wstring& s, int f, float w, float h, int al, bool wrap, bool trim, bool top) {
  IDWriteTextLayout* l = nullptr;
  if (FAILED(g_dw->CreateTextLayout(s.c_str(), (UINT32)s.size(), g_fmt[f], std::max(1.f, w), std::max(1.f, h), &l))) return nullptr;
  l->SetTextAlignment(al == AL_C ? DWRITE_TEXT_ALIGNMENT_CENTER : al == AL_R ? DWRITE_TEXT_ALIGNMENT_TRAILING : DWRITE_TEXT_ALIGNMENT_LEADING);
  l->SetParagraphAlignment(top ? DWRITE_PARAGRAPH_ALIGNMENT_NEAR : DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
  l->SetWordWrapping(wrap ? DWRITE_WORD_WRAPPING_WRAP : DWRITE_WORD_WRAPPING_NO_WRAP);
  if (trim) {
    DWRITE_TRIMMING t{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
    l->SetTrimming(&t, g_ell[f]);
  }
  return l;
}
static void applyRich(IDWriteTextLayout* l, const Rich& t, float spacing, bool brushes) {
  for (const auto& sp : t.sp) {
    DWRITE_TEXT_RANGE rg{sp.a, sp.n};
    if (sp.b) l->SetFontWeight(DWRITE_FONT_WEIGHT_SEMI_BOLD, rg);
    if (brushes && sp.c != NOCOL) l->SetDrawingEffect(brushFor(sp.c), rg);
  }
  if (spacing > 0) {
    IDWriteTextLayout1* l1 = nullptr;
    if (SUCCEEDED(l->QueryInterface(__uuidof(IDWriteTextLayout1), (void**)&l1))) {
      l1->SetCharacterSpacing(0, spacing, 0, DWRITE_TEXT_RANGE{0, (UINT32)t.s.size()});
      l1->Release();
    }
  }
}
static void rich(const Rich& t, int f, RF r, uint32_t base, int al = AL_L, bool wrap = false, bool top = false, float spacing = 0) {
  if (t.s.empty() || r.right - r.left < 2) return;
  IDWriteTextLayout* l = layoutOf(t.s, f, r.right - r.left, r.bottom - r.top, al, wrap, true, top);
  if (!l) return;
  applyRich(l, t, spacing, true);
  setColor(base);
  g_rt->DrawTextLayout(D2D1::Point2F(r.left, r.top), l, g_br, D2D1_DRAW_TEXT_OPTIONS_CLIP);
  l->Release();
}
static void text(const std::wstring& s, int f, RF r, uint32_t c, int al = AL_L, bool wrap = false, bool top = false, float a = 1.f) {
  if (s.empty() || r.right - r.left < 2) return;
  IDWriteTextLayout* l = layoutOf(s, f, r.right - r.left, r.bottom - r.top, al, wrap, true, top);
  if (!l) return;
  setColor(c, a);
  g_rt->DrawTextLayout(D2D1::Point2F(r.left, r.top), l, g_br, D2D1_DRAW_TEXT_OPTIONS_CLIP);
  l->Release();
}
static float richW(const Rich& t, int f, float spacing = 0) {
  IDWriteTextLayout* l = layoutOf(t.s, f, 10000, 100, AL_L, false, false, false);
  if (!l) return 0;
  applyRich(l, t, spacing, false);
  DWRITE_TEXT_METRICS m{};
  l->GetMetrics(&m);
  l->Release();
  return m.widthIncludingTrailingWhitespace;
}
static float textW(const std::wstring& s, int f) { return richW(Rich(s), f); }
static float textH(const std::wstring& s, int f, float w) {
  IDWriteTextLayout* l = layoutOf(s, f, w, 10000, AL_L, true, false, true);
  if (!l) return 0;
  DWRITE_TEXT_METRICS m{};
  l->GetMetrics(&m);
  l->Release();
  return std::ceil(m.height);
}
// Draws text so that its first baseline sits at y (used to align different font sizes).
static float textBaseline(const std::wstring& s, int f, float x, float y, float maxW, uint32_t c) {
  IDWriteTextLayout* l = layoutOf(s, f, maxW, 100, AL_L, false, true, true);
  if (!l) return 0;
  DWRITE_LINE_METRICS lm{};
  UINT32 n = 0;
  l->GetLineMetrics(&lm, 1, &n);
  DWRITE_TEXT_METRICS m{};
  l->GetMetrics(&m);
  setColor(c);
  g_rt->DrawTextLayout(D2D1::Point2F(x, y - lm.baseline), l, g_br, D2D1_DRAW_TEXT_OPTIONS_CLIP);
  l->Release();
  return m.widthIncludingTrailingWhitespace;
}

// ---- hit regions (rebuilt on every paint) ----
struct Hit { RF r; uint8_t act; int64_t arg; std::wstring tip; };
static std::vector<Hit> g_hits;
static RF g_hitClip;
static void hit(RF r, uint8_t act, int64_t arg = 0, const std::wstring& tip = std::wstring()) {
  RF c = R(std::max(r.left, g_hitClip.left), std::max(r.top, g_hitClip.top), std::min(r.right, g_hitClip.right),
           std::min(r.bottom, g_hitClip.bottom));
  if (c.right <= c.left || c.bottom <= c.top) return;
  g_hits.push_back({c, act, arg, tip});
}
static const Hit* hitAt(float x, float y) {
  for (size_t i = g_hits.size(); i-- > 0;)
    if (inR(g_hits[i].r, x, y)) return &g_hits[i];
  return nullptr;
}
struct FieldGeom { uint8_t act; int64_t arg; float textX; };
static std::vector<FieldGeom> g_fields;

static void invalidate() {
  if (g_hwnd && !g_test) InvalidateRect(g_hwnd, nullptr, FALSE);
}

// =====================================================================================
// Data: champions, derived lists
// =====================================================================================
static void setChamps(std::vector<Champion>&& list) {
  g_champs = std::move(list);
  g_champLow.clear();
  g_champIdx.clear();
  for (size_t i = 0; i < g_champs.size(); i++) {
    g_champIdx[g_champs[i].id] = (int)i;
    g_champLow.push_back(lowerW(g_champs[i].name));
  }
}
static std::wstring champName(int id) {
  auto it = g_champIdx.find(id);
  return it == g_champIdx.end() ? L"#" + std::to_wstring(id) : g_champs[(size_t)it->second].name;
}
static int champRank(int id) {
  auto it = g_champIdx.find(id);
  return it == g_champIdx.end() ? 1000000 + id : it->second;
}
static bool isFav(int64_t id) { return std::find(g_set.favorites.begin(), g_set.favorites.end(), id) != g_set.favorites.end(); }
static bool isOpen(int64_t id) { return std::find(g_open.begin(), g_open.end(), id) != g_open.end(); }
static bool hasChampToggle(const Challenge& c) { return c.champList && (!g_champs.empty() || !c.available.empty()); }
static const std::wstring& champQuery(int64_t id) {
  static const std::wstring empty;
  auto it = g_champQ.find(id);
  return it == g_champQ.end() ? empty : it->second;
}

struct ChampSplit { std::vector<int> done, miss; size_t doneAll = 0, missAll = 0; bool noDetail = false; };
static void champSplit(const Challenge& c, const std::wstring& query, ChampSplit& s) {
  std::vector<int> pool;
  if (!c.available.empty()) pool = c.available;
  else
    for (const auto& x : g_champs) pool.push_back(x.id);
  std::vector<int> poolSorted = pool;
  std::sort(poolSorted.begin(), poolSorted.end());
  std::vector<int> done;
  for (int id : c.completed)
    if (c.available.empty() || std::binary_search(poolSorted.begin(), poolSorted.end(), id)) done.push_back(id);
  std::sort(done.begin(), done.end());
  done.erase(std::unique(done.begin(), done.end()), done.end());
  std::vector<int> miss;
  for (int id : pool)
    if (!std::binary_search(done.begin(), done.end(), id)) miss.push_back(id);
  auto byName = [](int a, int b) { return champRank(a) < champRank(b); };
  std::sort(done.begin(), done.end(), byName);
  std::sort(miss.begin(), miss.end(), byName);
  s.doneAll = done.size();
  s.missAll = miss.size();
  s.noDetail = c.completed.empty() && c.current > 0;  // the client did not send the per-champion list
  std::wstring q = lowerW(query);
  if (!q.empty()) {
    auto keep = [&](int id) {
      auto it = g_champIdx.find(id);
      std::wstring n = it == g_champIdx.end() ? L"#" + std::to_wstring(id) : g_champLow[(size_t)it->second];
      return n.find(q) != std::wstring::npos;
    };
    done.erase(std::remove_if(done.begin(), done.end(), [&](int id) { return !keep(id); }), done.end());
    miss.erase(std::remove_if(miss.begin(), miss.end(), [&](int id) { return !keep(id); }), miss.end());
  }
  s.done.swap(done);
  s.miss.swap(miss);
}

static void computeNameRanks() {
  auto& ch = g_data->ch;
  std::vector<int> idx(ch.size());
  std::iota(idx.begin(), idx.end(), 0);
  std::sort(idx.begin(), idx.end(), [&](int a, int b) { return compareText(ch[(size_t)a].name, ch[(size_t)b].name) < 0; });
  g_nameRank.assign(ch.size(), 0);
  for (size_t k = 0; k < idx.size(); k++) g_nameRank[(size_t)idx[k]] = (int)k;
}

static void rebuild() {
  g_list.clear();
  g_near.clear();
  g_inMode.clear();
  g_cats.clear();
  std::fill(g_modeOpen, g_modeOpen + M_COUNT, 0);
  std::fill(g_modeTotal, g_modeTotal + M_COUNT, 0);
  if (!g_data) return;
  const auto& ch = g_data->ch;
  const int cap = g_set.maxLevel;
  bool catSeen[C_COUNT] = {};
  g_v.assign(ch.size(), VState{});
  std::vector<int> base;
  for (size_t i = 0; i < ch.size(); i++) {
    const Challenge& c = ch[i];
    VState& v = g_v[i];
    v = VState{c.maxed, false, c.ladder, c.pct, c.stepPct, c.remaining};
    // Target level: everything above it is ignored (list, counts, "closest"); reaching it counts as finished.
    if (cap > 0 && !c.maxed && c.next != L_NA && c.next > cap) v = VState{true, true, false, -1.f, -1.f, -1.0};
    if (c.cat) catSeen[c.cat] = true;
    if ((g_set.hideRetired && c.retired) || (g_set.hideCapstones && c.capstone)) continue;
    base.push_back((int)i);
    for (int m = 0; m < M_COUNT; m++)
      if (m == M_ALL || (c.modes & modeBit(m))) {
        g_modeTotal[m]++;
        if (!v.maxed) g_modeOpen[m]++;
      }
  }
  for (int k = 1; k < C_COUNT; k++)
    if (catSeen[k]) g_cats.push_back(k);
  std::sort(g_cats.begin(), g_cats.end(), [](int a, int b) { return compareText(CAT_DE[a], CAT_DE[b]) < 0; });
  if (g_cat >= 0 && !catSeen[g_cat]) g_cat = -1;

  for (int i : base) {
    const Challenge& c = ch[(size_t)i];
    if (g_mode != M_ALL && !(c.modes & modeBit(g_mode))) continue;
    if (g_cat >= 0 && c.cat != g_cat) continue;
    g_inMode.push_back(i);
  }
  // "Am nächsten dran": top 6 of the mode, independent of the list filter
  for (int i : g_inMode)
    if (g_v[(size_t)i].pct >= 0 && g_v[(size_t)i].pct < 1) g_near.push_back(i);
  std::stable_sort(g_near.begin(), g_near.end(), [](int a, int b) { return g_v[(size_t)a].pct > g_v[(size_t)b].pct; });
  if (g_near.size() > 6) g_near.resize(6);

  std::wstring q = g_q;
  while (!q.empty() && iswspace(q.back())) q.pop_back();
  while (!q.empty() && iswspace(q.front())) q.erase(q.begin());
  q = lowerW(q);
  for (int i : g_inMode) {
    const Challenge& c = ch[(size_t)i];
    const VState& v = g_v[(size_t)i];
    bool ok = true;
    switch (g_filter) {
      case FI_OPEN: ok = !v.maxed; break;
      case FI_NOTSTARTED: ok = c.cur == L_NONE; break;
      case FI_DONE: ok = v.maxed; break;
      case FI_FAV: ok = isFav(c.id); break;
      default: break;
    }
    if (ok && !q.empty() && c.hay.find(q) == std::wstring::npos) ok = false;
    if (ok) g_list.push_back(i);
  }
  auto desc = [](float a, float b) { return a > b ? -1 : a < b ? 1 : 0; };
  std::sort(g_list.begin(), g_list.end(), [&](int a, int b) {
    const VState &va = g_v[(size_t)a], &vb = g_v[(size_t)b];
    int r = 0;
    switch (g_sort) {
      case SO_CLOSEST: r = desc(va.pct, vb.pct); break;
      case SO_STEP: r = desc(va.stepPct, vb.stepPct); break;
      case SO_REMAINING: {
        double x = va.remaining < 0 ? 1e300 : va.remaining, y = vb.remaining < 0 ? 1e300 : vb.remaining;
        r = x < y ? -1 : x > y ? 1 : 0;
        break;
      }
      case SO_LEVEL:
        r = (int)ch[(size_t)a].cur - (int)ch[(size_t)b].cur;
        if (!r) r = desc(va.pct, vb.pct);
        break;
      default: break;
    }
    if (r) return r < 0;
    return g_nameRank[(size_t)a] < g_nameRank[(size_t)b];
  });
}

// =====================================================================================
// Loading (background thread, read-only League-Client access)
// =====================================================================================
struct LoadReq { std::wstring dir, demoPath; bool demo, needChamps; HWND hwnd; };

static void doLoad(const LoadReq& rq, Snapshot& s) {
  if (rq.demo) {
    Json j;
    if (!readFile(rq.demoPath, j.src) || !j.parse()) { s.status = ST_OFFLINE; return; }
    const int r = j.root();
    s.demo = true;
    int sm = j.get(r, "summoner");
    if (sm >= 0) {
      s.hasPlayer = true;
      s.gameName = j.wstr(j.get(sm, "gameName"));
      s.tagLine = j.wstr(j.get(sm, "tagLine"));
    }
    int su = j.get(r, "summary");
    if (su >= 0) {
      s.overall = levelIndex(upperA(j.str(j.get(su, "level"))));
      s.points = j.num(j.get(su, "points"), -1);
      s.title = j.wstr(j.get(su, "title"));
    }
    normalise(j, j.get(r, "challenges"), s.ch, nowMs());
    parseChampions(j, j.get(r, "champions"), s.champs);
    s.champsFetched = !s.champs.empty();
    s.status = ST_OK;
    return;
  }
  LcuLock lk;
  if (!lcuReadLock(rq.dir, lk)) {
    s.status = lcuInstallDir(rq.dir).empty() ? ST_NOTFOUND : ST_OFFLINE;
    return;
  }
  std::string body;
  if (lcuGet(lk, "/lol-gameflow/v1/gameflow-phase", body) != 200) { s.status = ST_OFFLINE; return; }
  std::string phase;
  {
    Json j;
    j.src.swap(body);
    if (j.parse()) phase = j.str(j.root());
  }
  // During a running match nothing else is requested – the client is left alone.
  if (phase == "InProgress" || phase == "Reconnect") {
    g_inGame = true;
    s.status = ST_INGAME;
    return;
  }
  g_inGame = false;
  if (rq.needChamps && lcuGet(lk, "/lol-game-data/assets/v1/champion-summary.json", body) == 200) {
    Json j;
    j.src.swap(body);
    if (j.parse()) parseChampions(j, j.root(), s.champs);
    if (!s.champs.empty()) {
      s.champsFetched = true;
      saveChampionCache(s.champs);
    }
  }
  if (lcuGet(lk, "/lol-summoner/v1/current-summoner", body) == 200) {
    Json j;
    j.src.swap(body);
    if (j.parse()) {
      const int r = j.root();
      s.hasPlayer = true;
      s.gameName = j.wstr(j.get(r, "gameName"));
      if (s.gameName.empty()) s.gameName = j.wstr(j.get(r, "displayName"));
      s.tagLine = j.wstr(j.get(r, "tagLine"));
    }
  }
  int st = lcuGet(lk, "/lol-challenges/v1/challenges/local-player", body);
  if (st == 404) { s.status = ST_LOADING; return; }
  if (st != 200) { s.status = ST_OFFLINE; return; }
  {
    Json j;
    j.src.swap(body);
    if (!j.parse()) { s.status = ST_OFFLINE; return; }
    normalise(j, j.root(), s.ch, nowMs());
  }
  if (lcuGet(lk, "/lol-challenges/v1/summary-player-data/local-player", body) == 200) {
    Json j;
    j.src.swap(body);
    if (j.parse()) {
      const int r = j.root();
      s.overall = levelIndex(upperA(j.str(j.get(r, "overallChallengeLevel"))));
      s.points = j.num(j.get(r, "totalChallengeScore"), -1);
      s.title = j.wstr(j.get(j.get(r, "title"), "name"));
    }
  }
  s.status = ST_OK;
}

static DWORD WINAPI loadThread(LPVOID p) {
  std::unique_ptr<LoadReq> rq((LoadReq*)p);
  Snapshot* s = new Snapshot();
  doLoad(*rq, *s);
  if (!PostMessageW(rq->hwnd, WM_APP_LOADED, 0, (LPARAM)s)) delete s;
  return 0;
}

static void refresh() {
  if (!g_hwnd) return;
  if (g_loading) {
    g_refreshAgain = true;  // settings changed while loading: load once more afterwards
    return;
  }
  g_loading = true;
  LoadReq* rq = new LoadReq{g_set.leagueDir, g_demoPath, g_demo, g_champs.empty() || !g_data, g_hwnd};
  HANDLE h = CreateThread(nullptr, 256 * 1024, loadThread, rq, STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr);
  if (h) CloseHandle(h);
  else {
    delete rq;
    g_loading = false;
  }
  invalidate();
}

static void setupAuto() {
  if (!g_hwnd || g_test) return;
  KillTimer(g_hwnd, TIMER_AUTO);
  if (g_set.autoRefreshMin > 0) SetTimer(g_hwnd, TIMER_AUTO, (UINT)g_set.autoRefreshMin * 60000u, nullptr);
}

// Gives memory that is no longer needed back to Windows: once after loading, and whenever the window goes
// into the background or is minimised (then the drawing surface is released too and rebuilt on the next paint).
static void trimMemory() {
  HeapCompact(GetProcessHeap(), 0);
  SetProcessWorkingSetSize(GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1);
}
static void scheduleTrim(UINT ms = 1500) {
  static const bool off = !envVar(L"CHALLENGEWERK_NOTRIM").empty();
  if (off) return;
  if (g_hwnd && !g_test) SetTimer(g_hwnd, TIMER_TRIM, ms, nullptr);
}

// =====================================================================================
// Champion icons (worker thread: disk cache → League client, decode with WIC)
// =====================================================================================
static int iconPx() { return (int)std::lround(ICON_DIP * g_dpi / 96.f); }

static bool decodeIcon(IWICImagingFactory* wic, const std::string& png, int px, bool gray, std::vector<uint32_t>& out) {
  bool ok = false;
  IWICStream* st = nullptr;
  IWICBitmapDecoder* dec = nullptr;
  IWICBitmapFrameDecode* fr = nullptr;
  IWICBitmapScaler* sc = nullptr;
  IWICFormatConverter* cv = nullptr;
  if (SUCCEEDED(wic->CreateStream(&st)) && SUCCEEDED(st->InitializeFromMemory((BYTE*)png.data(), (DWORD)png.size())) &&
      SUCCEEDED(wic->CreateDecoderFromStream(st, nullptr, WICDecodeMetadataCacheOnDemand, &dec)) && SUCCEEDED(dec->GetFrame(0, &fr)) &&
      SUCCEEDED(wic->CreateBitmapScaler(&sc)) && SUCCEEDED(sc->Initialize(fr, (UINT)px, (UINT)px, WICBitmapInterpolationModeFant)) &&
      SUCCEEDED(wic->CreateFormatConverter(&cv)) &&
      SUCCEEDED(cv->Initialize(sc, GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom))) {
    out.assign((size_t)px * px, 0);
    ok = SUCCEEDED(cv->CopyPixels(nullptr, (UINT)px * 4, (UINT)(px * px * 4), (BYTE*)out.data()));
  }
  if (cv) cv->Release();
  if (sc) sc->Release();
  if (fr) fr->Release();
  if (dec) dec->Release();
  if (st) st->Release();
  if (!ok) return false;
  // Missing champions: desaturated and darker. All icons: rounded corners (premultiplied alpha).
  const float rad = 9.f * px / ICON_DIP;
  for (int y = 0; y < px; y++)
    for (int x = 0; x < px; x++) {
      uint32_t& p = out[(size_t)y * px + x];
      float b = float(p & 0xFF), g = float((p >> 8) & 0xFF), r = float((p >> 16) & 0xFF), a = float(p >> 24);
      if (gray) {
        float l = 0.299f * r + 0.587f * g + 0.114f * b;
        r = (r * 0.15f + l * 0.85f) * 0.72f;
        g = (g * 0.15f + l * 0.85f) * 0.72f;
        b = (b * 0.15f + l * 0.85f) * 0.72f;
      }
      float cx = x + 0.5f < rad ? rad : (x + 0.5f > px - rad ? px - rad : x + 0.5f);
      float cy = y + 0.5f < rad ? rad : (y + 0.5f > px - rad ? px - rad : y + 0.5f);
      float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
      float cov = std::clamp(rad - std::sqrt(dx * dx + dy * dy) + 0.5f, 0.f, 1.f);
      r *= cov; g *= cov; b *= cov; a *= cov;
      p = (uint32_t(a + 0.5f) << 24) | (uint32_t(r + 0.5f) << 16) | (uint32_t(g + 0.5f) << 8) | uint32_t(b + 0.5f);
    }
  return true;
}

static bool iconNetworkAllowed(LcuLock& lk) {
  std::wstring dir;
  EnterCriticalSection(&g_iconCs);
  dir = g_iconDir;
  LeaveCriticalSection(&g_iconCs);
  if (!lcuReadLock(dir, lk)) return false;
  std::string body;
  if (lcuGet(lk, "/lol-gameflow/v1/gameflow-phase", body) != 200) return false;
  Json j;
  j.src.swap(body);
  const std::string ph = j.parse() ? j.str(j.root()) : std::string();
  if (ph == "InProgress" || ph == "Reconnect") {  // never query during a match
    g_inGame = true;
    return false;
  }
  return true;
}

static DWORD WINAPI iconThread(LPVOID) {
  HRESULT co = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
  IWICImagingFactory* wic = nullptr;
  CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, __uuidof(IWICImagingFactory), (void**)&wic);
  int net = 0;  // 0 unknown, 1 allowed, 2 not available
  LcuLock lk;
  for (;;) {
    IconJob job;
    EnterCriticalSection(&g_iconCs);
    if (g_iconQ.empty()) {
      g_iconRunning = false;
      LeaveCriticalSection(&g_iconCs);
      break;
    }
    job = g_iconQ.front();
    g_iconQ.pop_front();
    LeaveCriticalSection(&g_iconCs);
    const int id = job.key / 2;
    const bool gray = job.key & 1;
    const std::wstring file = dataDir() + L"\\icons\\" + std::to_wstring(id) + L".png";
    std::string png;
    if (!readFile(file, png) || png.empty()) {
      png.clear();
      if (!g_demo) {
        if (net == 0) net = iconNetworkAllowed(lk) ? 1 : 2;
        if (net == 1) {
          const std::string path = "/lol-game-data/assets/v1/champion-icons/" + std::to_string(id) + ".png";
          if (lcuGet(lk, path.c_str(), png) == 200 && png.size() > 8) {
            makeDirs(dataDir() + L"\\icons");
            writeFileAtomic(file, png);
          } else {
            png.clear();
          }
        }
      }
    }
    IconPix* out = new IconPix{job.key, job.px, {}};
    if (!png.empty() && wic) decodeIcon(wic, png, job.px, gray, out->pix);
    if (!PostMessageW(g_hwnd, WM_APP_ICON, 0, (LPARAM)out)) delete out;
  }
  if (wic) wic->Release();
  if (SUCCEEDED(co)) CoUninitialize();
  return 0;
}

static ID2D1Bitmap* iconFor(int id, bool gray) {
  const int key = id * 2 + (gray ? 1 : 0);
  auto it = g_icons.find(key);
  if (it != g_icons.end()) return it->second.bmp;
  g_icons[key].st = 1;
  bool start = false;
  EnterCriticalSection(&g_iconCs);
  g_iconQ.push_back({key, iconPx()});
  g_iconDir = g_set.leagueDir;
  if (!g_iconRunning) start = g_iconRunning = true;
  LeaveCriticalSection(&g_iconCs);
  if (start) {
    HANDLE h = CreateThread(nullptr, 256 * 1024, iconThread, nullptr, STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr);
    if (h) CloseHandle(h);
    else {
      EnterCriticalSection(&g_iconCs);
      g_iconRunning = false;
      LeaveCriticalSection(&g_iconCs);
    }
  }
  return nullptr;
}

static void releaseIcons() {
  EnterCriticalSection(&g_iconCs);
  g_iconQ.clear();
  LeaveCriticalSection(&g_iconCs);
  for (auto& kv : g_icons)
    if (kv.second.bmp) kv.second.bmp->Release();
  g_icons.clear();
}
static bool iconsPending() {
  for (auto& kv : g_icons)
    if (kv.second.st == 1) return true;
  return false;
}

// =====================================================================================
// Layout
// =====================================================================================
struct Lay {
  float cx = 0, cw = 0;
  bool hasNear = false;
  int nearCols = 3, nearRows = 0;
  float nearY = 0, nearW = 0, toolY = 0, countY = 0, listY = 0, contentH = 0;
  float searchW = 0, segX = 0, segW = 0, segItemW[FI_COUNT] = {}, ddW[3] = {};
  std::vector<float> off, hgt;
} L;

static int gridCols(float w) { return std::max(1, (int)((w + CELL_GAP_X) / (CELL_W + CELL_GAP_X))); }
static float gridH(size_t n, int cols) {
  if (!n) return 24;
  int rows = (int)((n + (size_t)cols - 1) / (size_t)cols);
  return rows * CELL_H + (rows - 1) * CELL_GAP_Y;
}
static float panelHeight(const Challenge& c, float w) {
  ChampSplit s;
  champSplit(c, champQuery(c.id), s);
  const int cols = gridCols(w - 32);
  float h = 14 + 34 + 14;
  if (s.noDetail) h += 40;
  h += 26 + gridH(s.miss.size(), cols) + 16 + 26 + gridH(s.done.size(), cols) + 18;
  return h;
}
static float viewH() { return std::max(0.f, g_h - TOP_H); }
static void clampScroll() { g_scroll = std::clamp(g_scroll, 0.f, std::max(0.f, L.contentH - viewH())); }

static void layoutAll() {
  L.cx = SIDE_W + PAD;
  L.cw = std::max(240.f, g_w - SIDE_W - 2 * PAD);
  float y = 10;
  L.hasNear = !g_near.empty();
  if (L.hasNear) {
    L.nearCols = L.cw >= 1100 ? 6 : L.cw >= 540 ? 3 : 2;
    L.nearRows = (int)((g_near.size() + (size_t)L.nearCols - 1) / (size_t)L.nearCols);
    L.nearW = (L.cw - NEAR_GAP * (L.nearCols - 1)) / L.nearCols;
    L.nearY = y;
    y += 28 + L.nearRows * NEAR_H + (L.nearRows - 1) * NEAR_GAP + 24;
  }
  L.toolY = y;
  y += TOOL_H + 14;
  L.countY = y;
  y += 28;
  L.listY = y;
  L.off.resize(g_list.size());
  L.hgt.resize(g_list.size());
  float o = 0;
  for (size_t k = 0; k < g_list.size(); k++) {
    const Challenge& c = g_data->ch[(size_t)g_list[k]];
    float h = CARD_H;
    if (hasChampToggle(c) && isOpen(c.id)) h += panelHeight(c, L.cw);
    L.off[k] = o;
    L.hgt[k] = h;
    o += h + CARD_GAP;
  }
  L.contentH = L.listY + (g_list.empty() ? 240 : o - CARD_GAP) + 32;

  static float segBase[FI_COUNT] = {-1};
  if (segBase[0] < 0)
    for (int f = 0; f < FI_COUNT; f++) segBase[f] = f == FI_FAV ? 42 : textW(FILTER_LABEL[f], F_BODYB) + 26;
  L.segW = 6;
  for (int f = 0; f < FI_COUNT; f++) {
    L.segItemW[f] = segBase[f];
    L.segW += segBase[f];
  }
  L.searchW = std::clamp(L.cw - L.segW - 12, 160.f, 440.f);
  L.segX = L.cx + L.searchW + 12;
  const float avail = L.cw - 16;
  L.ddW[0] = std::min(200.f, avail * 0.30f);
  L.ddW[1] = std::min(210.f, avail * 0.31f);
  L.ddW[2] = std::min(250.f, avail * 0.39f);
}

// =====================================================================================
// Painting
// =====================================================================================
static int& caretRef(int fo) { return fo == FO_SEARCH ? g_qCaret : fo == FO_CHAMP ? g_cqCaret : g_dirCaret; }
static float caretX(const std::wstring& s, int f, int pos) {
  if (s.empty() || pos <= 0) return 0;
  IDWriteTextLayout* l = layoutOf(s, f, 10000, 40, AL_L, false, false, false);
  if (!l) return 0;
  FLOAT x = 0, y = 0;
  DWRITE_HIT_TEST_METRICS m{};
  l->HitTestTextPosition((UINT32)std::min<size_t>((size_t)pos, s.size()), FALSE, &x, &y, &m);
  l->Release();
  return x;
}

static void textField(RF r, int fo, int64_t arg, const std::wstring& val, const wchar_t* ph, uint8_t act, uint8_t clearAct,
                      bool searchIcon, uint32_t bg) {
  const bool focused = g_focus == fo && (fo != FO_CHAMP || g_focusArg == arg);
  const bool hov = g_hovAct == act && g_hovArg == arg;
  fillR(r, 10, bg);
  strokeR(inset(r, 0.5f), 9.5f, focused ? (uint32_t)K_GOLD : hov ? 0x3A4352u : (uint32_t)K_LINE, focused ? 1.3f : 1.f);
  hit(r, act, arg);
  float tx = r.left + 12;
  if (searchIcon) {
    text(ic(0xE721), F_ICON, R(r.left + 10, r.top, r.left + 32, r.bottom), K_SUBTLE, AL_C);
    tx = r.left + 36;
  }
  const bool clearBtn = clearAct && !val.empty();
  RF tr = R(tx, r.top, r.right - (clearBtn ? 34 : 10), r.bottom);
  float off = 0;
  if (val.empty()) {
    if (!focused || fo != FO_DIR) text(ph, F_BODY, tr, K_SUBTLE);
  } else {
    float cx = focused ? caretX(val, F_BODY, caretRef(fo)) : 0;
    off = std::max(0.f, cx - (tr.right - tr.left) + 2);
    g_rt->PushAxisAlignedClip(&tr, D2D1_ANTIALIAS_MODE_ALIASED);
    IDWriteTextLayout* l = layoutOf(val, F_BODY, 10000, r.bottom - r.top, AL_L, false, false, false);
    if (l) {
      setColor(K_TEXT);
      g_rt->DrawTextLayout(D2D1::Point2F(tx - off, r.top), l, g_br, D2D1_DRAW_TEXT_OPTIONS_NONE);
      l->Release();
    }
    g_rt->PopAxisAlignedClip();
  }
  g_fields.push_back({act, arg, tx - off});
  if (focused) {
    float x = tx - off + caretX(val, F_BODY, caretRef(fo));
    line(x + 0.5f, r.top + 9, x + 0.5f, r.bottom - 9, K_GOLD, 1.4f);
  }
  if (clearBtn) {
    RF cr = R(r.right - 31, r.top + (r.bottom - r.top - 24) / 2, r.right - 7, r.top + (r.bottom - r.top + 24) / 2);
    const bool ch = g_hovAct == clearAct && g_hovArg == arg;
    if (ch) fillR(cr, 6, K_HOVER);
    text(ic(0xE711), F_ICONS, cr, ch ? K_TEXT : K_MUTED, AL_C);
    hit(cr, clearAct, arg);
  }
}

static void dropdownBtn(int id, RF r, const std::wstring& label, wchar_t icon, uint32_t gem = NOCOL) {
  const bool open = g_dd == id, hov = g_hovAct == A_DROPDOWN && g_hovArg == id;
  fillR(r, 10, open || hov ? K_SURF2 : K_SURF);
  strokeR(inset(r, 0.5f), 9.5f, open ? K_GOLD : K_LINE, 1.f, open ? 0.85f : 1.f);
  float tx = r.left + 12;
  if (gem != NOCOL) {
    diamond(r.left + 20, (r.top + r.bottom) / 2, 8, gem, 1, 0);
    tx = r.left + 34;
  } else if (icon) {
    text(ic(icon), F_ICON, R(r.left + 9, r.top, r.left + 31, r.bottom), K_SUBTLE, AL_C);
    tx = r.left + 36;
  }
  text(label, F_BODY, R(tx, r.top, r.right - 30, r.bottom), K_TEXT);
  text(ic(0xE70D), F_ICONS, R(r.right - 30, r.top, r.right - 10, r.bottom), K_MUTED, AL_C);
  hit(r, A_DROPDOWN, id);
  if (open) g_ddAnchor = r;
}

static int ddItems(int id, std::vector<std::wstring>& items, std::vector<uint32_t>& gems) {
  items.clear();
  gems.clear();
  switch (id) {
    case DD_CAT: {
      items.push_back(L"Alle Kategorien");
      int cur = 0;
      for (size_t k = 0; k < g_cats.size(); k++) {
        items.push_back(CAT_DE[g_cats[k]]);
        if (g_cats[k] == g_cat) cur = (int)k + 1;
      }
      gems.assign(items.size(), NOCOL);
      return cur;
    }
    case DD_CAP:
      items.push_back(L"Alle Stufen");
      gems.push_back(NOCOL);
      for (int l = L_IRON; l < L_COUNT; l++) {
        items.push_back(std::wstring(L"bis ") + LEVEL_DE[l]);
        gems.push_back(LEVEL_COLOR[l]);
      }
      return g_set.maxLevel > 0 ? g_set.maxLevel : 0;
    case DD_SORT:
      for (int s = 0; s < SO_COUNT; s++) items.push_back(SORT_LABEL[s]);
      gems.assign(items.size(), NOCOL);
      return g_sort;
    case DD_AUTO: {
      int cur = 0;
      for (int k = 0; k < 4; k++) {
        items.push_back(AUTO_LABEL[k]);
        if (AUTO_VALUE[k] == g_tmp.autoRefreshMin) cur = k;
      }
      gems.assign(items.size(), NOCOL);
      return cur;
    }
  }
  return 0;
}

static void paintNear(float y) {
  const auto& ch = g_data->ch;
  rich(Rich(L"AM NÄCHSTEN DRAN"), F_CAP, R(L.cx + 2, y, L.cx + L.cw, y + 20), K_GOLD, AL_L, false, false, 1.1f);
  const float gy = y + 28;
  for (size_t k = 0; k < g_near.size(); k++) {
    const int i = g_near[k];
    const Challenge& c = ch[(size_t)i];
    const VState& v = g_v[(size_t)i];
    const int colI = (int)(k % (size_t)L.nearCols), row = (int)(k / (size_t)L.nearCols);
    const float x = L.cx + colI * (L.nearW + NEAR_GAP), yy = gy + row * (NEAR_H + NEAR_GAP);
    RF r = R(x, yy, x + L.nearW, yy + NEAR_H);
    const bool hov = g_hovAct == A_NEAR && g_hovArg == c.id;
    fillR(r, 12, hov ? K_SURF2 : K_SURF);
    if (hov) strokeR(inset(r, 0.5f), 11.5f, K_GOLD, 1.f, 0.55f);
    const uint32_t nc = c.next < L_COUNT ? LEVEL_COLOR[c.next] : K_GOLD;
    const float rcx = x + 34, rcy = yy + NEAR_H / 2;
    ring(rcx, rcy, 18, v.pct, nc);
    text(std::to_wstring((int)std::lround(v.pct * 100)) + L"%", F_RING, R(rcx - 18, rcy - 10, rcx + 18, rcy + 10), K_TEXT, AL_C);
    text(c.name, F_BODYB, R(x + 64, yy + 13, r.right - 12, yy + 33), K_TEXT);
    Rich sub;
    sub.add(L"noch ").add(fmtNum(v.remaining), K_TEXT, true).add(L" bis ");
    if (c.next < L_COUNT) sub.add(LEVEL_DE[c.next], nc);
    rich(sub, F_SMALL, R(x + 64, yy + 35, r.right - 12, yy + 55), K_MUTED);
    hit(r, A_NEAR, c.id);
  }
}

static std::wstring tierName(const Challenge& c, double v) {
  for (int k = 0; k < c.nThr; k++)
    if (c.thrVal[k] == v) return LEVEL_DE[c.thrLevel[k]];
  return fmtNum(v);
}

static void paintProgress(const Challenge& c, const VState& v, float px, float y, float pw) {
  const RF numsR = R(px, y + 12, px + pw - 52, y + 32), pctR = R(px + pw - 60, y + 12, px + pw, y + 32);
  const float barY = y + 38;
  const RF restR = R(px, y + 49, px + pw, y + 84);
  const uint32_t curC = LEVEL_COLOR[c.cur];
  if (v.capped) {
    text(std::wstring(L"Ziel (") + LEVEL_DE[g_set.maxLevel] + L") erreicht", F_SMALL, R(px, y + 12, px + pw - 60, y + 32), K_MUTED);
    text(fmtNum(c.current), F_SMALLB, pctR, K_TEXT, AL_R);
    bar(px, barY, pw, 1, curC);
    Rich r(L"nächste Stufe ");
    if (c.next < L_COUNT) r.add(LEVEL_DE[c.next], LEVEL_COLOR[c.next]);
    r.add(L" ausgeblendet");
    rich(r, F_SMALL, restR, K_MUTED, AL_L, true, true);
  } else if (v.maxed) {
    text(L"Höchste Stufe erreicht", F_SMALL, R(px, y + 12, px + pw - 60, y + 32), K_MUTED);
    text(fmtNum(c.current), F_SMALLB, pctR, K_TEXT, AL_R);
    bar(px, barY, pw, 1, curC);
  } else if (v.ladder) {
    text(std::wstring(L"Ranglisten-Stufe (") + (c.next < L_COUNT ? LEVEL_DE[c.next] : L"") + L")", F_SMALL,
         R(px, y + 12, px + pw - 60, y + 32), K_MUTED);
    text(fmtNum(c.current), F_SMALLB, pctR, K_TEXT, AL_R);
    bar(px, barY, pw, 1, curC, 0.5f);
    std::wstring r = c.position ? L"Platz " + fmtNum((double)c.position) : L"Platzierungsbasiert";
    if (c.percentile >= 0) r += L" · Top " + fmtNum(c.percentile * 100) + L" %";
    text(r, F_SMALL, restR, K_MUTED, AL_L, true, true);
  } else {
    const int pct = (int)std::lround(std::max(0.f, v.pct) * 100);
    const uint32_t nc = c.next < L_COUNT ? LEVEL_COLOR[c.next] : K_GOLD;
    const std::wstring nextName = c.next < L_COUNT ? LEVEL_DE[c.next] : L"";
    Rich nums;
    if (c.tierNames) nums.add(L"Rang: ").add(tierName(c, c.current), K_TEXT, true).add(L" → ").add(tierName(c, c.nextVal));
    else nums.add(fmtNum(c.current), K_TEXT, true).add(L" / " + fmtNum(c.nextVal));
    rich(nums, F_SMALL, numsR, K_MUTED);
    text(std::to_wstring(pct) + L" %", F_SMALLB, pctR, K_TEXT, AL_R);
    bar(px, barY, pw, v.pct, nc);
    Rich rest;
    if (v.remaining == 0) rest.add(L"Ziel für ").add(nextName, nc).add(L" erreicht – Aktualisierung durch Riot ausstehend");
    else if (c.tierNames) rest.add(L"Noch " + fmtNum(v.remaining) + L" Rang-Stufe(n) bis ").add(nextName, nc);
    else rest.add(c.reverse ? L"Senken um " : L"Noch ").add(fmtNum(v.remaining), K_TEXT, true).add(L" bis ").add(nextName, nc);
    rich(rest, F_SMALL, restR, K_MUTED, AL_L, true, true);
  }
  // level steps (Grandmaster/Challenger are ranking based and have no fixed value)
  float x = px + 4;
  const float py = y + 92;
  for (int k = 0; k < c.nThr; k++) {
    const int lv = c.thrLevel[k];
    if (lv >= L_GRANDMASTER) continue;
    const bool reached = lv <= c.cur;
    if (reached) diamond(x, py, 7, LEVEL_COLOR[lv], 1, 0);
    else diamond(x, py, 7, LEVEL_COLOR[lv], 0.12f, 1.f, K_SUBTLE);
    hit(R(x - 7, py - 8, x + 7, py + 8), A_TIP, 0, std::wstring(LEVEL_DE[lv]) + L": " + fmtNum(c.thrVal[k]));
    x += 15;
  }
}

static void paintChamp(int id, float x, float y, bool done) {
  RF pic = R(x + (CELL_W - ICON_DIP) / 2, y, x + (CELL_W + ICON_DIP) / 2, y + ICON_DIP);
  fillR(pic, 9, K_SURF2);
  ID2D1Bitmap* b = iconFor(id, !done);
  const std::wstring name = champName(id);
  if (b) g_rt->DrawBitmap(b, &pic, 1.f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, nullptr);
  else text(name.substr(0, 2), F_SMALLB, pic, K_MUTED, AL_C);
  strokeR(inset(pic, 0.75f), 8.5f, done ? K_GREEN : K_RED, 1.5f, done ? 0.95f : 0.45f);
  if (done) {
    RF cb = R(pic.right - 14, pic.bottom - 14, pic.right + 2, pic.bottom + 2);
    fillR(cb, 5, K_GREEN);
    text(ic(0xE73E), F_ICONS, cb, K_INK, AL_C);
  }
  text(name, F_TINY, R(x - 2, y + ICON_DIP + 3, x + CELL_W + 2, y + ICON_DIP + 20), done ? K_TEXT : K_MUTED, AL_C);
}

static void paintGrid(const std::vector<int>& ids, bool done, float x, float y, int cols) {
  if (ids.empty()) {
    text(L"–", F_SMALL, R(x, y, x + 40, y + 22), K_SUBTLE);
    return;
  }
  for (size_t k = 0; k < ids.size(); k++) {
    const float cx = x + (float)(k % (size_t)cols) * (CELL_W + CELL_GAP_X);
    const float cy = y + (float)(k / (size_t)cols) * (CELL_H + CELL_GAP_Y);
    if (cy + CELL_H < TOP_H || cy > g_h) continue;  // only visible icons are loaded and drawn
    paintChamp(ids[k], cx, cy, done);
  }
}

static void paintPanel(const Challenge& c, float x, float y, float w) {
  ChampSplit s;
  champSplit(c, champQuery(c.id), s);
  line(x + 16, y + 0.5f, x + w - 16, y + 0.5f, K_LINE);
  const float ix = x + 16, iw = w - 32;
  float cy = y + 14;
  textField(R(ix, cy, ix + std::min(280.f, iw), cy + 34), FO_CHAMP, c.id, champQuery(c.id), L"Champion suchen …",
            A_CHAMP_SEARCH, A_CHAMP_CLEAR, true, K_BG);
  cy += 34 + 14;
  if (s.noDetail) {
    text(L"Der Client liefert für diese Challenge keine Liste der bereits gezählten Champions – unten stehen alle möglichen.",
         F_SMALL, R(ix, cy, ix + iw, cy + 36), K_AMBER, AL_L, true, true);
    cy += 40;
  }
  const int cols = gridCols(iw);
  rich(Rich(L"FEHLEN NOCH  ").add(std::to_wstring(s.missAll), K_TEXT, true), F_CAP, R(ix, cy, ix + iw, cy + 18), K_MUTED, AL_L,
       false, false, 0.8f);
  cy += 26;
  paintGrid(s.miss, false, ix, cy, cols);
  cy += gridH(s.miss.size(), cols) + 16;
  rich(Rich(L"BEREITS ABGEHAKT  ").add(std::to_wstring(s.doneAll), K_TEXT, true), F_CAP, R(ix, cy, ix + iw, cy + 18), K_MUTED,
       AL_L, false, false, 0.8f);
  cy += 26;
  paintGrid(s.done, true, ix, cy, cols);
}

static void paintCard(int idx, float y, float h) {
  const Challenge& c = g_data->ch[(size_t)idx];
  const VState& v = g_v[(size_t)idx];
  const float x = L.cx, w = L.cw;
  const bool hov = g_hovCard == c.id;
  RF r = R(x, y, x + w, y + h);
  fillR(r, 12, hov ? K_SURF2 : K_SURF);
  if (g_flash == c.id) strokeR(inset(r, 0.75f), 11.5f, K_GOLD, 1.5f);
  hit(r, A_CARD, c.id);

  // level emblem
  const float bcx = x + 38, bcy = y + 52;
  const uint32_t lc = LEVEL_COLOR[c.cur];
  diamond(bcx, bcy, 28, lc, 0.16f, 1.6f);
  text(LEVEL_SHORT[c.cur], F_SMALLB, R(bcx - 16, bcy - 11, bcx + 16, bcy + 11), c.cur ? lc : K_MUTED, AL_C);
  hit(R(bcx - 21, bcy - 21, bcx + 21, bcy + 21), A_TIP, 0, std::wstring(L"Aktuelle Stufe: ") + LEVEL_DE[c.cur]);

  const float progW = std::clamp(w * 0.27f, 200.f, 270.f);
  const float px = x + w - 16 - 36 - progW;
  const float mx = x + 74, mw = px - 22 - mx;
  text(c.name, F_H, R(mx, y + 12, mx + mw, y + 34), K_TEXT);
  text(c.desc, F_SMALL, R(mx, y + 35, mx + mw, y + 70), K_MUTED, AL_L, true, true);

  // tags
  float tx = mx;
  const float ty = y + 76, tmax = mx + mw;
  auto chip = [&](const Rich& t, uint32_t fg, uint32_t bg, float bga, uint32_t border, uint8_t act, int64_t arg) {
    const float cw = richW(t, F_TAG) + 18;
    if (tx + cw > tmax) return false;
    RF cr = R(tx, ty, tx + cw, ty + 22);
    const bool ch = act && g_hovAct == act && g_hovArg == arg;
    fillR(cr, 11, bg, ch ? bga * 1.8f : bga);
    if (border != NOCOL) strokeR(inset(cr, 0.5f), 10.5f, border, 1.f, ch ? 0.9f : 0.45f);
    rich(t, F_TAG, R(cr.left + 9, cr.top, cr.right - 6, cr.bottom), fg);
    if (act) hit(cr, act, arg);
    tx += cw + 6;
    return true;
  };
  const uint32_t chipBg = hov ? K_HOVER : K_SURF2;
  if (hasChampToggle(c)) {
    ChampSplit s;
    champSplit(c, std::wstring(), s);
    Rich t;
    t.add(L"✓ " + std::to_wstring(s.doneAll), K_GREEN, true).add(L"  ·  " + std::to_wstring(s.missAll) + L" fehlen  ");
    t.add(isOpen(c.id) ? L"▴" : L"▾");
    chip(t, K_GOLD, K_GOLD, 0.10f, K_GOLD, A_CHAMP_TOGGLE, c.id);
  }
  if (c.cat) chip(Rich(CAT_DE[c.cat]), K_MUTED, chipBg, 1, NOCOL, 0, 0);
  if (!c.parent.empty()) chip(Rich(c.parent), K_MUTED, chipBg, 1, NOCOL, 0, 0);
  for (int m = M_RANKED; m < M_ANY; m++)
    if (c.modes & modeBit(m)) chip(Rich(MODE_TAG[m]), K_TEAL, chipBg, 1, NOCOL, 0, 0);
  if (c.retired) chip(Rich(L"eingestellt"), K_AMBER, chipBg, 1, NOCOL, 0, 0);

  paintProgress(c, v, px, y, progW);

  // favourite
  RF sr = R(x + w - 16 - 32, y + 10, x + w - 14, y + 42);
  const bool fav = isFav(c.id), sh = g_hovAct == A_STAR && g_hovArg == c.id;
  if (sh) fillR(sr, 8, K_HOVER);
  text(ic(fav ? 0xE735 : 0xE734), F_ICONL, sr, fav ? K_GOLD : sh ? K_TEXT : K_SUBTLE, AL_C);
  hit(sr, A_STAR, c.id);

  if (h > CARD_H + 1) paintPanel(c, x, y + CARD_H, w);
}

static void paintEmpty(float y) {
  std::wstring t, d;
  if (g_loading && !g_data && g_status == ST_IDLE) {
    t = L"Lade Challenges …";
    d = L"Verbinde mit dem League-Client.";
  } else {
    switch (g_status) {
      case ST_NOTFOUND:
        t = L"League of Legends nicht gefunden";
        d = L"Wähle in den Einstellungen den Installationsordner, z. B. C:\\Riot Games\\League of Legends.";
        break;
      case ST_INGAME:
        t = L"Match läuft";
        d = L"Während eines Matches werden keine Daten abgefragt. Nach dem Spiel auf „Aktualisieren“ klicken.";
        break;
      case ST_LOADING:
        t = L"Client lädt noch";
        d = L"Der League-Client ist noch nicht bereit – gleich erneut aktualisieren.";
        break;
      default:
        t = L"League-Client starten";
        d = L"Starte den League-Client und melde dich an, dann auf „Aktualisieren“ klicken.";
    }
  }
  const float cx = L.cx + L.cw / 2;
  diamond(cx, y + 46, 34, K_GOLD, 0.08f, 1.5f, 0x5A4D33);
  text(t, F_HEAD, R(L.cx, y + 84, L.cx + L.cw, y + 114), K_TEXT, AL_C);
  text(d, F_BODY, R(L.cx + 40, y + 116, L.cx + L.cw - 40, y + 160), K_MUTED, AL_C, true, true);
}

static void paintList(float y0) {
  if (!g_data) { paintEmpty(y0); return; }
  if (g_list.empty()) {
    text(L"Keine Challenges für diese Auswahl.", F_BODY, R(L.cx, y0 + 30, L.cx + L.cw, y0 + 70), K_MUTED, AL_C);
    return;
  }
  const float vTop = TOP_H, vBot = g_h;
  for (size_t k = 0; k < g_list.size(); k++) {
    const float y = y0 + L.off[k];
    if (y > vBot) break;
    if (y + L.hgt[k] < vTop) continue;
    paintCard(g_list[k], y, L.hgt[k]);
  }
}

static void paintToolbar(float y, bool stuck) {
  if (stuck) {
    fill(R(SIDE_W, TOP_H, g_w, y + TOOL_H + 12), K_BG);
    line(SIDE_W, y + TOOL_H + 11.5f, g_w, y + TOOL_H + 11.5f, K_LINE);
  }
  const float x = L.cx;
  textField(R(x, y, x + L.searchW, y + 36), FO_SEARCH, 0, g_q, L"Challenge suchen …", A_SEARCH, A_CLEAR_SEARCH, true, K_SURF);
  RF seg = R(L.segX, y, L.segX + L.segW, y + 36);
  fillR(seg, 10, K_SURF);
  strokeR(inset(seg, 0.5f), 9.5f, K_LINE);
  float sx = seg.left + 3;
  for (int f = 0; f < FI_COUNT; f++) {
    RF r = R(sx, seg.top + 3, sx + L.segItemW[f], seg.bottom - 3);
    const bool act = g_filter == f, hov = g_hovAct == A_FILTER && g_hovArg == f;
    if (act) fillR(r, 7.5f, K_HOVER);
    else if (hov) fillR(r, 7.5f, K_SURF2);
    if (f == FI_FAV) text(ic(act ? 0xE735 : 0xE734), F_ICON, r, act ? K_GOLD : hov ? K_TEXT : K_MUTED, AL_C);
    else text(FILTER_LABEL[f], act ? F_BODYB : F_BODY, r, act || hov ? K_TEXT : K_MUTED, AL_C);
    hit(r, A_FILTER, f, f == FI_FAV ? L"Nur Favoriten" : L"");
    sx += L.segItemW[f];
  }
  const float y2 = y + 44;
  float dx = x;
  dropdownBtn(DD_CAT, R(dx, y2, dx + L.ddW[0], y2 + 34), g_cat < 0 ? L"Alle Kategorien" : CAT_DE[g_cat], 0xE8EC);
  dx += L.ddW[0] + 8;
  dropdownBtn(DD_CAP, R(dx, y2, dx + L.ddW[1], y2 + 34),
              g_set.maxLevel > 0 ? std::wstring(L"Ziel: bis ") + LEVEL_DE[g_set.maxLevel] : L"Ziel: alle Stufen", 0xE7C1,
              g_set.maxLevel > 0 ? LEVEL_COLOR[g_set.maxLevel] : NOCOL);
  dx += L.ddW[1] + 8;
  dropdownBtn(DD_SORT, R(dx, y2, dx + L.ddW[2], y2 + 34), SORT_LABEL[g_sort], 0xE8CB);
}

static void paintScrollbar() {
  const float vh = viewH();
  if (L.contentH <= vh + 0.5f) return;
  const float trackY = TOP_H + 6, trackH = vh - 12;
  const float thumbH = std::max(40.f, trackH * vh / L.contentH);
  const float maxS = L.contentH - vh;
  const float thumbY = trackY + (trackH - thumbH) * (g_scroll / maxS);
  const bool hot = g_drag || g_hovAct == A_THUMB || g_hovAct == A_TRACK;
  const float tw = hot ? 8.f : 5.f, cx = g_w - 9;
  hit(R(g_w - 18, trackY, g_w, trackY + trackH), A_TRACK);
  RF th = R(cx - tw / 2, thumbY, cx + tw / 2, thumbY + thumbH);
  fillR(th, tw / 2, g_drag ? (uint32_t)K_GOLD : hot ? 0x465063u : 0x2E3644u);
  hit(R(g_w - 18, thumbY, g_w, thumbY + thumbH), A_THUMB);
}

static Rich statusRich(uint32_t& dot) {
  Rich r;
  const std::wstring stand = g_data ? L" · zeige Stand " + g_stamp : L"";
  switch (g_status) {
    case ST_OK:
      dot = K_GREEN;
      r.add(g_data && g_data->demo ? L"Demo-Daten" : L"Verbunden", K_TEXT, true)
          .add(L" · " + std::to_wstring(g_data ? g_data->ch.size() : 0) + L" Challenges · Stand " + g_stamp);
      break;
    case ST_INGAME:
      dot = K_AMBER;
      r.add(L"Match läuft", K_TEXT, true).add(L" – Abfragen pausiert, bis das Spiel vorbei ist" + stand);
      break;
    case ST_LOADING:
      dot = K_AMBER;
      r.add(L"Client lädt noch", K_TEXT, true).add(L" – gleich erneut versuchen" + stand);
      break;
    case ST_NOTFOUND:
      dot = K_RED;
      r.add(L"League nicht gefunden", K_TEXT, true).add(L" – Ordner in den Einstellungen wählen");
      break;
    case ST_OFFLINE:
      dot = K_RED;
      r.add(L"Client nicht gestartet", K_TEXT, true).add(stand);
      break;
    default:
      dot = K_SUBTLE;
      r.add(L"Verbinde …", K_TEXT, true);
  }
  if (g_loading && g_status != ST_IDLE) r.add(L" · aktualisiere …");
  return r;
}

static void paintTop(bool scrolled) {
  fill(R(SIDE_W, 0, g_w, TOP_H), K_BG);
  if (scrolled) line(SIDE_W, TOP_H - 0.5f, g_w, TOP_H - 0.5f, K_LINE);
  const float x = SIDE_W + PAD;
  RF setR = R(g_w - PAD - 38, 13, g_w - PAD, 51);
  const bool sh = g_hovAct == A_SETTINGS;
  fillR(setR, 10, sh ? K_SURF2 : K_SURF);
  strokeR(inset(setR, 0.5f), 9.5f, K_LINE);
  text(ic(0xE713), F_ICONL, setR, sh ? K_TEXT : K_MUTED, AL_C);
  hit(setR, A_SETTINGS, 0, L"Einstellungen");
  const std::wstring rl = g_loading ? L"Lädt …" : L"Aktualisieren";
  const float rw = textW(rl, F_BODYB) + 52;
  RF rr = R(setR.left - 10 - rw, 13, setR.left - 10, 51);
  const bool rh = g_hovAct == A_REFRESH;
  fillR(rr, 10, K_GOLD, g_loading ? 0.5f : rh ? 1.f : 0.9f);
  text(ic(0xE72C), F_ICON, R(rr.left + 12, rr.top, rr.left + 34, rr.bottom), K_INK, AL_C);
  text(rl, F_BODYB, R(rr.left + 38, rr.top, rr.right - 10, rr.bottom), K_INK);
  if (!g_loading) hit(rr, A_REFRESH, 0, L"Aktualisieren (F5)");
  const float tmax = rr.left - 20;
  const float tw = textBaseline(MODE_LABEL[g_mode], F_TITLE, x, 31, tmax - x, K_TEXT);
  if (x + tw + 14 < tmax) textBaseline(MODE_HINT[g_mode], F_SMALL, x + tw + 12, 31, tmax - x - tw - 12, K_SUBTLE);
  uint32_t dot = K_SUBTLE;
  Rich st = statusRich(dot);
  circle(x + 4, 48, 3.5f, dot);
  rich(st, F_SMALL, R(x + 14, 39, tmax, 57), K_MUTED);
}

static void paintSide() {
  fill(R(0, 0, SIDE_W, g_h), K_SIDE);
  line(SIDE_W - 0.5f, 0, SIDE_W - 0.5f, g_h, K_LINE);
  diamond(31, 33, 16, K_GOLD, 1, 0);
  diamond(31, 33, 6, 0xF7E7BC, 1, 0);
  text(L"Challengewerk", F_BRAND, R(50, 19, SIDE_W - 16, 47), K_TEXT);

  RF pc = R(16, 62, SIDE_W - 16, 140);
  fillR(pc, 12, K_SURF);
  if (g_data && (g_data->hasPlayer || g_data->overall >= 0)) {
    Rich n(g_data->gameName.empty() ? L"Unbekannt" : g_data->gameName, K_TEXT, true);
    if (!g_data->tagLine.empty()) n.add(L" #" + g_data->tagLine, K_SUBTLE);
    rich(n, F_BODY, R(pc.left + 14, pc.top + 9, pc.right - 12, pc.top + 31), K_TEXT);
    if (g_data->overall >= 0) {
      const uint32_t lc = LEVEL_COLOR[g_data->overall];
      diamond(pc.left + 19, pc.top + 42, 8, lc, 1, 0);
      Rich l(LEVEL_DE[g_data->overall], lc, true);
      if (g_data->points >= 0) l.add(L" · " + fmtNum(g_data->points) + L" Punkte", K_MUTED);
      rich(l, F_SMALL, R(pc.left + 30, pc.top + 32, pc.right - 12, pc.top + 52), K_MUTED);
    }
    if (!g_data->title.empty()) text(L"Titel: " + g_data->title, F_SMALL, R(pc.left + 14, pc.top + 52, pc.right - 12, pc.top + 72), K_SUBTLE);
  } else {
    text(L"Kein Spieler geladen", F_SMALL, inset(pc, 14), K_SUBTLE);
  }

  rich(Rich(L"SPIELMODI"), F_CAP, R(28, 154, SIDE_W - 16, 172), K_SUBTLE, AL_L, false, false, 1.1f);
  float y = 178;
  for (int m = 0; m < M_COUNT; m++) {
    RF r = R(12, y, SIDE_W - 12, y + 34);
    const bool act = g_mode == m, hov = g_hovAct == A_MODE && g_hovArg == m;
    if (act) {
      fillR(r, 9, K_SURF2);
      fillR(R(r.left, r.top + 9, r.left + 3, r.bottom - 9), 1.5f, K_GOLD);
    } else if (hov) {
      fillR(r, 9, K_SURF);
    }
    circle(r.left + 18, r.top + 17, 4, MODE_COLOR[m], act || hov ? 1.f : 0.8f);
    text(MODE_LABEL[m], F_BODY, R(r.left + 32, r.top, r.right - 58, r.bottom), act || hov ? K_TEXT : K_MUTED);
    if (g_data) {
      Rich cnt(std::to_wstring(g_modeOpen[m]), act ? K_TEXT : K_MUTED, act);
      cnt.add(L"/" + std::to_wstring(g_modeTotal[m]), K_SUBTLE);
      rich(cnt, F_SMALL, R(r.right - 62, r.top, r.right - 10, r.bottom), K_MUTED, AL_R);
    }
    hit(r, A_MODE, m, g_data ? std::to_wstring(g_modeOpen[m]) + L" offen von " + std::to_wstring(g_modeTotal[m]) : L"");
    y += 36;
  }
  const float fy = g_h - 48;
  if (fy > y + 4) {
    line(16, fy + 0.5f, SIDE_W - 16, fy + 0.5f, K_LINE);
    RF fr = R(16, fy + 7, SIDE_W - 16, fy + 41);
    text(ic(0xEA18), F_ICON, R(fr.left + 4, fr.top, fr.left + 26, fr.bottom), K_TEAL, AL_C);
    text(L"Nur Client-API · lesend", F_SMALL, R(fr.left + 32, fr.top, fr.right, fr.bottom), K_TEAL);
    hit(fr, A_TIP, 0,
        L"Nur lesender Zugriff auf die lokale Client-API (127.0.0.1). Kein Zugriff auf das Spiel, seinen Speicher oder Prozesse.");
  }
}

static void checkbox(int k, const wchar_t* label, bool on, float x, float y) {
  RF row = R(x, y, x + textW(label, F_BODY) + 36, y + 28);
  const bool hov = g_hovAct == A_CHECK && g_hovArg == k;
  RF b = R(x, y + 5, x + 18, y + 23);
  if (on) {
    fillR(b, 5, K_GOLD);
    text(ic(0xE73E), F_ICONS, b, K_INK, AL_C);
  } else {
    fillR(b, 5, K_BG);
    strokeR(inset(b, 0.6f), 4.5f, hov ? K_MUTED : K_SUBTLE, 1.2f);
  }
  text(label, F_BODY, R(x + 30, y, row.right, y + 28), K_TEXT);
  hit(row, A_CHECK, k);
}

static void button(RF r, const wchar_t* label, bool primary, uint8_t act) {
  const bool hov = g_hovAct == act;
  if (primary) fillR(r, 10, K_GOLD, hov ? 1.f : 0.9f);
  else {
    fillR(r, 10, hov ? K_HOVER : K_SURF2);
    strokeR(inset(r, 0.5f), 9.5f, K_LINE);
  }
  text(label, F_BODYB, r, primary ? K_INK : K_TEXT, AL_C);
  hit(r, act);
}

static void paintSettings() {
  fill(R(0, 0, g_w, g_h), K_BLACK, 0.55f);
  hit(R(0, 0, g_w, g_h), A_BLOCK);
  static const wchar_t* const bullets[] = {
      L"Liest ausschließlich die lockfile des League-Clients und fragt dessen lokale API (127.0.0.1) per GET ab.",
      L"Kein Zugriff auf das Spiel, dessen Speicher, Prozesse oder Dateien – keine Injection, kein Overlay, keine Automatisierung.",
      L"Während eines laufenden Matches werden keine Daten abgefragt.",
      L"Keine Verbindung ins Internet."};
  const float pw = std::min(560.f, g_w - 48), px = (g_w - pw) / 2, ix = px + 26, iw = pw - 52;
  const float bw = iw - 46;
  float bh[4], infoH = 14 + 22 + 8;
  for (int k = 0; k < 4; k++) {
    bh[k] = textH(bullets[k], F_SMALL, bw);
    infoH += bh[k] + 5;
  }
  infoH += 6 + 22 + 14;
  const float lh = textH(LEGAL, F_TINY, iw);
  const float ph = 24 + 30 + 16 + 22 + 36 + 16 + 22 + 36 + 18 + 28 + 6 + 28 + 16 + infoH + 14 + lh + 18 + 38 + 24;
  const float py = std::max(12.f, (g_h - ph) / 2);
  RF p = R(px, py, px + pw, py + ph);
  shadow(p, 16);
  fillR(p, 16, K_SURF);
  strokeR(inset(p, 0.5f), 15.5f, K_LINE);
  hit(p, A_BLOCK);
  float y = py + 24;
  text(L"Einstellungen", F_HEAD, R(ix, y, ix + iw, y + 30), K_TEXT);
  y += 30 + 16;
  text(L"League-of-Legends-Ordner", F_SMALL, R(ix, y, ix + iw, y + 20), K_MUTED);
  y += 22;
  textField(R(ix, y, ix + iw - 48, y + 36), FO_DIR, 0, g_tmp.leagueDir, L"automatisch erkannt", A_DIR, 0, false, K_BG);
  RF pr = R(ix + iw - 40, y, ix + iw, y + 36);
  const bool ph2 = g_hovAct == A_PICK;
  fillR(pr, 10, ph2 ? K_HOVER : K_SURF2);
  strokeR(inset(pr, 0.5f), 9.5f, K_LINE);
  text(ic(0xE8B7), F_ICONL, pr, ph2 ? K_TEXT : K_MUTED, AL_C);
  hit(pr, A_PICK, 0, L"Ordner wählen …");
  y += 36 + 16;
  text(L"Automatisch aktualisieren", F_SMALL, R(ix, y, ix + iw, y + 20), K_MUTED);
  y += 22;
  {
    std::vector<std::wstring> it;
    std::vector<uint32_t> gm;
    const int cur = ddItems(DD_AUTO, it, gm);
    dropdownBtn(DD_AUTO, R(ix, y, ix + 260, y + 36), it[(size_t)cur], 0xE895);
  }
  y += 36 + 18;
  checkbox(0, L"Eingestellte Challenges ausblenden", g_tmp.hideRetired, ix, y);
  y += 28 + 6;
  checkbox(1, L"Kategorie-Sammel-Challenges (Capstones) ausblenden", g_tmp.hideCapstones, ix, y);
  y += 28 + 16;
  RF ib = R(ix, y, ix + iw, y + infoH);
  fillR(ib, 12, K_SURF2);
  float iy = y + 14;
  text(ic(0xEA18), F_ICON, R(ix + 12, iy, ix + 34, iy + 22), K_TEAL, AL_C);
  text(L"Vanguard-Konformität", F_SMALLB, R(ix + 38, iy, ix + iw - 14, iy + 22), K_TEAL);
  iy += 22 + 8;
  for (int k = 0; k < 4; k++) {
    circle(ix + 23, iy + 8.5f, 2, K_SUBTLE);
    text(bullets[k], F_SMALL, R(ix + 32, iy, ix + 32 + bw, iy + bh[k] + 2), K_MUTED, AL_L, true, true);
    iy += bh[k] + 5;
  }
  iy += 6;
  {
    const wchar_t* lt = L"Riot-Richtlinien zu Drittanbieter-Apps öffnen";
    const float lw = textW(lt, F_SMALLB);
    RF lr = R(ix + 32, iy, ix + 32 + lw + 24, iy + 22);
    const bool lh2 = g_hovAct == A_RULES;
    text(lt, F_SMALLB, R(lr.left, lr.top, lr.left + lw + 2, lr.bottom), lh2 ? K_TEXT : K_GOLD);
    text(ic(0xE8A7), F_ICONS, R(lr.left + lw + 6, lr.top, lr.right, lr.bottom), lh2 ? K_TEXT : K_GOLD, AL_C);
    if (lh2) line(lr.left, lr.bottom - 2.5f, lr.left + lw, lr.bottom - 2.5f, K_TEXT, 1.f);
    hit(lr, A_RULES, 0, RULES_URL);
  }
  y += infoH + 14;
  text(LEGAL, F_TINY, R(ix, y, ix + iw, y + lh + 2), K_SUBTLE, AL_L, true, true);
  y += lh + 18;
  button(R(ix + iw - 120, y, ix + iw, y + 38), L"Fertig", true, A_DONE);
  button(R(ix + iw - 250, y, ix + iw - 130, y + 38), L"Abbrechen", false, A_CANCEL);
}

static void paintDropdown() {
  std::vector<std::wstring> items;
  std::vector<uint32_t> gems;
  const int cur = ddItems(g_dd, items, gems);
  const float iw = std::max(g_ddAnchor.right - g_ddAnchor.left, 220.f), ih = 34, h = items.size() * ih + 8;
  float x = g_ddAnchor.left, y = g_ddAnchor.bottom + 6;
  if (y + h > g_h - 8) y = std::max(8.f, g_ddAnchor.top - 6 - h);
  if (x + iw > g_w - 8) x = g_w - 8 - iw;
  hit(R(0, 0, g_w, g_h), A_DD_CLOSE);
  RF p = R(x, y, x + iw, y + h);
  shadow(p, 12);
  fillR(p, 12, K_SURF2);
  strokeR(inset(p, 0.5f), 11.5f, K_LINE);
  hit(p, A_BLOCK);
  for (size_t k = 0; k < items.size(); k++) {
    RF r = R(p.left + 4, p.top + 4 + k * ih, p.right - 4, p.top + 4 + (k + 1) * ih);
    const bool hov = g_hovAct == A_DD_ITEM && g_hovArg == (int64_t)k, sel = (int)k == cur;
    if (hov) fillR(r, 8, K_HOVER);
    float tx = r.left + 12;
    if (gems[k] != NOCOL) {
      diamond(r.left + 18, (r.top + r.bottom) / 2, 8, gems[k], 1, 0);
      tx = r.left + 32;
    }
    text(items[k], sel ? F_BODYB : F_BODY, R(tx, r.top, r.right - 34, r.bottom), sel || hov ? K_TEXT : K_MUTED);
    if (sel) text(ic(0xE73E), F_ICONS, R(r.right - 30, r.top, r.right - 8, r.bottom), K_GOLD, AL_C);
    hit(r, A_DD_ITEM, (int64_t)k);
  }
}

static void paintTip() {
  if (g_tip.empty() || g_mx < 0) return;
  IDWriteTextLayout* l = layoutOf(g_tip, F_SMALL, 300, 400, AL_L, true, false, true);
  if (!l) return;
  DWRITE_TEXT_METRICS m{};
  l->GetMetrics(&m);
  const float w = m.width + 20, h = m.height + 12;
  float x = g_tipX + 12, y = g_tipY + 20;
  if (x + w > g_w - 6) x = g_w - 6 - w;
  if (y + h > g_h - 6) y = g_tipY - 10 - h;
  RF r = R(x, y, x + w, y + h);
  fillR(r, 8, 0x262D38);
  strokeR(inset(r, 0.5f), 7.5f, 0x38404D);
  setColor(K_TEXT);
  g_rt->DrawTextLayout(D2D1::Point2F(x + 10, y + 6), l, g_br, D2D1_DRAW_TEXT_OPTIONS_NONE);
  l->Release();
}

static void paint() {
  g_hits.clear();
  g_fields.clear();
  g_hitClip = R(0, 0, g_w, g_h);
  D2D1_COLOR_F bg = col(K_BG);
  g_rt->Clear(&bg);
  layoutAll();
  clampScroll();

  const RF region = R(SIDE_W, TOP_H, g_w, g_h);
  g_rt->PushAxisAlignedClip(&region, D2D1_ANTIALIAS_MODE_ALIASED);
  g_hitClip = region;
  const float oy = TOP_H - g_scroll;
  if (g_data && L.hasNear) paintNear(oy + L.nearY);
  float toolY = oy + L.toolY;
  const bool stuck = toolY < TOP_H + 9.5f;
  if (stuck) toolY = TOP_H + 10;
  g_hitClip = R(SIDE_W, stuck ? toolY + TOOL_H + 12 : TOP_H, g_w, g_h);
  if (g_data)
    text(std::to_wstring(g_list.size()) + L" von " + std::to_wstring(g_inMode.size()) + L" Challenges", F_SMALL,
         R(L.cx + 2, oy + L.countY, L.cx + L.cw, oy + L.countY + 20), K_SUBTLE);
  paintList(oy + L.listY);
  g_hitClip = region;
  paintToolbar(toolY, stuck);
  g_rt->PopAxisAlignedClip();
  g_hitClip = R(0, 0, g_w, g_h);
  paintScrollbar();
  paintTop(g_scroll > 0.5f && !stuck);
  paintSide();
  if (g_setOpen) paintSettings();
  if (g_dd >= 0) paintDropdown();
  paintTip();
}

// =====================================================================================
// Render targets
// =====================================================================================
static void discardDeviceResources() {
  releaseIcons();
  for (auto& kv : g_brushes)
    if (kv.second) kv.second->Release();
  g_brushes.clear();
  if (g_br) g_br->Release();
  g_br = nullptr;
  if (g_hrt) g_hrt->Release();
  g_hrt = nullptr;
  g_rt = nullptr;
}

static bool ensureHwndTarget() {
  if (g_hrt) return true;
  RECT rc;
  GetClientRect(g_hwnd, &rc);
  D2D1_RENDER_TARGET_PROPERTIES p = D2D1::RenderTargetProperties(g_soft ? D2D1_RENDER_TARGET_TYPE_SOFTWARE : D2D1_RENDER_TARGET_TYPE_DEFAULT);
  p.dpiX = p.dpiY = g_dpi;
  D2D1_HWND_RENDER_TARGET_PROPERTIES hp =
      D2D1::HwndRenderTargetProperties(g_hwnd, D2D1::SizeU((UINT32)std::max<LONG>(1, rc.right), (UINT32)std::max<LONG>(1, rc.bottom)));
  if (FAILED(g_d2d->CreateHwndRenderTarget(&p, &hp, &g_hrt))) return false;
  g_rt = g_hrt;
  D2D1_COLOR_F c = col(K_TEXT);
  g_rt->CreateSolidColorBrush(&c, nullptr, &g_br);
  return g_br != nullptr;
}

static bool updateHover();
static void renderWindow() {
  if (!ensureHwndTarget()) return;
  g_hrt->BeginDraw();
  paint();
  if (g_hrt->EndDraw() == (HRESULT)D2DERR_RECREATE_TARGET) {
    discardDeviceResources();
    invalidate();
    return;
  }
  if (updateHover()) invalidate();  // content moved under a resting mouse pointer
}

// Off-screen target for the test harness (renders exactly the same frame into a PNG).
static bool ensureWicTarget() {
  if (g_rt) return true;
  if (!g_wic && FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, __uuidof(IWICImagingFactory), (void**)&g_wic)))
    return false;
  const UINT pw = (UINT)std::lround(g_w * g_dpi / 96.f), ph = (UINT)std::lround(g_h * g_dpi / 96.f);
  if (FAILED(g_wic->CreateBitmap(pw, ph, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &g_wicBmp))) return false;
  D2D1_RENDER_TARGET_PROPERTIES p = D2D1::RenderTargetProperties(
      D2D1_RENDER_TARGET_TYPE_DEFAULT, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), g_dpi, g_dpi);
  if (FAILED(g_d2d->CreateWicBitmapRenderTarget(g_wicBmp, &p, &g_rt))) return false;
  D2D1_COLOR_F c = col(K_TEXT);
  g_rt->CreateSolidColorBrush(&c, nullptr, &g_br);
  return true;
}
static void renderFrame() {
  if (!ensureWicTarget()) return;
  g_rt->BeginDraw();
  paint();
  g_rt->EndDraw();
}
static bool savePng(const std::wstring& path) {
  if (!g_wicBmp) return false;
  bool ok = false;
  IWICStream* st = nullptr;
  IWICBitmapEncoder* enc = nullptr;
  IWICBitmapFrameEncode* fr = nullptr;
  IPropertyBag2* props = nullptr;
  if (SUCCEEDED(g_wic->CreateStream(&st)) && SUCCEEDED(st->InitializeFromFilename(path.c_str(), GENERIC_WRITE)) &&
      SUCCEEDED(g_wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &enc)) && SUCCEEDED(enc->Initialize(st, WICBitmapEncoderNoCache)) &&
      SUCCEEDED(enc->CreateNewFrame(&fr, &props)) && SUCCEEDED(fr->Initialize(props))) {
    UINT w = 0, h = 0;
    g_wicBmp->GetSize(&w, &h);
    WICPixelFormatGUID fmt = GUID_WICPixelFormat32bppBGRA;
    fr->SetSize(w, h);
    fr->SetPixelFormat(&fmt);
    ok = SUCCEEDED(fr->WriteSource(g_wicBmp, nullptr)) && SUCCEEDED(fr->Commit()) && SUCCEEDED(enc->Commit());
  }
  if (props) props->Release();
  if (fr) fr->Release();
  if (enc) enc->Release();
  if (st) st->Release();
  return ok;
}

// =====================================================================================
// Input
// =====================================================================================
static bool updateHover() {
  uint8_t act = A_NONE;
  int64_t arg = 0, card = 0;
  std::wstring tip;
  if (g_mx >= 0) {
    if (const Hit* h = hitAt(g_mx, g_my)) {
      act = h->act;
      arg = h->arg;
      tip = h->tip;
    }
    if (!g_setOpen && g_dd < 0)
      for (size_t i = g_hits.size(); i-- > 0;)
        if (g_hits[i].act == A_CARD && inR(g_hits[i].r, g_mx, g_my)) {
          card = g_hits[i].arg;
          break;
        }
  }
  if (tip != g_tip) {
    g_tipX = g_mx;
    g_tipY = g_my;
  }
  const bool changed = act != g_hovAct || arg != g_hovArg || card != g_hovCard || tip != g_tip;
  g_hovAct = act;
  g_hovArg = arg;
  g_hovCard = card;
  g_tip.swap(tip);
  return changed;
}

static std::wstring& fieldRef(int fo) {
  if (fo == FO_CHAMP) return g_champQ[g_focusArg];
  if (fo == FO_DIR) return g_tmp.leagueDir;
  return g_q;
}
static size_t fieldMax(int fo) { return fo == FO_DIR ? 500 : fo == FO_CHAMP ? 40 : 100; }
static void afterEdit(int fo) {
  if (fo != FO_SEARCH) return;
  rebuild();
  layoutAll();
  if (g_scroll > L.toolY) g_scroll = L.toolY;  // keep the start of the results in view
}
static int caretFromX(const std::wstring& s, float dx) {
  if (s.empty()) return 0;
  IDWriteTextLayout* l = layoutOf(s, F_BODY, 10000, 40, AL_L, false, false, false);
  if (!l) return (int)s.size();
  BOOL trailing = FALSE, inside = FALSE;
  DWRITE_HIT_TEST_METRICS m{};
  l->HitTestPoint(dx, 10, &trailing, &inside, &m);
  l->Release();
  return (int)std::min<size_t>(s.size(), m.textPosition + (trailing ? m.length : 0));
}
static void focusField(int fo, int64_t arg, const Hit* h, float x) {
  g_focus = fo;
  g_focusArg = arg;
  const std::wstring& s = fieldRef(fo);
  int pos = (int)s.size();
  if (h)
    for (const auto& f : g_fields)
      if (f.act == h->act && f.arg == arg) pos = caretFromX(s, x - f.textX);
  caretRef(fo) = pos;
}

static void openSettings() {
  g_tmp = g_set;
  g_setOpen = true;
  g_dd = -1;
  g_focus = FO_NONE;
  g_dirCaret = (int)g_tmp.leagueDir.size();
}
static void closeSettings(bool apply) {
  g_setOpen = false;
  g_dd = -1;
  if (g_focus == FO_DIR) g_focus = FO_NONE;
  if (!apply) return;
  std::wstring d = g_tmp.leagueDir;
  while (!d.empty() && iswspace(d.back())) d.pop_back();
  while (!d.empty() && iswspace(d.front())) d.erase(d.begin());
  g_set.leagueDir = d.substr(0, 500);
  g_set.autoRefreshMin = g_tmp.autoRefreshMin;
  g_set.hideRetired = g_tmp.hideRetired;
  g_set.hideCapstones = g_tmp.hideCapstones;
  saveSettings(g_set);
  setupAuto();
  rebuild();
  refresh();
}

static void pickFolder() {
  IFileOpenDialog* d = nullptr;
  if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, __uuidof(IFileOpenDialog), (void**)&d))) return;
  DWORD o = 0;
  d->GetOptions(&o);
  d->SetOptions(o | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
  d->SetTitle(L"League-of-Legends-Ordner wählen");
  if (SUCCEEDED(d->Show(g_hwnd))) {
    IShellItem* it = nullptr;
    if (SUCCEEDED(d->GetResult(&it))) {
      PWSTR p = nullptr;
      if (SUCCEEDED(it->GetDisplayName(SIGDN_FILESYSPATH, &p)) && p) {
        g_tmp.leagueDir = p;
        g_dirCaret = (int)g_tmp.leagueDir.size();
        CoTaskMemFree(p);
      }
      it->Release();
    }
  }
  d->Release();
  scheduleTrim();
}

static void openRules() {
  typedef HINSTANCE(WINAPI * ShellExecFn)(HWND, LPCWSTR, LPCWSTR, LPCWSTR, LPCWSTR, INT);
  HMODULE sh = LoadLibraryW(L"shell32.dll");
  if (!sh) return;
  if (auto fn = (ShellExecFn)(void*)GetProcAddress(sh, "ShellExecuteW")) fn(g_hwnd, L"open", RULES_URL, nullptr, nullptr, SW_SHOWNORMAL);
}

static void toggleFav(int64_t id) {
  auto it = std::find(g_set.favorites.begin(), g_set.favorites.end(), id);
  if (it != g_set.favorites.end()) g_set.favorites.erase(it);
  else if (g_set.favorites.size() < 2000) g_set.favorites.push_back(id);
  saveSettings(g_set);
  rebuild();
}

static void jumpTo(int64_t id) {
  auto find = [&]() -> int {
    for (size_t k = 0; k < g_list.size(); k++)
      if (g_data->ch[(size_t)g_list[k]].id == id) return (int)k;
    return -1;
  };
  int k = find();
  if (k < 0) {
    g_filter = FI_ALL;
    g_q.clear();
    g_qCaret = 0;
    rebuild();
    k = find();
  }
  if (k < 0) return;
  layoutAll();
  const float areaTop = TOP_H + 10 + TOOL_H + 12;  // below the sticky toolbar
  const float centre = (areaTop + g_h) / 2;
  g_scroll = TOP_H + L.listY + L.off[(size_t)k] + std::min(L.hgt[(size_t)k], CARD_H) / 2 - centre;
  clampScroll();
  g_flash = id;
}

static void ddSelect(int id, int k) {
  switch (id) {
    case DD_CAT: g_cat = k == 0 ? -1 : g_cats[(size_t)(k - 1)]; break;
    case DD_CAP:
      g_set.maxLevel = k == 0 ? -1 : k;
      saveSettings(g_set);
      break;
    case DD_SORT: g_sort = k; break;
    case DD_AUTO: g_tmp.autoRefreshMin = AUTO_VALUE[k]; return;
  }
  rebuild();
}

static void onClick(float x, float y) {
  g_flash = 0;
  const Hit* h = hitAt(x, y);
  const uint8_t act = h ? h->act : (uint8_t)A_NONE;
  const int64_t arg = h ? h->arg : 0;
  int keepFocus = act == A_DD_CLOSE || act == A_BLOCK ? g_focus : FO_NONE;
  switch (act) {
    case A_DD_CLOSE: g_dd = -1; break;
    case A_DD_ITEM: {
      const int dd = g_dd;
      g_dd = -1;
      ddSelect(dd, (int)arg);
      break;
    }
    case A_DROPDOWN:
      g_dd = g_dd == (int)arg ? -1 : (int)arg;
      if (h) g_ddAnchor = h->r;
      break;
    case A_MODE:
      g_mode = (int)arg;
      g_scroll = 0;
      rebuild();
      break;
    case A_FILTER:
      g_filter = (int)arg;
      rebuild();
      break;
    case A_SEARCH: focusField(FO_SEARCH, 0, h, x); keepFocus = FO_SEARCH; break;
    case A_CLEAR_SEARCH:
      g_q.clear();
      g_qCaret = 0;
      afterEdit(FO_SEARCH);
      g_focus = FO_SEARCH;
      keepFocus = FO_SEARCH;
      break;
    case A_REFRESH: refresh(); break;
    case A_SETTINGS: openSettings(); break;
    case A_NEAR: jumpTo(arg); break;
    case A_STAR: toggleFav(arg); break;
    case A_CHAMP_TOGGLE: {
      auto it = std::find(g_open.begin(), g_open.end(), arg);
      if (it != g_open.end()) g_open.erase(it);
      else g_open.push_back(arg);
      if (g_open.empty()) {
        releaseIcons();  // icons are only kept in memory while a champion list is open
        scheduleTrim();
      }
      break;
    }
    case A_CHAMP_SEARCH: focusField(FO_CHAMP, arg, h, x); keepFocus = FO_CHAMP; break;
    case A_CHAMP_CLEAR:
      g_champQ.erase(arg);
      g_focus = FO_CHAMP;
      g_focusArg = arg;
      g_cqCaret = 0;
      keepFocus = FO_CHAMP;
      break;
    case A_THUMB: {
      const float vh = viewH(), trackY = TOP_H + 6, trackH = vh - 12;
      const float thumbH = std::max(40.f, trackH * vh / L.contentH);
      const float thumbY = trackY + (trackH - thumbH) * (g_scroll / std::max(1.f, L.contentH - vh));
      g_drag = true;
      g_dragOff = y - thumbY;
      if (!g_test) SetCapture(g_hwnd);
      keepFocus = g_focus;
      break;
    }
    case A_TRACK: {
      const float vh = viewH(), trackY = TOP_H + 6, trackH = vh - 12;
      const float thumbH = std::max(40.f, trackH * vh / L.contentH);
      const float thumbY = trackY + (trackH - thumbH) * (g_scroll / std::max(1.f, L.contentH - vh));
      g_scroll += (y < thumbY ? -1.f : 1.f) * vh * 0.9f;
      clampScroll();
      keepFocus = g_focus;
      break;
    }
    case A_DIR: focusField(FO_DIR, 0, h, x); keepFocus = FO_DIR; break;
    case A_PICK: pickFolder(); break;
    case A_CHECK:
      if (arg == 0) g_tmp.hideRetired = !g_tmp.hideRetired;
      else g_tmp.hideCapstones = !g_tmp.hideCapstones;
      break;
    case A_RULES: openRules(); break;
    case A_DONE: closeSettings(true); break;
    case A_CANCEL: closeSettings(false); break;
    default: break;
  }
  if (keepFocus == FO_NONE || (act != A_SEARCH && act != A_CHAMP_SEARCH && act != A_DIR && act != A_CLEAR_SEARCH &&
                               act != A_CHAMP_CLEAR && act != A_THUMB && act != A_TRACK && act != A_DD_CLOSE && act != A_BLOCK))
    g_focus = keepFocus;
  invalidate();
}

static void onWheel(int delta) {
  if (g_setOpen || g_dd >= 0) return;
  UINT lines = 3;
  SystemParametersInfoW(SPI_GETWHEELSCROLLLINES, 0, &lines, 0);
  const float step = lines == WHEEL_PAGESCROLL ? viewH() * 0.9f : (float)lines * 40.f;
  g_scroll -= (float)delta / WHEEL_DELTA * step;
  clampScroll();
  g_flash = 0;
  invalidate();
}

static std::wstring clipboardText() {
  std::wstring out;
  if (!OpenClipboard(g_hwnd)) return out;
  if (HANDLE h = GetClipboardData(CF_UNICODETEXT)) {
    if (const wchar_t* p = (const wchar_t*)GlobalLock(h)) {
      out = p;
      GlobalUnlock(h);
    }
  }
  CloseClipboard();
  for (auto& ch : out)
    if (ch < 32) ch = L' ';
  return out;
}

static void onChar(wchar_t ch) {
  if (ch < 32 || ch == 127) return;
  if (g_focus == FO_NONE) {
    if (g_setOpen || g_dd >= 0) return;
    if (ch == L' ') return;
    g_focus = FO_SEARCH;  // type anywhere to search
    g_qCaret = (int)g_q.size();
  }
  std::wstring& s = fieldRef(g_focus);
  int& c = caretRef(g_focus);
  c = std::clamp(c, 0, (int)s.size());
  if (s.size() >= fieldMax(g_focus)) return;
  s.insert((size_t)c, 1, ch);
  c++;
  afterEdit(g_focus);
  invalidate();
}

static void onKey(WPARAM vk) {
  const bool ctrl = GetKeyState(VK_CONTROL) < 0;
  if (vk == VK_ESCAPE) {
    if (g_dd >= 0) g_dd = -1;
    else if (g_setOpen) closeSettings(false);
    else if (g_focus != FO_NONE && !fieldRef(g_focus).empty()) {
      fieldRef(g_focus).clear();
      caretRef(g_focus) = 0;
      afterEdit(g_focus);
    } else if (g_focus == FO_NONE && !g_q.empty()) {
      g_q.clear();
      g_qCaret = 0;
      afterEdit(FO_SEARCH);
    } else g_focus = FO_NONE;
    invalidate();
    return;
  }
  if (vk == VK_F5 || (ctrl && vk == 'R')) {
    if (!g_setOpen) refresh();
    return;
  }
  if (ctrl && vk == 'F' && !g_setOpen) {
    g_dd = -1;
    g_focus = FO_SEARCH;
    g_qCaret = (int)g_q.size();
    invalidate();
    return;
  }
  if (vk == VK_RETURN && g_setOpen && g_dd < 0) {
    closeSettings(true);
    invalidate();
    return;
  }
  if (g_focus != FO_NONE) {
    std::wstring& s = fieldRef(g_focus);
    int& c = caretRef(g_focus);
    c = std::clamp(c, 0, (int)s.size());
    bool changed = false;
    auto wordLeft = [&](int p) {
      while (p > 0 && iswspace(s[(size_t)p - 1])) p--;
      while (p > 0 && !iswspace(s[(size_t)p - 1])) p--;
      return p;
    };
    switch (vk) {
      case VK_LEFT: c = ctrl ? wordLeft(c) : std::max(0, c - 1); break;
      case VK_RIGHT: c = std::min((int)s.size(), c + 1); break;
      case VK_HOME: c = 0; break;
      case VK_END: c = (int)s.size(); break;
      case VK_BACK:
        if (c > 0) {
          const int from = ctrl ? wordLeft(c) : c - 1;
          s.erase((size_t)from, (size_t)(c - from));
          c = from;
          changed = true;
        }
        break;
      case VK_DELETE:
        if (c < (int)s.size()) {
          s.erase((size_t)c, 1);
          changed = true;
        }
        break;
      case 'V':
        if (ctrl) {
          std::wstring t = clipboardText();
          t = t.substr(0, fieldMax(g_focus) - std::min(fieldMax(g_focus), s.size()));
          s.insert((size_t)c, t);
          c += (int)t.size();
          changed = !t.empty();
        }
        break;
      case VK_RETURN:
      case VK_TAB: g_focus = FO_NONE; break;
      default: break;
    }
    if (changed) afterEdit(g_focus);
    invalidate();
    return;
  }
  if (g_setOpen || g_dd >= 0) return;
  const float page = viewH() * 0.85f;
  switch (vk) {
    case VK_DOWN: g_scroll += 48; break;
    case VK_UP: g_scroll -= 48; break;
    case VK_NEXT: case VK_SPACE: g_scroll += page; break;
    case VK_PRIOR: g_scroll -= page; break;
    case VK_HOME: g_scroll = 0; break;
    case VK_END: g_scroll = 1e9f; break;
    default: return;
  }
  clampScroll();
  invalidate();
}

// =====================================================================================
// Messages from worker threads
// =====================================================================================
static void onLoaded(Snapshot* raw) {
  std::unique_ptr<Snapshot> s(raw);
  g_loading = false;
  g_status = s->status;
  g_inGame = s->status == ST_INGAME;
  if (s->champsFetched) setChamps(std::move(s->champs));
  if (s->status == ST_OK) {
    SYSTEMTIME t;
    GetLocalTime(&t);
    wchar_t b[16];
    swprintf(b, 16, L"%02u:%02u", (unsigned)t.wHour, (unsigned)t.wMinute);
    g_stamp = b;
    s->champs.clear();
    s->champs.shrink_to_fit();
    g_data = std::move(s);
    g_data->ch.shrink_to_fit();
    computeNameRanks();
    for (auto it = g_icons.begin(); it != g_icons.end();)  // retry icons that failed while the client was offline
      if (it->second.st == 3) it = g_icons.erase(it);
      else ++it;
  }
  rebuild();
  invalidate();
  scheduleTrim();
  if (g_refreshAgain) {
    g_refreshAgain = false;
    refresh();
  }
}

static void onIcon(IconPix* raw) {
  std::unique_ptr<IconPix> ip(raw);
  auto it = g_icons.find(ip->key);
  if (it == g_icons.end() || !g_rt) return;
  if (ip->px != iconPx()) {  // DPI changed meanwhile – request again
    g_icons.erase(it);
    invalidate();
    return;
  }
  if (ip->pix.empty()) {
    it->second.st = 3;
    return;
  }
  ID2D1Bitmap* b = nullptr;
  D2D1_BITMAP_PROPERTIES bp = D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), g_dpi, g_dpi);
  g_rt->CreateBitmap(D2D1::SizeU((UINT32)ip->px, (UINT32)ip->px), ip->pix.data(), (UINT32)ip->px * 4, &bp, &b);
  it->second.bmp = b;
  it->second.st = b ? 2 : 3;
  invalidate();
}

// =====================================================================================
// Test harness (CHALLENGEWERK_SNAPSHOT): runs scripted steps, renders off-screen, writes PNGs.
// =====================================================================================
static std::vector<std::wstring> g_steps;
static size_t g_stepIdx = 0;
static ULONGLONG g_waitUntil = 0;

static std::vector<std::wstring> splitWs(const std::wstring& s) {
  std::vector<std::wstring> out;
  size_t i = 0;
  while (i < s.size()) {
    while (i < s.size() && iswspace(s[i])) i++;
    size_t j = i;
    while (j < s.size() && !iswspace(s[j])) j++;
    if (j > i) out.push_back(s.substr(i, j - i));
    i = j;
  }
  return out;
}
static const Hit* findHit(const std::wstring& name, const std::wstring& argStr) {
  const std::string n = u16to8(name);
  int act = -1;
  for (int a = 0; a < A_COUNT; a++)
    if (n == ACT_NAME[a]) act = a;
  if (act < 0) return nullptr;
  int nth = -1;
  long long arg = 0;
  bool anyArg = argStr.empty();
  if (!anyArg && argStr[0] == L'#') nth = _wtoi(argStr.c_str() + 1);
  else if (!anyArg) arg = _wtoi64(argStr.c_str());
  int seen = 0;
  for (const auto& h : g_hits) {
    if (h.act != act) continue;
    if (nth >= 0) {
      if (seen++ == nth) return &h;
    } else if (anyArg || h.arg == arg) {
      return &h;
    }
  }
  return nullptr;
}
static void dumpState() {
  char b[512];
  snprintf(b, sizeof b, "STATE> status=%d loading=%d data=%d inMode=%d list=%d near=%d mode=%d filter=%d cat=%d sort=%d cap=%d scroll=%.0f contentH=%.0f focus=%d q=%s",
           g_status, (int)g_loading, g_data ? (int)g_data->ch.size() : -1, (int)g_inMode.size(), (int)g_list.size(),
           (int)g_near.size(), g_mode, g_filter, g_cat, g_sort, g_set.maxLevel, g_scroll, L.contentH, g_focus, u16to8(g_q).c_str());
  logLine(b);
  std::string m = "MODES>";
  for (int k = 0; k < M_COUNT; k++) m += " " + std::to_string(g_modeOpen[k]) + "/" + std::to_string(g_modeTotal[k]);
  logLine(m);
  if (!g_data) return;
  std::string nr = "NEAR>";
  for (int i : g_near) nr += " [" + u16to8(g_data->ch[(size_t)i].name) + " " + std::to_string((int)std::lround(g_v[(size_t)i].pct * 100)) + "%]";
  logLine(nr);
  for (size_t k = 0; k < g_list.size() && k < 6; k++) {
    const int i = g_list[k];
    const auto& c = g_data->ch[(size_t)i];
    snprintf(b, sizeof b, "LIST> %s | lvl=%s next=%s pct=%.2f rem=%.1f capped=%d modes=%d", u16to8(c.name).c_str(), LEVEL_KEY[c.cur],
             c.next < L_COUNT ? LEVEL_KEY[c.next] : "-", g_v[(size_t)i].pct, g_v[(size_t)i].remaining, (int)g_v[(size_t)i].capped, c.modes);
    logLine(b);
  }
}

static void testTick() {
  if (GetTickCount64() < g_waitUntil) return;
  while (g_stepIdx < g_steps.size()) {
    const std::vector<std::wstring> t = splitWs(g_steps[g_stepIdx]);
    const std::wstring cmd = t.empty() ? L"" : t[0];
    if (cmd == L"wait") {
      g_waitUntil = GetTickCount64() + (t.size() > 1 ? (ULONGLONG)_wtoi(t[1].c_str()) : 500);
      g_stepIdx++;
      return;
    }
    if (cmd == L"load") {
      if (g_loading || g_status == ST_IDLE) return;
      g_stepIdx++;
      continue;
    }
    if (cmd == L"icons") {
      renderFrame();
      if (iconsPending()) return;
      g_stepIdx++;
      continue;
    }
    renderFrame();
    updateHover();
    if (cmd == L"click" || cmd == L"hover") {
      const Hit* h = findHit(t.size() > 1 ? t[1] : L"", t.size() > 2 ? t[2] : L"");
      if (!h) logLine("STEP-ERR> no hit for: " + u16to8(g_steps[g_stepIdx]));
      else {
        const float x = (h->r.left + h->r.right) / 2, y = (h->r.top + h->r.bottom) / 2;
        g_mx = x;
        g_my = y;
        if (cmd == L"click") onClick(x, y);
      }
    } else if (cmd == L"clickxy" && t.size() > 2) {
      g_mx = (float)_wtof(t[1].c_str());
      g_my = (float)_wtof(t[2].c_str());
      onClick(g_mx, g_my);
    } else if (cmd == L"type" && t.size() > 1) {
      const std::wstring& line0 = g_steps[g_stepIdx];
      for (wchar_t ch : line0.substr(line0.find(L"type") + 5)) onChar(ch);
    } else if (cmd == L"key" && t.size() > 1) {
      static const struct { const wchar_t* n; WPARAM vk; } keys[] = {{L"ESC", VK_ESCAPE}, {L"F5", VK_F5}, {L"ENTER", VK_RETURN},
                                                                      {L"BACK", VK_BACK}, {L"DOWN", VK_DOWN}, {L"PGDN", VK_NEXT},
                                                                      {L"HOME", VK_HOME}, {L"END", VK_END}, {L"LEFT", VK_LEFT}};
      for (const auto& k : keys)
        if (t[1] == k.n) onKey(k.vk);
    } else if (cmd == L"wheel" && t.size() > 1) {
      onWheel(_wtoi(t[1].c_str()) * WHEEL_DELTA);
    } else if (cmd == L"scroll" && t.size() > 1) {
      g_scroll = (float)_wtof(t[1].c_str());
      clampScroll();
    } else if (cmd == L"dump") {
      dumpState();
    } else if (cmd == L"hits") {
      for (const auto& h : g_hits) {
        char b[256];
        snprintf(b, sizeof b, "HIT> %s %lld [%.0f,%.0f,%.0f,%.0f]", ACT_NAME[h.act], (long long)h.arg, h.r.left, h.r.top, h.r.right, h.r.bottom);
        logLine(b);
      }
    } else if (cmd == L"dumpall" && g_data) {  // every challenge, for comparisons with other implementations
      for (const auto& c : g_data->ch) {
        char b[256];
        snprintf(b, sizeof b, "CH> %lld cur=%s next=%s maxed=%d ladder=%d rev=%d tier=%d pct=%.4f rem=%.2f modes=%d retired=%d cap=%d list=%d done=%d avail=%d",
                 (long long)c.id, LEVEL_KEY[c.cur], c.next < L_COUNT ? LEVEL_KEY[c.next] : "-", (int)c.maxed, (int)c.ladder, (int)c.reverse,
                 (int)c.tierNames, c.pct, c.remaining, c.modes, (int)c.retired, (int)c.capstone, (int)c.champList, (int)c.completed.size(),
                 (int)c.available.size());
        logLine(b);
      }
    } else if (cmd == L"shot" && t.size() > 1) {
      renderFrame();
      logLine(savePng(t[1]) ? "SHOT> " + u16to8(t[1]) : "SHOT-ERR> " + u16to8(t[1]));
    } else if (cmd == L"bench") {
      const int n = t.size() > 1 ? _wtoi(t[1].c_str()) : 50;
      LARGE_INTEGER f, a, b;
      QueryPerformanceFrequency(&f);
      QueryPerformanceCounter(&a);
      for (int k = 0; k < n; k++) renderFrame();
      QueryPerformanceCounter(&b);
      char buf[96];
      snprintf(buf, sizeof buf, "BENCH> %.2f ms per frame (%d frames)", (double)(b.QuadPart - a.QuadPart) * 1000.0 / f.QuadPart / n, n);
      logLine(buf);
    } else if (!cmd.empty()) {
      logLine("STEP-ERR> unknown: " + u16to8(g_steps[g_stepIdx]));
    }
    g_stepIdx++;
  }
  renderFrame();
  logLine(savePng(g_snapPath) ? "SNAPSHOT> " + u16to8(g_snapPath) : "SNAPSHOT-ERR> " + u16to8(g_snapPath));
  PostQuitMessage(0);
}

// =====================================================================================
// Window
// =====================================================================================
static void applyDarkFrame(HWND h) {
  BOOL dark = TRUE;
  DwmSetWindowAttribute(h, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof dark);
  COLORREF cap = RGB((K_BG >> 16) & 0xFF, (K_BG >> 8) & 0xFF, K_BG & 0xFF);
  COLORREF txt = RGB((K_TEXT >> 16) & 0xFF, (K_TEXT >> 8) & 0xFF, K_TEXT & 0xFF);
  COLORREF brd = RGB((K_LINE >> 16) & 0xFF, (K_LINE >> 8) & 0xFF, K_LINE & 0xFF);
  DwmSetWindowAttribute(h, 35 /*DWMWA_CAPTION_COLOR*/, &cap, sizeof cap);
  DwmSetWindowAttribute(h, 36 /*DWMWA_TEXT_COLOR*/, &txt, sizeof txt);
  DwmSetWindowAttribute(h, 34 /*DWMWA_BORDER_COLOR*/, &brd, sizeof brd);
}

static void saveWindowPlacement() {
  WINDOWPLACEMENT wp{};
  wp.length = sizeof wp;
  if (!GetWindowPlacement(g_hwnd, &wp)) return;
  const RECT& r = wp.rcNormalPosition;
  g_set.hasWin = true;
  g_set.winX = r.left;
  g_set.winY = r.top;
  g_set.winW = r.right - r.left;
  g_set.winH = r.bottom - r.top;
  g_set.winMax = wp.showCmd == SW_SHOWMAXIMIZED;
  saveSettings(g_set);
}

static LRESULT CALLBACK wndProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
  switch (m) {
    case WM_PAINT: {
      PAINTSTRUCT ps;
      BeginPaint(h, &ps);
      if (!g_test) renderWindow();
      EndPaint(h, &ps);
      return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_SIZE:
      if (wp == SIZE_MINIMIZED) {
        scheduleTrim(300);
        return 0;
      }
      if (!g_test) {
        g_w = LOWORD(lp) * 96.f / g_dpi;
        g_h = HIWORD(lp) * 96.f / g_dpi;
        if (g_hrt) {
          D2D1_SIZE_U s = D2D1::SizeU(std::max(1u, (UINT32)LOWORD(lp)), std::max(1u, (UINT32)HIWORD(lp)));
          g_hrt->Resize(&s);
        }
        invalidate();
      }
      return 0;
    case WM_GETMINMAXINFO: {
      MINMAXINFO* mm = (MINMAXINFO*)lp;
      const UINT dpi = GetDpiForWindow(h) ? GetDpiForWindow(h) : 96;
      RECT r{0, 0, MulDiv(900, (int)dpi, 96), MulDiv(560, (int)dpi, 96)};
      AdjustWindowRectExForDpi(&r, WS_OVERLAPPEDWINDOW, FALSE, 0, dpi);
      mm->ptMinTrackSize.x = r.right - r.left;
      mm->ptMinTrackSize.y = r.bottom - r.top;
      return 0;
    }
    case WM_DPICHANGED: {
      g_dpi = (float)HIWORD(wp);
      const RECT* r = (const RECT*)lp;
      releaseIcons();
      if (g_hrt) g_hrt->SetDpi(g_dpi, g_dpi);
      SetWindowPos(h, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
      invalidate();
      return 0;
    }
    case WM_MOUSEMOVE: {
      const float x = GET_X_LPARAM(lp) * 96.f / g_dpi, y = GET_Y_LPARAM(lp) * 96.f / g_dpi;
      g_mx = x;
      g_my = y;
      if (!g_tracking) {
        TRACKMOUSEEVENT t{sizeof t, TME_LEAVE, h, 0};
        g_tracking = TrackMouseEvent(&t) != 0;
      }
      if (g_drag) {
        const float vh = viewH(), trackY = TOP_H + 6, trackH = vh - 12;
        const float thumbH = std::max(40.f, trackH * vh / L.contentH);
        const float maxS = std::max(1.f, L.contentH - vh);
        g_scroll = (y - g_dragOff - trackY) / std::max(1.f, trackH - thumbH) * maxS;
        clampScroll();
        invalidate();
        return 0;
      }
      if (updateHover()) invalidate();
      return 0;
    }
    case WM_MOUSELEAVE:
      g_tracking = false;
      g_mx = g_my = -1;
      if (updateHover()) invalidate();
      return 0;
    case WM_LBUTTONDOWN:
      SetFocus(h);
      onClick(GET_X_LPARAM(lp) * 96.f / g_dpi, GET_Y_LPARAM(lp) * 96.f / g_dpi);
      return 0;
    case WM_LBUTTONUP:
      if (g_drag) {
        g_drag = false;
        ReleaseCapture();
        invalidate();
      }
      return 0;
    case WM_CAPTURECHANGED:
      if (g_drag) {
        g_drag = false;
        invalidate();
      }
      return 0;
    case WM_MOUSEWHEEL: onWheel(GET_WHEEL_DELTA_WPARAM(wp)); return 0;
    case WM_SETCURSOR:
      if (LOWORD(lp) == HTCLIENT) {
        LPCWSTR c = IDC_HAND;
        switch (g_hovAct) {
          case A_SEARCH: case A_CHAMP_SEARCH: case A_DIR: c = IDC_IBEAM; break;
          case A_NONE: case A_BLOCK: case A_CARD: case A_TIP: case A_DD_CLOSE: case A_THUMB: case A_TRACK: c = IDC_ARROW; break;
          default: break;
        }
        SetCursor(LoadCursorW(nullptr, c));
        return TRUE;
      }
      break;
    case WM_KEYDOWN: onKey(wp); return 0;
    case WM_CHAR: onChar((wchar_t)wp); return 0;
    case WM_TIMER:
      if (wp == TIMER_AUTO) refresh();
      else if (wp == TIMER_TRIM) {
        KillTimer(h, TIMER_TRIM);
        if (GetForegroundWindow() != h && !g_drag && !g_loading) discardDeviceResources();
        trimMemory();
      } else if (wp == TIMER_TEST) testTick();
      return 0;
    case WM_ACTIVATEAPP:
      if (!wp) scheduleTrim(2000);
      return 0;
    case WM_APP_LOADED: onLoaded((Snapshot*)lp); return 0;
    case WM_APP_ICON: onIcon((IconPix*)lp); return 0;
    case WM_APP_START: refresh(); return 0;
    case WM_CLOSE:
      if (!g_test) saveWindowPlacement();
      DestroyWindow(h);
      return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
  }
  return DefWindowProcW(h, m, wp, lp);
}

static bool fontExists(IDWriteFontCollection* c, const wchar_t* n) {
  UINT32 i = 0;
  BOOL e = FALSE;
  return c && SUCCEEDED(c->FindFamilyName(n, &i, &e)) && e;
}
static bool createFonts() {
  IDWriteFontCollection* sys = nullptr;
  g_dw->GetSystemFontCollection(&sys, FALSE);
  const bool var = fontExists(sys, L"Segoe UI Variable Text");
  const wchar_t* T = var ? L"Segoe UI Variable Text" : L"Segoe UI";
  const wchar_t* D = var ? L"Segoe UI Variable Display" : L"Segoe UI";
  const wchar_t* I = fontExists(sys, L"Segoe Fluent Icons") ? L"Segoe Fluent Icons" : L"Segoe MDL2 Assets";
  if (sys) sys->Release();
  const DWRITE_FONT_WEIGHT N = DWRITE_FONT_WEIGHT_NORMAL, S = DWRITE_FONT_WEIGHT_SEMI_BOLD;
  const struct { const wchar_t* fam; DWRITE_FONT_WEIGHT w; float size; } defs[F_COUNT] = {
      {D, S, 22}, {D, S, 18}, {D, S, 16}, {T, S, 14.5f}, {T, N, 13.5f}, {T, S, 13.5f}, {T, N, 12.5f}, {T, S, 12.5f},
      {T, N, 11.5f}, {T, S, 11}, {T, N, 10.5f}, {T, S, 11}, {I, N, 14}, {I, N, 16}, {I, N, 10}};
  for (int i = 0; i < F_COUNT; i++) {
    if (FAILED(g_dw->CreateTextFormat(defs[i].fam, nullptr, defs[i].w, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                                      defs[i].size, L"de-DE", &g_fmt[i])))
      return false;
    g_dw->CreateEllipsisTrimmingSign(g_fmt[i], &g_ell[i]);
  }
  return true;
}

static std::wstring exeDir() {
  wchar_t b[MAX_PATH * 2];
  DWORD n = GetModuleFileNameW(nullptr, b, MAX_PATH * 2);
  std::wstring p(b, n);
  size_t cut = p.find_last_of(L"\\/");
  return cut == std::wstring::npos ? L"." : p.substr(0, cut);
}
static bool fileExists(const std::wstring& p) { return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES; }

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int show) {
  g_inst = inst;
  g_snapPath = envVar(L"CHALLENGEWERK_SNAPSHOT");
  g_test = !g_snapPath.empty();
  const std::wstring render = envVar(L"CHALLENGEWERK_RENDER");
  g_soft = render != L"hw";
  std::wstring demo = envVar(L"CHALLENGEWERK_DEMO");
  if (!demo.empty()) {
    g_demo = true;
    if (demo != L"1" && fileExists(demo)) g_demoPath = demo;
    else
      for (const std::wstring& c : {exeDir() + L"\\sample.json", exeDir() + L"\\..\\test\\sample.json", std::wstring(L"test\\sample.json")})
        if (g_demoPath.empty() && fileExists(c)) g_demoPath = c;
  }

  HANDLE single = nullptr;
  if (!g_test && envVar(L"CHALLENGEWERK_DATA").empty()) {
    single = CreateMutexW(nullptr, TRUE, L"Local\\Challengewerk.SingleInstance");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
      if (HWND other = FindWindowW(L"ChallengewerkWnd", nullptr)) {
        if (IsIconic(other)) ShowWindow(other, SW_RESTORE);
        SetForegroundWindow(other);
      }
      return 0;
    }
  }

  InitializeCriticalSection(&g_iconCs);
  CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
  loadSettings(g_set);
  if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory), nullptr, (void**)&g_d2d)) ||
      FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), (IUnknown**)&g_dw)) || !createFonts()) {
    MessageBoxW(nullptr, L"Direct2D/DirectWrite konnte nicht gestartet werden.", L"Challengewerk", MB_ICONERROR);
    return 1;
  }
  D2D1_STROKE_STYLE_PROPERTIES sp = D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND);
  g_d2d->CreateStrokeStyle(&sp, nullptr, 0, &g_round);
  if (!g_demo) {
    std::vector<Champion> cached;
    if (loadChampionCache(cached)) setChamps(std::move(cached));
  }

  WNDCLASSEXW wc{sizeof wc};
  wc.lpfnWndProc = wndProc;
  wc.hInstance = inst;
  wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1));
  wc.hIconSm = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0);
  wc.hbrBackground = CreateSolidBrush(RGB((K_BG >> 16) & 0xFF, (K_BG >> 8) & 0xFF, K_BG & 0xFF));
  wc.lpszClassName = L"ChallengewerkWnd";
  RegisterClassExW(&wc);

  if (g_test) {
    const std::wstring size = envVar(L"CHALLENGEWERK_SIZE"), dpi = envVar(L"CHALLENGEWERK_DPI");
    if (!size.empty()) swscanf(size.c_str(), L"%fx%f", &g_w, &g_h);
    if (!dpi.empty()) g_dpi = (float)_wtof(dpi.c_str());
    g_hwnd = CreateWindowExW(0, wc.lpszClassName, L"Challengewerk", WS_OVERLAPPEDWINDOW, 0, 0, 400, 300, nullptr, nullptr, inst, nullptr);
    const std::wstring steps = envVar(L"CHALLENGEWERK_STEPS");
    for (size_t s = 0; s <= steps.size();) {
      size_t e = steps.find(L";;", s);
      if (e == std::wstring::npos) e = steps.size();
      std::wstring one = steps.substr(s, e - s);
      while (!one.empty() && iswspace(one.back())) one.pop_back();
      while (!one.empty() && iswspace(one.front())) one.erase(one.begin());
      if (!one.empty()) g_steps.push_back(one);
      s = e + 2;
    }
    SetTimer(g_hwnd, TIMER_TEST, 20, nullptr);
  } else {
    const UINT sdpi = GetDpiForSystem();
    RECT work{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    int w = MulDiv(1280, (int)sdpi, 96), hgt = MulDiv(820, (int)sdpi, 96);
    w = std::min<int>(w, work.right - work.left);
    hgt = std::min<int>(hgt, work.bottom - work.top);
    int x = work.left + (work.right - work.left - w) / 2, y = work.top + (work.bottom - work.top - hgt) / 2;
    g_hwnd = CreateWindowExW(0, wc.lpszClassName, L"Challengewerk", WS_OVERLAPPEDWINDOW, x, y, w, hgt, nullptr, nullptr, inst, nullptr);
    if (!g_hwnd) return 1;
    g_dpi = (float)GetDpiForWindow(g_hwnd);
    applyDarkFrame(g_hwnd);
    int cmd = show;
    if (g_set.hasWin) {
      RECT r{g_set.winX, g_set.winY, g_set.winX + g_set.winW, g_set.winY + g_set.winH};
      if (MonitorFromRect(&r, MONITOR_DEFAULTTONULL)) {
        WINDOWPLACEMENT wpl{};
        wpl.length = sizeof wpl;
        GetWindowPlacement(g_hwnd, &wpl);
        wpl.rcNormalPosition = r;
        wpl.showCmd = SW_HIDE;
        SetWindowPlacement(g_hwnd, &wpl);
        g_dpi = (float)GetDpiForWindow(g_hwnd);
        if (g_set.winMax) cmd = SW_SHOWMAXIMIZED;
      }
    }
    RECT rc;
    GetClientRect(g_hwnd, &rc);
    g_w = rc.right * 96.f / g_dpi;
    g_h = rc.bottom * 96.f / g_dpi;
    ShowWindow(g_hwnd, cmd);
    UpdateWindow(g_hwnd);
    setupAuto();
  }
  rebuild();
  PostMessageW(g_hwnd, WM_APP_START, 0, 0);

  MSG msg;
  while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
  }
  if (single) CloseHandle(single);
  return 0;
}
