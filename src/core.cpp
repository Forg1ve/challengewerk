#include "core.h"

#include <winhttp.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwctype>

// =====================================================================================
// Utilities
// =====================================================================================
std::wstring u8to16(const std::string& s) {
  if (s.empty()) return std::wstring();
  int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
  std::wstring w((size_t)n, L'\0');
  if (n) MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n);
  return w;
}

std::string u16to8(const std::wstring& w) {
  if (w.empty()) return std::string();
  int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
  std::string s((size_t)n, '\0');
  if (n) WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), &s[0], n, nullptr, nullptr);
  return s;
}

std::wstring lowerW(std::wstring s) {
  if (!s.empty()) CharLowerBuffW(&s[0], (DWORD)s.size());
  return s;
}

std::string upperA(std::string s) {
  for (auto& c : s)
    if (c >= 'a' && c <= 'z') c = char(c - 32);
  return s;
}

std::wstring fmtNum(double v) {
  bool neg = v < 0;
  if (neg) v = -v;
  double r = std::round(v * 10.0) / 10.0;
  long long ip = (long long)r;
  int frac = (int)std::llround((r - (double)ip) * 10.0);
  if (frac >= 10) { ip++; frac = 0; }
  std::wstring digits = std::to_wstring(ip), out;
  int cnt = 0;
  for (int i = (int)digits.size() - 1; i >= 0; --i) {
    out.insert(out.begin(), digits[(size_t)i]);
    if (++cnt % 3 == 0 && i > 0) out.insert(out.begin(), L'.');
  }
  if (frac) {
    out += L',';
    out += wchar_t(L'0' + frac);
  }
  if (neg && (ip || frac)) out.insert(out.begin(), L'-');
  return out;
}

std::wstring envVar(const wchar_t* name) {
  wchar_t buf[4096];
  DWORD n = GetEnvironmentVariableW(name, buf, 4096);
  if (!n || n >= 4096) return std::wstring();
  return std::wstring(buf, n);
}

void makeDirs(const std::wstring& path) {
  if (path.empty() || GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES) return;
  size_t cut = path.find_last_of(L"\\/");
  if (cut != std::wstring::npos && cut > 2) makeDirs(path.substr(0, cut));
  CreateDirectoryW(path.c_str(), nullptr);
}

std::wstring dataDir() {
  static const std::wstring dir = [] {
    std::wstring p = envVar(L"CHALLENGEWERK_DATA");
    if (p.empty()) {
      std::wstring a = envVar(L"APPDATA");
      p = (a.empty() ? std::wstring(L".") : a) + L"\\Challengewerk";
    }
    wchar_t full[MAX_PATH * 2];
    if (GetFullPathNameW(p.c_str(), MAX_PATH * 2, full, nullptr)) p = full;
    makeDirs(p);
    return p;
  }();
  return dir;
}

bool readFile(const std::wstring& path, std::string& out) {
  out.clear();
  HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                         OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (h == INVALID_HANDLE_VALUE) return false;
  LARGE_INTEGER sz;
  if (!GetFileSizeEx(h, &sz) || sz.QuadPart > (64ll << 20)) {
    CloseHandle(h);
    return false;
  }
  out.resize((size_t)sz.QuadPart);
  DWORD got = 0;
  BOOL ok = out.empty() ? TRUE : ReadFile(h, &out[0], (DWORD)out.size(), &got, nullptr);
  CloseHandle(h);
  if (!ok) return false;
  out.resize(got);
  return true;
}

bool writeFileAtomic(const std::wstring& path, const std::string& data) {
  std::wstring tmp = path + L".tmp";
  HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (h == INVALID_HANDLE_VALUE) return false;
  DWORD w = 0;
  BOOL ok = data.empty() ? TRUE : WriteFile(h, data.data(), (DWORD)data.size(), &w, nullptr);
  CloseHandle(h);
  if (!ok || w != data.size()) {
    DeleteFileW(tmp.c_str());
    return false;
  }
  return MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
}

void logLine(const std::string& s) {
  HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
  if (!h || h == INVALID_HANDLE_VALUE) return;
  std::string l = s + "\n";
  DWORD w;
  WriteFile(h, l.data(), (DWORD)l.size(), &w, nullptr);
}

int64_t nowMs() {
  FILETIME ft;
  GetSystemTimeAsFileTime(&ft);
  ULARGE_INTEGER u;
  u.LowPart = ft.dwLowDateTime;
  u.HighPart = ft.dwHighDateTime;
  return (int64_t)((u.QuadPart - 116444736000000000ull) / 10000ull);
}

