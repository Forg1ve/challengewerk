// Challengewerk – platform-independent core: utilities, JSON, League-Client access, challenge model, settings.
#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <cstdint>
#include <string>
#include <vector>

// ---------- Utilities ----------
std::wstring u8to16(const std::string& s);
std::string u16to8(const std::wstring& w);
std::wstring lowerW(std::wstring s);
std::string upperA(std::string s);
std::wstring fmtNum(double v);                 // German number format: 14.670 · 5,4
std::wstring envVar(const wchar_t* name);
std::wstring dataDir();                        // %APPDATA%\Challengewerk (override: CHALLENGEWERK_DATA)
void makeDirs(const std::wstring& path);
bool readFile(const std::wstring& path, std::string& out);
bool writeFileAtomic(const std::wstring& path, const std::string& data);
void logLine(const std::string& s);            // stdout (only used by the test harness)
int64_t nowMs();
std::string jsonEscape(const std::string& s);
int compareText(const std::wstring& a, const std::wstring& b);  // German, case-insensitive

// ---------- JSON (flat index into the source text, no copies) ----------
class Json {
public:
  enum Type : uint8_t { NUL, TRU, FAL, NUM, STR, ARR, OBJ };
  struct Node { uint8_t type; uint32_t off, len; int32_t child, next; };
  std::string src;
  std::vector<Node> n;

  bool parse();
  int root() const { return n.empty() ? -1 : 0; }
  uint8_t type(int i) const { return i < 0 ? (uint8_t)NUL : n[i].type; }
  int get(int obj, const char* key) const;
  double num(int i, double def = 0) const;
  bool truthy(int i) const;
  std::string str(int i) const;
  std::wstring wstr(int i) const { return u8to16(str(i)); }

  template <class F> void members(int obj, F f) const {
    if (type(obj) != OBJ) return;
    for (int k = n[obj].child; k >= 0;) {
      int v = n[k].next;
      if (v < 0) break;
      f(k, v);
      k = n[v].next;
    }
  }
  template <class F> void elements(int arr, F f) const {
    if (type(arr) != ARR) return;
    for (int e = n[arr].child; e >= 0; e = n[e].next) f(e);
  }

private:
  int add(uint8_t t, size_t off, size_t len);
  void ws(size_t& p) const;
  bool strNode(size_t& p, int& out);
  bool value(size_t& p, int& out, int depth);
};

// ---------- League Client (LCU) – read-only ----------
// The only inputs are the client's own lockfile and GET requests to 127.0.0.1.
// No process access, no game memory, no write requests (see lcuAllowed).
struct LcuLock {
  std::wstring dir;
  int port = 0;
  std::string password;
};
enum { LCU_DENIED = -1, LCU_OFFLINE = -2, LCU_TIMEOUT = -3 };
bool lcuReadLock(const std::wstring& customDir, LcuLock& out);
std::wstring lcuInstallDir(const std::wstring& customDir);
bool lcuAllowed(const char* path);
int lcuGet(const LcuLock& lk, const char* path, std::string& body);  // HTTP status or LCU_*

// ---------- Challenge model ----------
enum Level : uint8_t { L_NONE, L_IRON, L_BRONZE, L_SILVER, L_GOLD, L_PLATINUM, L_DIAMOND, L_MASTER, L_GRANDMASTER, L_CHALLENGER, L_COUNT };
constexpr uint8_t L_NA = 0xFF;
extern const char* const LEVEL_KEY[L_COUNT];
extern const wchar_t* const LEVEL_DE[L_COUNT];
extern const wchar_t* const LEVEL_SHORT[L_COUNT];
int levelIndex(const std::string& upper);      // -1 if unknown

enum Mode : uint8_t { M_ALL, M_RANKED, M_RIFT, M_SWIFTPLAY, M_ARAM, M_ARENA, M_BOTS, M_ROTATING, M_ANY, M_COUNT };
extern const wchar_t* const MODE_LABEL[M_COUNT];
extern const wchar_t* const MODE_TAG[M_COUNT];
inline uint16_t modeBit(int m) { return uint16_t(1u << m); }

enum Cat : uint8_t { C_OTHER, C_EXPERTISE, C_IMAGINATION, C_COLLECTION, C_TEAMWORK, C_LEGACY, C_VETERANCY, C_COUNT };
extern const char* const CAT_KEY[C_COUNT];
extern const wchar_t* const CAT_DE[C_COUNT];

struct Challenge {
  int64_t id = 0;
  std::wstring name, desc, parent, hay;        // hay = lowercase search text
  uint8_t cat = C_OTHER;
  uint16_t modes = 0;
  uint8_t cur = L_NONE, next = L_NA;
  double current = 0, nextVal = 0, prevVal = 0;
  float pct = -1, stepPct = -1;                // -1 = not applicable
  double remaining = -1;
  bool reverse = false, maxed = false, ladder = false, retired = false, capstone = false, tierNames = false;
  double percentile = -1;
  int64_t position = 0;
  uint8_t nThr = 0;
  uint8_t thrLevel[L_COUNT] = {};
  double thrVal[L_COUNT] = {};
  bool champList = false;
  std::vector<int> completed, available;
};

struct Champion {
  int id = 0;
  std::wstring name;
};

uint16_t classify(const std::vector<std::string>& gameModesUpper, const std::wstring& textLower);
void normalise(const Json& j, int root, std::vector<Challenge>& out, int64_t now);
void parseChampions(const Json& j, int root, std::vector<Champion>& out);
bool loadChampionCache(std::vector<Champion>& out);
void saveChampionCache(const std::vector<Champion>& list);

// ---------- Settings (same file and keys as the previous Electron version) ----------
struct Settings {
  std::wstring leagueDir;
  int autoRefreshMin = 0;
  std::vector<int64_t> favorites;
  bool hideRetired = true, hideCapstones = true;
  int maxLevel = -1;                           // -1 = all levels
  bool hasWin = false, winMax = false;
  int winX = 0, winY = 0, winW = 0, winH = 0;
};
void loadSettings(Settings& s);
void saveSettings(const Settings& s);
