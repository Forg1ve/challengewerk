// Tests for the native core (model, JSON, allow-list). Build + run: see build.ps1
#include "../src/core.h"

#include <cmath>
#include <cstdio>
#include <string>

static int g_ok = 0, g_fail = 0;
#define CHECK(name, cond)                                   \
  do {                                                      \
    if (cond) { g_ok++; printf("ok - %s\n", name); }        \
    else { g_fail++; printf("FAIL - %s  (line %d)\n", name, __LINE__); } \
  } while (0)

static uint16_t modes(std::initializer_list<const char*> gm, const wchar_t* text) {
  std::vector<std::string> g;
  for (auto m : gm) g.push_back(m);
  return classify(g, lowerW(text));
}
static uint16_t bits(std::initializer_list<int> ms) {
  uint16_t b = 0;
  for (int m : ms) b |= modeBit(m);
  return b;
}
static std::vector<Challenge> norm(const char* json) {
  Json j;
  j.src = json;
  std::vector<Challenge> out;
  if (j.parse()) normalise(j, j.root(), out, nowMs());
  return out;
}

int main() {
  CHECK("ARAM via gameModes", modes({"ARAM"}, L"") == bits({M_ARAM}));
  CHECK("ARAM via KIWI variant", modes({"KIWI_JADE"}, L"") == bits({M_ARAM}));
  CHECK("Arena via CHERRY", modes({"CHERRY"}, L"") == bits({M_ARENA}));
  CHECK("Ranked text -> ranked + rift", modes({"CLASSIC"}, L"Win Ranked Solo/Duo games") == bits({M_RANKED, M_RIFT}));
  CHECK("German ranked text", modes({}, L"Gewinne Ranglistenspiele") & modeBit(M_RANKED));
  CHECK("Co-op vs AI -> bots, not rift", modes({"CLASSIC"}, L"Win Co-op vs. AI games") == bits({M_BOTS}));
  CHECK("German Koop gegen KI", modes({}, L"Gewinne Koop gegen KI Spiele") & modeBit(M_BOTS));
  CHECK("German Koop-gegen-KI (hyphens)", modes({}, L"Gewinne Koop-gegen-KI-Spiele") & modeBit(M_BOTS));
  CHECK("\"bot lane\" is not a bot game", !(modes({"CLASSIC"}, L"Kill the enemy bot lane") & modeBit(M_BOTS)));
  CHECK("\"Arena Brawler\" stays Arena only", modes({"CHERRY"}, L"Arena Brawler") == bits({M_ARENA}));
  CHECK("no modes -> any", modes({}, L"") == bits({M_ANY}));
  CHECK("multi-mode challenge", modes({"CLASSIC", "ARAM", "CHERRY", "URF"}, L"") == bits({M_ARAM, M_ARENA, M_RIFT, M_ROTATING}));
  CHECK("\"flexible\" is not Flex queue", !(modes({}, L"Be flexible") & modeBit(M_RANKED)));

  {
    auto v = norm(R"({"1":{"id":1,"name":"x","currentLevel":"GOLD","currentValue":75,"currentThreshold":50,"nextLevel":"PLATINUM","nextThreshold":100,"thresholds":{"GOLD":{"value":50},"PLATINUM":{"value":100}}}})");
    CHECK("normalise progress", v.size() == 1 && std::fabs(v[0].pct - 0.75f) < 1e-6 && v[0].remaining == 25 &&
                                    std::fabs(v[0].stepPct - 0.5f) < 1e-6 && !v[0].maxed && v[0].next == L_PLATINUM);
  }
  {
    auto v = norm(R"([{"id":2,"isReverseDirection":true,"currentLevel":"SILVER","currentValue":5.5,"nextLevel":"GOLD","nextThreshold":5,"thresholds":{"SILVER":{"value":6},"GOLD":{"value":5},"MASTER":{"value":2}}}])");
    CHECK("normalise reverse direction", v.size() == 1 && std::fabs(v[0].pct - 5.0 / 5.5) < 1e-6 && v[0].remaining == 0.5);
  }
  {
    auto v = norm(R"([{"id":3,"currentLevel":"MASTER","currentValue":200,"nextLevel":"","thresholds":{"IRON":{"value":1},"MASTER":{"value":100}}}])");
    CHECK("normalise maxed", v.size() == 1 && v[0].maxed && v[0].pct < 0 && v[0].next == L_NA);
  }
  {
    auto v = norm(R"([{"id":4,"currentLevel":"MASTER","currentValue":9,"nextLevel":"GRANDMASTER","thresholds":{"MASTER":{"value":5},"GRANDMASTER":{"value":0},"CHALLENGER":{"value":0}}}])");
    CHECK("ladder levels have no percentage", v.size() == 1 && v[0].ladder && v[0].pct < 0 && !v[0].maxed);
  }
  {
    auto v = norm(R"([{"id":5,"name":"Café 😀 \"q\"","idListType":"CHAMPION","completedIds":[1,22],"availableIds":[],"retireTimestamp":1}])");
    CHECK("unicode escapes + champion ids + retired",
          v.size() == 1 && v[0].name == L"Café \U0001F600 \"q\"" && v[0].champList && v[0].completed.size() == 2 && v[0].retired);
  }
  {
    Json j;
    bool ok = readFile(L"test\\sample.json", j.src) && j.parse();
    std::vector<Challenge> list;
    if (ok) normalise(j, j.get(j.root(), "challenges"), list, nowMs());
    uint16_t all = 0;
    for (auto& c : list) all |= c.modes;
    CHECK("sample data loads", ok && list.size() > 20 && (all & modeBit(M_BOTS)) && (all & modeBit(M_ARENA)) && (all & modeBit(M_RANKED)));
    std::vector<Champion> ch;
    if (ok) parseChampions(j, j.get(j.root(), "champions"), ch);
    CHECK("sample champions sorted", ch.size() == 20 && ch.front().name == L"Aatrox");
  }
  {
    Json j;
    j.src = "{\"a\":[1,2,{\"b\":null}],\"c\":\"x\\\\y\"} ";
    CHECK("json parse + lookups", j.parse() && j.str(j.get(j.root(), "c")) == "x\\y" && j.type(j.get(j.root(), "a")) == Json::ARR);
    Json bad;
    bad.src = "{\"a\":[1,2}";
    CHECK("json rejects broken input", !bad.parse());
  }

  CHECK("allow-list: challenges", lcuAllowed("/lol-challenges/v1/challenges/local-player"));
  CHECK("allow-list: icon", lcuAllowed("/lol-game-data/assets/v1/champion-icons/157.png"));
  CHECK("allow-list: no path tricks", !lcuAllowed("/lol-game-data/assets/v1/champion-icons/../x.png") &&
                                          !lcuAllowed("/lol-game-data/assets/v1/champion-icons/123456.png") &&
                                          !lcuAllowed("/lol-game-data/assets/v1/champion-icons/1.png?x") &&
                                          !lcuAllowed("/lol-challenges/v1/challenges/local-player/"));
  CHECK("allow-list: nothing else", !lcuAllowed("/lol-lobby/v2/lobby") && !lcuAllowed("/riotclient/region-locale") &&
                                        !lcuAllowed("/lol-summoner/v1/current-summoner/icon"));
  {
    LcuLock lk;
    lk.port = 1;
    std::string body;
    CHECK("lcuGet refuses non-allow-listed paths", lcuGet(lk, "/lol-lobby/v2/lobby", body) == LCU_DENIED);
  }
  {
    // Source audit: no write verbs, no process access, no memory access in the shipped code.
    std::string src, ui;
    readFile(L"src\\core.cpp", src);
    readFile(L"src\\main.cpp", ui);
    std::string all = src + ui;
    const char* banned[] = {"L\"POST\"", "L\"PUT\"", "L\"DELETE\"", "L\"PATCH\"", "OpenProcess", "ReadProcessMemory",
                            "WriteProcessMemory", "CreateToolhelp32Snapshot", "EnumProcesses", "Process32First",
                            "NtQuerySystemInformation", "SetWindowsHookEx", "WinHttpWebSocket", "CreateRemoteThread"};
    bool clean = !src.empty() && !ui.empty();
    for (const char* b : banned)
      if (all.find(b) != std::string::npos) { clean = false; printf("   banned token found: %s\n", b); }
    CHECK("source audit: read-only, no process or memory access", clean);
  }

  CHECK("number format", fmtNum(14670) == L"14.670" && fmtNum(5.45) == L"5,5" && fmtNum(0) == L"0" && fmtNum(1234567.04) == L"1.234.567");

  printf("\n%d Tests bestanden, %d fehlgeschlagen\n", g_ok, g_fail);
  return g_fail ? 1 : 0;
}