std::string jsonEscape(const std::string& s) {
  std::string o;
  o.reserve(s.size() + 2);
  for (unsigned char c : s) {
    switch (c) {
      case '"': o += "\\\""; break;
      case '\\': o += "\\\\"; break;
      case '\n': o += "\\n"; break;
      case '\r': o += "\\r"; break;
      case '\t': o += "\\t"; break;
      default:
        if (c < 0x20) {
          char b[8];
          snprintf(b, sizeof b, "\\u%04x", c);
          o += b;
        } else {
          o.push_back((char)c);
        }
    }
  }
  return o;
}

int compareText(const std::wstring& a, const std::wstring& b) {
  int r = CompareStringEx(L"de-DE", LINGUISTIC_IGNORECASE, a.c_str(), (int)a.size(), b.c_str(), (int)b.size(), nullptr,
                          nullptr, 0);
  return r == 0 ? a.compare(b) : r - 2;
}

// =====================================================================================
// JSON
// =====================================================================================
static inline bool isWs(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }

int Json::add(uint8_t t, size_t off, size_t len) {
  n.push_back(Node{t, (uint32_t)off, (uint32_t)len, -1, -1});
  return (int)n.size() - 1;
}

void Json::ws(size_t& p) const {
  while (p < src.size() && isWs(src[p])) ++p;
}

bool Json::strNode(size_t& p, int& out) {  // p points at the opening quote
  size_t s = ++p;
  while (p < src.size()) {
    char c = src[p];
    if (c == '\\') {
      p += 2;
      continue;
    }
    if (c == '"') {
      out = add(STR, s, p - s);
      ++p;
      return true;
    }
    ++p;
  }
  return false;
}

bool Json::value(size_t& p, int& out, int depth) {
  if (depth > 256) return false;
  ws(p);
  if (p >= src.size()) return false;
  char c = src[p];
  if (c == '"') return strNode(p, out);
  if (c == '{' || c == '[') {
    const bool obj = c == '{';
    const char close = obj ? '}' : ']';
    out = add(obj ? OBJ : ARR, p, 0);
    ++p;
    ws(p);
    if (p < src.size() && src[p] == close) {
      ++p;
      return true;
    }
    int last = -1;
    for (;;) {
      ws(p);
      if (obj) {
        if (p >= src.size() || src[p] != '"') return false;
        int k;
        if (!strNode(p, k)) return false;
        if (last < 0) n[out].child = k; else n[last].next = k;
        last = k;
        ws(p);
        if (p >= src.size() || src[p] != ':') return false;
        ++p;
      }
      int v;
      if (!value(p, v, depth + 1)) return false;
      if (last < 0) n[out].child = v; else n[last].next = v;
      last = v;
      ws(p);
      if (p >= src.size()) return false;
      if (src[p] == ',') { ++p; continue; }
      if (src[p] == close) { ++p; return true; }
      return false;
    }
  }
  if (c == 't' && src.compare(p, 4, "true") == 0) { out = add(TRU, p, 4); p += 4; return true; }
  if (c == 'f' && src.compare(p, 5, "false") == 0) { out = add(FAL, p, 5); p += 5; return true; }
  if (c == 'n' && src.compare(p, 4, "null") == 0) { out = add(NUL, p, 4); p += 4; return true; }
  if (c == '-' || (c >= '0' && c <= '9')) {
    size_t s = p++;
    while (p < src.size()) {
      char d = src[p];
      if ((d >= '0' && d <= '9') || d == '.' || d == 'e' || d == 'E' || d == '+' || d == '-') ++p;
      else break;
    }
    out = add(NUM, s, p - s);
    return true;
  }
  return false;
}

bool Json::parse() {
  n.clear();
  n.reserve(src.size() / 7 + 16);
  size_t p = 0;
  if (src.size() >= 3 && (unsigned char)src[0] == 0xEF && (unsigned char)src[1] == 0xBB && (unsigned char)src[2] == 0xBF) p = 3;
  int r;
  if (!value(p, r, 0)) {
    n.clear();
    return false;
  }
  n.shrink_to_fit();
  return true;
}

int Json::get(int o, const char* key) const {
  if (type(o) != OBJ) return -1;
  size_t kl = strlen(key);
  for (int k = n[o].child; k >= 0;) {
    int v = n[k].next;
    if (v < 0) break;
    if (n[k].len == kl && memcmp(src.data() + n[k].off, key, kl) == 0) return v;
    k = n[v].next;
  }
  return -1;
}

