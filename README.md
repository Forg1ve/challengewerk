# Challengewerk

Zeigt deine League-of-Legends-Challenges nach Spielmodus: welche noch offen sind und bei welchen du am nächsten an der nächsten Stufe bist.

Ab Version 2 ist Challengewerk eine native Windows-App (C++, Win32, Direct2D) statt Electron: eine einzige .exe mit rund 0,7 MB, die im Leerlauf keine CPU braucht und nur wenige MB Arbeitsspeicher belegt.

## Installation

Lade `Challengewerk-Setup-x.y.z.exe` unter **Releases** herunter und führe die Datei aus. Der Installer braucht keine Admin-Rechte. Er installiert nach `%LOCALAPPDATA%\Programs\Challengewerk` und legt eine Verknüpfung auf dem Desktop und im Startmenü an. Eine alte 1.x-Version im selben Ordner wird dabei ersetzt. Einstellungen und Favoriten liegen in `%APPDATA%\Challengewerk` und bleiben auch beim Deinstallieren erhalten.

Weil die .exe nicht signiert ist, kann Windows SmartScreen warnen. Dann auf „Weitere Informationen“ → „Trotzdem ausführen“ klicken.

Vorher den League-Client starten und anmelden, dann auf **Aktualisieren** klicken.

## Ressourcenverbrauch

Gemessen unter Windows 11 mit echten Client-Daten (399 Challenges). RAM ist der Task-Manager-Wert „Arbeitsspeicher“ (privater Arbeitssatz):

| | 1.0.1 (Electron) | 2.0.0 (nativ) |
|---|---|---|
| Prozesse / Threads | 4 / 155 | 1 / 8–19 |
| Arbeitsspeicher, Fenster offen | 114 MB | ca. 13–18 MB |
| Arbeitsspeicher, im Hintergrund oder minimiert | nicht gemessen | unter 1 MB |
| CPU im Leerlauf | 0 % | 0 % |
| Installer / installierte Größe | 98 MB / 326 MB | 0,3 MB / 0,7 MB |

Wie das erreicht wird:

- Kein Browser, keine Skript-Engine: Die Oberfläche wird direkt mit Direct2D gezeichnet, und zwar nur dann, wenn sich etwas ändert. Im Leerlauf laufen keine Timer, Animationen oder blinkenden Cursor.
- Software-Rendering statt Grafikkarte: Das spart den Treiber-Speicher und einige Threads. Mit `CHALLENGEWERK_RENDER=hw` lässt sich die Grafikkarte trotzdem nutzen.
- Daten werden beim Start geladen und danach nur, wenn du auf **Aktualisieren** klickst oder die automatische Aktualisierung es verlangt.
- Champion-Icons werden erst geladen, wenn eine Champion-Liste offen ist, und wieder freigegeben, wenn sie geschlossen wird.
- Nach dem Laden und sobald das Fenster in den Hintergrund geht oder minimiert wird, gibt die App nicht benötigten Speicher an Windows zurück.

## Bedienung

- Links wählst du den Spielmodus, oben stehen die 6 Challenges, die der nächsten Stufe am nächsten sind.
- Suchen: einfach lostippen oder `Strg+F`. `Esc` leert die Suche.
- Filter: Noch offen, Nicht begonnen, Maximiert, Favoriten (★), Alle. Dazu Kategorie, Ziel-Stufe und Sortierung.
- `F5` oder `Strg+R` aktualisiert. Unter dem Zahnrad stellst du den League-Ordner, die automatische Aktualisierung und das Ausblenden eingestellter Challenges und der Kategorie-Sammel-Challenges (Capstones) ein.

## Modi

Alle · Ranked Solo/Duo & Flex · Summoner's Rift · Swiftplay · ARAM · Arena · Bot Games (Koop vs. KI) · Rotierende Modi (URF, Swarm, …) · Modusunabhängig/Sammlung

Die Zuordnung nutzt das Feld `gameModes` des Clients (`CLASSIC`, `ARAM`, `KIWI*`, `CHERRY` = Arena, `SWIFTPLAY`, `STRAWBERRY` = Swarm) und Stichwörter in der Beschreibung (Englisch und Deutsch), zum Beispiel „Ranked“ oder „Co-op vs. AI“. Eine Challenge, die in mehreren Modi zählt, erscheint in jeder dieser Kategorien.

## Ziel-Stufe

In der Werkzeugleiste kannst du mit **„Ziel: bis …“** die Stufen oberhalb deines Ziels ausblenden, zum Beispiel „bis Diamant“. Das gilt für alle Ansichten: Liste, Zähler der Kategorien und „Am nächsten dran“. Challenges, die das Ziel schon erreicht haben, zählen dann als erledigt und stehen unter „Maximiert“. Die Einstellung bleibt gespeichert.

## Champion-Listen