double Json::num(int i, double def) const {
  if (i < 0) return def;
  const Node& x = n[i];
  if (x.type == TRU) return 1;
  if (x.type == FAL) return 0;
  if (x.type != NUM && x.type != STR) return def;
  char buf[64];
  size_t l = std::min<size_t>(x.len, sizeof buf - 1);
  memcpy(buf, src.data() + x.off, l);
  buf[l] = 0;
  char* end = nullptr;
  double v = strtod(buf, &end);
  if (end == buf || !std::isfinite(v)) return def;
  return v;
}

bool Json::truthy(int i) const {
  if (i < 0) return false;
  switch (n[i].type) {
    case TRU: return true;
    case NUM: return num(i) != 0;
    case STR: return n[i].len > 0;
    case ARR:
    case OBJ: return true;
    default: return false;
  }
}

static void appendUtf8(std::string& o, unsigned cp) {
  if (cp < 0x80) o.push_back((char)cp);
  else if (cp < 0x800) { o.push_back((char)(0xC0 | (cp >> 6))); o.push_back((char)(0x80 | (cp & 0x3F))); }
  else if (cp < 0x10000) { o.push_back((char)(0xE0 | (cp >> 12))); o.push_back((char)(0x80 | ((cp >> 6) & 0x3F))); o.push_back((char)(0x80 | (cp & 0x3F))); }
  else { o.push_back((char)(0xF0 | (cp >> 18))); o.push_back((char)(0x80 | ((cp >> 12) & 0x3F))); o.push_back((char)(0x80 | ((cp >> 6) & 0x3F))); o.push_back((char)(0x80 | (cp & 0x3F))); }
}

static bool hex4(const char* q, const char* e, unsigned& out) {
  if (e - q < 4) return false;
  out = 0;
  for (int k = 0; k < 4; k++) {
    char h = q[k];
    out <<= 4;
    if (h >= '0' && h <= '9') out |= unsigned(h - '0');
    else if (h >= 'a' && h <= 'f') out |= unsigned(h - 'a' + 10);
    else if (h >= 'A' && h <= 'F') out |= unsigned(h - 'A' + 10);
    else return false;
  }
  return true;
}

std::string Json::str(int i) const {
  if (i < 0) return std::string();
  const Node& x = n[i];
  if (x.type == NUM) return src.substr(x.off, x.len);
  if (x.type != STR) return std::string();
  std::string o;
  o.reserve(x.len);
  const char* s = src.data() + x.off;
  const char* e = s + x.len;
  while (s < e) {
    char c = *s++;
    if (c != '\\' || s >= e) {
      o.push_back(c);
      continue;
    }
    char d = *s++;
    switch (d) {
      case 'n': o.push_back('\n'); break;
      case 't': o.push_back('\t'); break;
      case 'r': o.push_back('\r'); break;
      case 'b': o.push_back('\b'); break;
      case 'f': o.push_back('\f'); break;
      case 'u': {
        unsigned cp;
        if (!hex4(s, e, cp)) { o.push_back('?'); break; }
        s += 4;
        if (cp >= 0xD800 && cp <= 0xDBFF && e - s >= 6 && s[0] == '\\' && s[1] == 'u') {
          unsigned lo;
          if (hex4(s + 2, e, lo) && lo >= 0xDC00 && lo <= 0xDFFF) {
            cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
            s += 6;
          }
        }
        appendUtf8(o, cp);
        break;
      }
      default: o.push_back(d);  // \" \\ \/
    }
  }
  return o;
}

// =====================================================================================
// League Client (LCU)
// =====================================================================================
static std::vector<std::wstring> candidateDirs(const std::wstring& custom) {
  std::vector<std::wstring> out;
  auto push = [&](std::wstring p) {
    for (auto& ch : p)
      if (ch == L'/') ch = L'\\';
    while (p.size() > 3 && p.back() == L'\\') p.pop_back();
    if (p.empty()) return;
    for (auto& q : out)
      if (_wcsicmp(q.c_str(), p.c_str()) == 0) return;
    out.push_back(p);
  };
  if (!custom.empty()) push(custom);
  std::wstring pd = envVar(L"ProgramData");
  if (pd.empty()) pd = L"C:\\ProgramData";
  Json j;
  if (readFile(pd + L"\\Riot Games\\RiotClientInstalls.json", j.src) && j.parse()) {
    j.members(j.get(j.root(), "associated_client"), [&](int k, int) {
      std::wstring key = j.wstr(k);
      std::wstring lk = lowerW(key);
      while (!lk.empty() && (lk.back() == L'/' || lk.back() == L'\\')) lk.pop_back();
      const std::wstring tail = L"league of legends";
      if (lk.size() >= tail.size() && lk.compare(lk.size() - tail.size(), tail.size(), tail) == 0 &&
          lk.find(L"pbe") == std::wstring::npos)
        push(key);
    });
  }
  push(L"C:\\Riot Games\\League of Legends");
  push(L"D:\\Riot Games\\League of Legends");
  push(L"E:\\Riot Games\\League of Legends");
  return out;
}

bool lcuReadLock(const std::wstring& customDir, LcuLock& out) {
  for (const auto& dir : candidateDirs(customDir)) {
    std::string txt;
    if (!readFile(dir + L"\\lockfile", txt)) continue;
    // Format: name:pid:port:password:protocol
    std::vector<std::string> parts;
    size_t s = 0;
    while (s <= txt.size()) {
      size_t e = txt.find(':', s);
      if (e == std::string::npos) e = txt.size();
      parts.push_back(txt.substr(s, e - s));
      s = e + 1;
    }
    if (parts.size() < 5) continue;
    int port = atoi(parts[2].c_str());
    if (port < 1 || port > 65535 || parts[3].empty()) continue;
    out.dir = dir;
    out.port = port;
    out.password = parts[3];
    return true;
  }
  return false;
}

std::wstring lcuInstallDir(const std::wstring& customDir) {
  for (const auto& dir : candidateDirs(customDir))
    if (GetFileAttributesW((dir + L"\\LeagueClient.exe").c_str()) != INVALID_FILE_ATTRIBUTES) return dir;
  return std::wstring();
}

bool lcuAllowed(const char* p) {
  static const char* const exact[] = {
      "/lol-gameflow/v1/gameflow-phase",
      "/lol-summoner/v1/current-summoner",
      "/lol-challenges/v1/challenges/local-player",
      "/lol-challenges/v1/summary-player-data/local-player",
      "/lol-game-data/assets/v1/champion-summary.json",
  };
  for (const char* e : exact)
    if (strcmp(p, e) == 0) return true;
  static const char pre[] = "/lol-game-data/assets/v1/champion-icons/";
  const size_t pl = sizeof pre - 1;
  if (strncmp(p, pre, pl) != 0) return false;
  const char* d = p + pl;
  int nd = 0;
  while (d[nd] >= '0' && d[nd] <= '9') nd++;
  return nd >= 1 && nd <= 5 && strcmp(d + nd, ".png") == 0;
}

static std::string base64(const std::string& in) {
  static const char* T = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string o;
  unsigned val = 0;
  int bits = -6;
  for (unsigned char c : in) {
    val = (val << 8) + c;
    bits += 8;
    while (bits >= 0) {
      o.push_back(T[(val >> bits) & 0x3F]);
      bits -= 6;
    }
  }
  if (bits > -6) o.push_back(T[((val << 8) >> (bits + 8)) & 0x3F]);
  while (o.size() % 4) o.push_back('=');
  return o;
}

static HINTERNET httpSession() {
  // No proxy: the only target is 127.0.0.1.
  static HINTERNET s = [] {
    HINTERNET h = WinHttpOpen(L"Challengewerk/2", WINHTTP_ACCESS_TYPE_NO_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (h) WinHttpSetTimeouts(h, 2000, 2000, 8000, 8000);
    return h;
  }();
  return s;
}

int lcuGet(const LcuLock& lk, const char* path, std::string& body) {
  body.clear();
  if (!lcuAllowed(path)) return LCU_DENIED;
  HINTERNET s = httpSession();
  if (!s || lk.port <= 0) return LCU_OFFLINE;
  HINTERNET c = WinHttpConnect(s, L"127.0.0.1", (INTERNET_PORT)lk.port, 0);
  if (!c) return LCU_OFFLINE;
  std::wstring wpath = u8to16(path);
  HINTERNET r = WinHttpOpenRequest(c, L"GET", wpath.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                   WINHTTP_FLAG_SECURE);
  if (!r) {
    WinHttpCloseHandle(c);
    return LCU_OFFLINE;
  }
  // The League client uses a self-signed certificate for 127.0.0.1.
  DWORD flags = SECURITY_FLAG_IGNORE_UNKNOWN_CA | SECURITY_FLAG_IGNORE_CERT_DATE_INVALID |
                SECURITY_FLAG_IGNORE_CERT_CN_INVALID | SECURITY_FLAG_IGNORE_CERT_WRONG_USAGE;
  WinHttpSetOption(r, WINHTTP_OPTION_SECURITY_FLAGS, &flags, sizeof flags);
  std::wstring hdr = L"Authorization: Basic " + u8to16(base64("riot:" + lk.password)) + L"\r\nAccept: */*\r\n";
  int status = LCU_OFFLINE;
  if (WinHttpSendRequest(r, hdr.c_str(), (DWORD)-1L, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) && WinHttpReceiveResponse(r, nullptr)) {
    DWORD code = 0, sz = sizeof code;
    WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &code, &sz,
                        WINHTTP_NO_HEADER_INDEX);
    status = (int)code;
    DWORD avail = 0;
    while (WinHttpQueryDataAvailable(r, &avail) && avail) {
      size_t old = body.size();
      if (old + avail > (64u << 20)) { status = LCU_OFFLINE; break; }
      body.resize(old + avail);
      DWORD got = 0;
      if (!WinHttpReadData(r, &body[old], avail, &got)) { status = LCU_OFFLINE; break; }
      body.resize(old + got);
      if (!got) break;
    }
  } else if (GetLastError() == ERROR_WINHTTP_TIMEOUT) {
    status = LCU_TIMEOUT;
  }
  WinHttpCloseHandle(r);
  WinHttpCloseHandle(c);
  return status;
}