Bei Challenges, die verschiedene Champions verlangen (z. B. „Invincible“ oder „All Random All Champions“), zeigt ein Button wie **✓ 22 · 151 fehlen** an, wie viele Champions schon zählen und wie viele noch fehlen. Ein Klick klappt alle Champions mit Icons auf: zuerst die fehlenden (grau), dann die bereits abgehakten (mit ✓). Über das Suchfeld findest du einzelne Champions. Die Namen und Icons stammen aus dem Asset-Speicher des League-Clients und werden in `%APPDATA%\Challengewerk\icons` zwischengespeichert. So funktionieren sie auch während eines Matches oder ohne laufenden Client.

## Warum das Vanguard-konform ist

Grundlage sind die Riot-Regeln ([Third-Party Applications](https://support.riotgames.com/en-us/riot/events/third-party-applications), [Vanguard FAQ](https://www.riotgames.com/en/DevRel/vanguard-faq), [Memory-Access-Sperre ab 06.10.2026](https://support.riotgames.com/en-us/riot/performance/game-memory-access-removed-for-third-party-apps)):

- **Kein Zugriff auf Spielspeicher, Prozesse oder Spieldateien.** Die App liest nur die `lockfile`, die der League-Client selbst in seinen Installationsordner schreibt. Sie listet keine Prozesse auf und liest keine Kommandozeilen.
- **Nur die lokale Client-API (LCU)** auf `127.0.0.1`, nur per `GET` und nur über eine Allow-List aus 6 lesenden Endpoints (`lcuAllowed` in `src/core.cpp`): Challenges, Spieler, Spielphase, Champion-Namen und Champion-Icons. Riot sagt dazu: *„Apps developed using the LCU … are still expected to work.“*
- **Kein Overlay, keine Injection, keine Automatisierung**, keine Aktionen im Client.
- **Während eines Matches** wird nur die Spielphase abgefragt, sonst nichts.
- **Kein Internet:** Die App verbindet sich nur mit `127.0.0.1`. Der Link zu den Riot-Regeln in den Einstellungen öffnet sich erst auf Klick in deinem Browser.
- Ein Test (`test/core_test.cpp`) prüft die Allow-List und durchsucht den Quellcode nach verbotenen Aufrufen wie `ReadProcessMemory`, `OpenProcess`, Prozesslisten, Hooks oder schreibenden HTTP-Methoden.
- Stat-Tracking eigener Werte nennt Riot ausdrücklich als erlaubten Anwendungsfall.

Hinweis: Die LCU wird von Riot geduldet, aber nicht offiziell unterstützt. Endpoints können sich also ohne Ankündigung ändern. Wer die App an andere weitergibt, muss sie laut Riot-Richtlinien im Developer Portal registrieren.

## Selbst bauen

Voraussetzung ist [MSYS2](https://www.msys2.org/) mit dem UCRT64-Compiler (`pacman -S mingw-w64-ucrt-x86_64-gcc`). Für den Installer zusätzlich [NSIS](https://nsis.sourceforge.io/).

```powershell
.\build.ps1
```

Das baut `build\Challengewerk.exe` und führt die Tests aus. Mit `.\build.ps1 -Installer` entsteht zusätzlich `dist\Challengewerk-Setup-<Version>.exe`.

Aufbau: `src/core.*` enthält den Client-Zugriff, den JSON-Parser, das Challenge-Modell und die Einstellungen. `src/main.cpp` ist die Oberfläche. `installer/challengewerk.nsi` ist das Installer-Skript. `tools/make-shortcut.ps1` legt eine Desktop-Verknüpfung auf `build\Challengewerk.exe` an. Optional mit Node.js: `node tools/make-icon.js` erzeugt das Icon neu, `node test/make-sample.js` die Beispieldaten.

## Test-Modus

Umgebungsvariablen:

- `CHALLENGEWERK_DEMO=1`: Beispieldaten aus `test/sample.json` statt des Clients
- `CHALLENGEWERK_DATA`: eigener Ordner für Einstellungen und Cache
- `CHALLENGEWERK_SNAPSHOT`: Pfad für einen PNG-Screenshot. Die App zeichnet dann unsichtbar und beendet sich danach.
- `CHALLENGEWERK_STEPS`: Schritte vor dem Screenshot, getrennt durch `;;`, z. B. `load;;click mode 4;;type snow;;shot a.png;;dump`. Weitere Schritte: `wait N`, `icons`, `hover`, `clickxy X Y`, `key ESC`, `wheel N`, `scroll Y`, `hits`, `dumpall` (alle Challenges als Text), `bench N`
- `CHALLENGEWERK_SIZE=1280x820`, `CHALLENGEWERK_DPI=144`: Fenstergröße und Skalierung für Screenshots

## Lizenz & Rechtliches

Der Code steht unter der [MIT-Lizenz](LICENSE).

Challengewerk isn't endorsed by Riot Games and doesn't reflect the views or opinions of Riot Games or anyone officially involved in producing or managing Riot Games properties. Riot Games, and all associated properties are trademarks or registered trademarks of Riot Games, Inc.