// =====================================================================================
// Challenge model
// =====================================================================================
const char* const LEVEL_KEY[L_COUNT] = {"NONE", "IRON", "BRONZE", "SILVER", "GOLD", "PLATINUM", "DIAMOND", "MASTER", "GRANDMASTER", "CHALLENGER"};
const wchar_t* const LEVEL_DE[L_COUNT] = {L"Ohne Stufe", L"Eisen", L"Bronze", L"Silber", L"Gold", L"Platin", L"Diamant", L"Meister", L"Großmeister", L"Challenger"};
const wchar_t* const LEVEL_SHORT[L_COUNT] = {L"–", L"I", L"B", L"S", L"G", L"P", L"D", L"M", L"GM", L"C"};
const wchar_t* const MODE_LABEL[M_COUNT] = {L"Alle Challenges", L"Ranked Solo/Duo/Flex", L"Summoner's Rift", L"Swiftplay", L"ARAM",
                                             L"Arena", L"Bot Games", L"Rotierende Modi", L"Modusunabhängig"};
const wchar_t* const MODE_TAG[M_COUNT] = {L"", L"Ranked", L"Summoner's Rift", L"Swiftplay", L"ARAM", L"Arena", L"Bot Games", L"Rotierend", L""};
const char* const CAT_KEY[C_COUNT] = {"", "EXPERTISE", "IMAGINATION", "COLLECTION", "TEAMWORK", "LEGACY", "VETERANCY"};
const wchar_t* const CAT_DE[C_COUNT] = {L"Sonstige", L"Expertise", L"Fantasie", L"Sammlung", L"Teamwork", L"Vermächtnis", L"Veteranenstatus"};

int levelIndex(const std::string& s) {
  for (int i = 0; i < L_COUNT; i++)
    if (s == LEVEL_KEY[i]) return i;
  return -1;
}

// ---- text matching (mirrors the regular expressions of the previous version, English + German) ----
static bool wordChar(wchar_t c) { return (c >= L'a' && c <= L'z') || (c >= L'0' && c <= L'9') || c == L'_'; }
static bool hasSub(const std::wstring& t, const wchar_t* s) { return t.find(s) != std::wstring::npos; }
static bool startsAt(const std::wstring& t, size_t p, const wchar_t* s) {
  size_t l = wcslen(s);
  return p <= t.size() && t.size() - p >= l && t.compare(p, l, s) == 0;
}
static bool hasWord(const std::wstring& t, const wchar_t* s) {  // \bword\b
  size_t l = wcslen(s);
  for (size_t p = t.find(s); p != std::wstring::npos; p = t.find(s, p + 1)) {
    bool a = p == 0 || !wordChar(t[p - 1]);
    bool b = p + l >= t.size() || !wordChar(t[p + l]);
    if (a && b) return true;
  }
  return false;
}
static bool hasWordOptS(const std::wstring& t, const wchar_t* s) {  // \bwords?\b
  size_t l = wcslen(s);
  for (size_t p = t.find(s); p != std::wstring::npos; p = t.find(s, p + 1)) {
    if (p > 0 && wordChar(t[p - 1])) continue;
    size_t e = p + l;
    if (e >= t.size() || !wordChar(t[e])) return true;
    if (t[e] == L's' && (e + 1 >= t.size() || !wordChar(t[e + 1]))) return true;
  }
  return false;
}
static size_t skipSep(const std::wstring& t, size_t p) {  // whitespace (and hyphens, for "Koop-gegen-KI")
  while (p < t.size() && (iswspace(t[p]) || t[p] == L'-')) p++;
  return p;
}
static bool coopVsAi(const std::wstring& t) {  // co-?op\s*(vs\.?|gegen)\s*(ai|ki)
  for (size_t p = 0; p < t.size(); p++) {
    size_t q;
    if (startsAt(t, p, L"co-op")) q = p + 5;
    else if (startsAt(t, p, L"coop")) q = p + 4;
    else continue;
    q = skipSep(t, q);
    if (startsAt(t, q, L"vs")) {
      q += 2;
      if (q < t.size() && t[q] == L'.') q++;
    } else if (startsAt(t, q, L"gegen")) {
      q += 5;
    } else {
      continue;
    }
    q = skipSep(t, q);
    if (startsAt(t, q, L"ai") || startsAt(t, q, L"ki")) return true;
  }
  return false;
}
static bool koopGegenKi(const std::wstring& t) {  // koop\s*gegen\s*ki
  for (size_t p = t.find(L"koop"); p != std::wstring::npos; p = t.find(L"koop", p + 1)) {
    size_t q = skipSep(t, p + 4);
    if (!startsAt(t, q, L"gegen")) continue;
    q = skipSep(t, q + 5);
    if (startsAt(t, q, L"ki")) return true;
  }
  return false;
}

uint16_t classify(const std::vector<std::string>& gm, const std::wstring& t) {
  auto has = [&](const char* m) {
    for (const auto& g : gm)
      if (g == m) return true;
    return false;
  };
  bool kiwi = false;
  for (const auto& g : gm)
    if (g.rfind("KIWI", 0) == 0) kiwi = true;
  uint16_t s = 0;
  if (has("CHERRY") || hasWord(t, L"arena")) s |= modeBit(M_ARENA);
  if (has("ARAM") || kiwi || hasWord(t, L"aram") || hasSub(t, L"heulende abgrund") || hasSub(t, L"heulenden abgrund") ||
      hasSub(t, L"heulender abgrund") || hasSub(t, L"howling abyss"))
    s |= modeBit(M_ARAM);
  if (has("SWIFTPLAY") || hasSub(t, L"swiftplay") || hasSub(t, L"schnellspiel")) s |= modeBit(M_SWIFTPLAY);
  const bool bots = coopVsAi(t) || koopGegenKi(t) || hasWord(t, L"bots") || hasWordOptS(t, L"bot game") ||
                    hasSub(t, L"botspiele") || hasSub(t, L"bot-spiele") || hasWordOptS(t, L"ai game") ||
                    hasSub(t, L"gegen ki") || hasSub(t, L"gegen-ki");
  if (bots) s |= modeBit(M_BOTS);
  const bool ranked = hasWord(t, L"ranked") || hasSub(t, L"rangliste") || hasSub(t, L"gewertet") || hasSub(t, L"solo/duo") ||
                      hasWord(t, L"flex");
  if (ranked) s |= modeBit(M_RANKED);
  if (has("URF") || has("ULTBOOK") || has("NEXUSBLITZ") || has("ONEFORALL") || has("STRAWBERRY") || has("BRAWL") ||
      hasWord(t, L"urf") || hasSub(t, L"ultimate spellbook") || hasSub(t, L"ultimatives zauberbuch") ||
      hasSub(t, L"nexus blitz") || hasSub(t, L"nexus-blitz") || hasSub(t, L"one for all") || hasSub(t, L"einer für alle") ||
      hasSub(t, L"swarm") || hasSub(t, L"schwarm"))
    s |= modeBit(M_ROTATING);
  const bool rift = has("CLASSIC") || hasSub(t, L"summoner's rift") || hasSub(t, L"summoners rift") ||
                    hasSub(t, L"kluft der beschwörer") || hasWord(t, L"rift") || hasWord(t, L"kluft");
  if (rift && !ranked && !bots) s |= modeBit(M_RIFT);
  if (ranked) s |= modeBit(M_RIFT);  // ranked games are Summoner's Rift games
  if (!s) s |= modeBit(M_ANY);
  return s;
}

void normalise(const Json& j, int root, std::vector<Challenge>& out, int64_t now) {
  auto handle = [&](int v) {
    if (j.type(v) != Json::OBJ) return;
    int idn = j.get(v, "id");
    if (j.type(idn) == Json::NUL) return;
    Challenge c;
    c.id = (int64_t)j.num(idn);
    const std::wstring name = j.wstr(j.get(v, "name"));
    const std::wstring desc = j.wstr(j.get(v, "description"));
    const std::wstring descShort = j.wstr(j.get(v, "descriptionShort"));
    const std::wstring parent = j.wstr(j.get(v, "parentName"));
    const std::wstring capGroup = j.wstr(j.get(v, "capstoneGroupName"));
    c.name = name.empty() ? L"#" + std::to_wstring(c.id) : name;
    c.desc = desc.empty() ? descShort : desc;
    c.parent = parent;
    c.hay = lowerW(c.name + L" " + c.desc + L" " + c.parent);
    const std::string cat = upperA(j.str(j.get(v, "category")));
    for (int k = 1; k < C_COUNT; k++)
      if (cat == CAT_KEY[k]) c.cat = (uint8_t)k;
    c.capstone = j.truthy(j.get(v, "isCapstone"));

    std::vector<std::string> gm;
    j.elements(j.get(v, "gameModes"), [&](int e) { gm.push_back(upperA(j.str(e))); });
    c.modes = classify(gm, lowerW(name + L" " + desc + L" " + descShort + L" " + parent + L" " + capGroup));

    struct Thr { int lvl; double v; };
    std::vector<Thr> th;
    j.members(j.get(v, "thresholds"), [&](int k, int val) {
      int li = levelIndex(upperA(j.str(k)));
      if (li < 0) return;
      double tv = j.type(val) == Json::OBJ ? j.num(j.get(val, "value")) : j.num(val);
      th.push_back({li, tv});
    });
    std::stable_sort(th.begin(), th.end(), [](const Thr& a, const Thr& b) { return a.lvl < b.lvl; });
    c.nThr = (uint8_t)std::min<size_t>(th.size(), L_COUNT);
    for (int k = 0; k < c.nThr; k++) {
      c.thrLevel[k] = (uint8_t)th[(size_t)k].lvl;
      c.thrVal[k] = th[(size_t)k].v;
    }

    c.reverse = j.truthy(j.get(v, "isReverseDirection"));
    c.current = j.num(j.get(v, "currentValue"));
    const std::string nextStr = upperA(j.str(j.get(v, "nextLevel")));
    const int nextIdx = nextStr.empty() ? -1 : levelIndex(nextStr);
    // The thresholds table is authoritative; nextThreshold is sometimes stale.
    double next = 0;
    bool fromTable = false;
    for (const auto& t : th)
      if (nextIdx >= 0 && t.lvl == nextIdx) { next = t.v; fromTable = true; break; }
    if (!fromTable) next = j.num(j.get(v, "nextThreshold"));
    c.tierNames = j.str(j.get(v, "valueMapping")) == "tierNames";
    const double prev = j.num(j.get(v, "currentThreshold"));
    std::string curStr = upperA(j.str(j.get(v, "currentLevel")));
    if (curStr.empty()) curStr = "NONE";
    const int cur = std::max(0, levelIndex(curStr));
    const int top = th.empty() ? (int)L_MASTER : th.back().lvl;
    c.cur = (uint8_t)cur;
    c.maxed = cur >= top || (nextStr.empty() && cur > 0);
    c.ladder = nextIdx == L_GRANDMASTER || nextIdx == L_CHALLENGER;
    c.next = (c.maxed || nextIdx < 0) ? L_NA : (uint8_t)nextIdx;
    c.nextVal = next;
    c.prevVal = prev;
    if (!c.maxed && !c.ladder && next > 0) {
      if (c.reverse) c.pct = c.current > 0 ? (float)std::min(1.0, next / c.current) : 0.f;
      else c.pct = (float)std::clamp(c.current / next, 0.0, 1.0);
      c.remaining = c.reverse ? std::max(0.0, c.current - next) : std::max(0.0, next - c.current);
    }
    if (c.pct >= 0 && !c.reverse && next > prev) c.stepPct = (float)std::clamp((c.current - prev) / (next - prev), 0.0, 1.0);

    const double retire = j.num(j.get(v, "retireTimestamp"));
    c.retired = retire > 0 && retire < (double)now;
    const int pn = j.get(v, "percentile");
    c.percentile = j.type(pn) == Json::NUL ? -1 : j.num(pn, -1);
    c.position = (int64_t)j.num(j.get(v, "position"));
    c.champList = j.str(j.get(v, "idListType")) == "CHAMPION";
    if (c.champList) {
      j.elements(j.get(v, "completedIds"), [&](int e) { if (j.type(e) == Json::NUM) c.completed.push_back((int)j.num(e)); });
      j.elements(j.get(v, "availableIds"), [&](int e) { if (j.type(e) == Json::NUM) c.available.push_back((int)j.num(e)); });
    }
    out.push_back(std::move(c));
  };
  if (j.type(root) == Json::OBJ) j.members(root, [&](int, int v) { handle(v); });
  else j.elements(root, handle);
}

void parseChampions(const Json& j, int root, std::vector<Champion>& out) {
  out.clear();
  j.elements(root, [&](int e) {
    int id = (int)j.num(j.get(e, "id"));
    if (id <= 0 || id >= 10000) return;  // -1 = "None", >= 10000 = mode variants
    out.push_back({id, j.wstr(j.get(e, "name"))});
  });
  std::sort(out.begin(), out.end(), [](const Champion& a, const Champion& b) { return compareText(a.name, b.name) < 0; });
}

bool loadChampionCache(std::vector<Champion>& out) {
  Json j;
  if (!readFile(dataDir() + L"\\champions.json", j.src) || !j.parse()) return false;
  parseChampions(j, j.root(), out);
  return !out.empty();
}

void saveChampionCache(const std::vector<Champion>& list) {
  std::string s = "[";
  for (size_t i = 0; i < list.size(); i++) {
    if (i) s += ",";
    s += "{\"id\":" + std::to_string(list[i].id) + ",\"name\":\"" + jsonEscape(u16to8(list[i].name)) + "\"}";
  }
  s += "]";
  writeFileAtomic(dataDir() + L"\\champions.json", s);
}

// =====================================================================================
// Settings
// =====================================================================================
void loadSettings(Settings& s) {
  Json j;
  if (!readFile(dataDir() + L"\\settings.json", j.src) || !j.parse()) return;
  const int r = j.root();
  int v;
  if ((v = j.get(r, "leagueDir")) >= 0 && j.type(v) == Json::STR) s.leagueDir = j.wstr(v);
  if ((v = j.get(r, "autoRefreshMin")) >= 0) s.autoRefreshMin = std::clamp((int)j.num(v), 0, 60);
  if ((v = j.get(r, "hideRetired")) >= 0 && (j.type(v) == Json::TRU || j.type(v) == Json::FAL)) s.hideRetired = j.type(v) == Json::TRU;
  if ((v = j.get(r, "hideCapstones")) >= 0 && (j.type(v) == Json::TRU || j.type(v) == Json::FAL)) s.hideCapstones = j.type(v) == Json::TRU;
  if ((v = j.get(r, "maxLevel")) >= 0) s.maxLevel = levelIndex(upperA(j.str(v)));
  if (s.maxLevel == L_NONE) s.maxLevel = -1;
  s.favorites.clear();
  j.elements(j.get(r, "favorites"), [&](int e) { if (j.type(e) == Json::NUM) s.favorites.push_back((int64_t)j.num(e)); });
  if ((v = j.get(r, "window")) >= 0 && j.type(v) == Json::OBJ) {
    s.winX = (int)j.num(j.get(v, "x"));
    s.winY = (int)j.num(j.get(v, "y"));
    s.winW = (int)j.num(j.get(v, "w"));
    s.winH = (int)j.num(j.get(v, "h"));
    s.winMax = j.truthy(j.get(v, "max"));
    s.hasWin = s.winW > 200 && s.winH > 200;
  }
}

void saveSettings(const Settings& s) {
  std::string o = "{\n";
  o += "  \"leagueDir\": \"" + jsonEscape(u16to8(s.leagueDir)) + "\",\n";
  o += "  \"autoRefreshMin\": " + std::to_string(s.autoRefreshMin) + ",\n";
  o += "  \"favorites\": [";
  for (size_t i = 0; i < s.favorites.size(); i++) o += (i ? ", " : "") + std::to_string(s.favorites[i]);
  o += "],\n";
  o += std::string("  \"hideRetired\": ") + (s.hideRetired ? "true" : "false") + ",\n";
  o += std::string("  \"hideCapstones\": ") + (s.hideCapstones ? "true" : "false") + ",\n";
  o += std::string("  \"maxLevel\": \"") + (s.maxLevel > 0 && s.maxLevel < L_COUNT ? LEVEL_KEY[s.maxLevel] : "") + "\"";
  if (s.hasWin) {
    o += ",\n  \"window\": {\"x\": " + std::to_string(s.winX) + ", \"y\": " + std::to_string(s.winY) + ", \"w\": " +
         std::to_string(s.winW) + ", \"h\": " + std::to_string(s.winH) + ", \"max\": " + (s.winMax ? "true" : "false") + "}";
  }
  o += "\n}\n";
  writeFileAtomic(dataDir() + L"\\settings.json", o);
}
