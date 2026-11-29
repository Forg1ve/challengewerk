# Challengewerk

Zeigt deine League-of-Legends-Challenges nach Spielmodus: welche noch offen sind und bei welchen du am nächsten an der nächsten Stufe bist.

## Installation

Lade `Challengewerk-Setup-x.y.z.exe` unter **Releases** herunter und führe die Datei aus. Der Installer legt eine Verknüpfung auf dem Desktop und im Startmenü an. Weil die .exe nicht signiert ist, kann Windows SmartScreen warnen. Dann auf „Weitere Informationen“ → „Trotzdem ausführen“ klicken.

Selbst bauen: `npm run dist`. Der Installer landet in `dist\`.

## Start (Entwicklung)

- Desktop-Verknüpfung **Challengewerk**, oder `npm start`
- Demo ohne League: `npm run demo`
- Tests: `npm test`

Vorher den League-Client starten und anmelden, dann auf **Aktualisieren** klicken.

## Modi

Alle · Ranked Solo/Duo & Flex · Summoner's Rift · Swiftplay · ARAM · Arena · Bot Games (Koop vs. KI) · Rotierende Modi (URF, Swarm, …) · Modusunabhängig/Sammlung

Die Zuordnung nutzt das Feld `gameModes` des Clients (`CLASSIC`, `ARAM`, `KIWI*`, `CHERRY` = Arena, `SWIFTPLAY`, `STRAWBERRY` = Swarm) und Stichwörter in der Beschreibung (Englisch und Deutsch), zum Beispiel „Ranked“ oder „Co-op vs. AI“. Eine Challenge, die in mehreren Modi zählt, erscheint in jeder dieser Kategorien.

## Ziel-Stufe

In der Werkzeugleiste kannst du mit **„Ziel: bis …“** die Stufen oberhalb deines Ziels ausblenden, zum Beispiel „bis Diamant“. Das gilt für alle Ansichten: Liste, Zähler der Kategorien und „Am nächsten dran“. Challenges, die das Ziel schon erreicht haben, zählen dann als erledigt und stehen unter „Maximiert“. Die Einstellung bleibt gespeichert.

## Champion-Listen

Bei Challenges, die verschiedene Champions verlangen (z. B. „Invincible“ oder „All Random All Champions“), zeigt ein Button wie **✓ 22 · 151 fehlen** an, wie viele Champions schon zählen und wie viele noch fehlen. Ein Klick klappt alle Champions mit Icons auf: zuerst die fehlenden (grau), dann die bereits abgehakten (grün mit ✓). Über das Suchfeld findest du einzelne Champions. Die Namen und Icons stammen aus dem Asset-Speicher des League-Clients und werden in `%APPDATA%\challengewerk\icons` zwischengespeichert. So funktionieren sie auch während eines Matches oder ohne laufenden Client.

## Warum das Vanguard-konform ist

Grundlage sind die Riot-Regeln ([Third-Party Applications](https://support.riotgames.com/en-us/riot/events/third-party-applications), [Vanguard FAQ](https://www.riotgames.com/en/DevRel/vanguard-faq), [Memory-Access-Sperre ab 06.10.2026](https://support.riotgames.com/en-us/riot/performance/game-memory-access-removed-for-third-party-apps)):

- **Kein Zugriff auf Spielspeicher, Prozesse oder Spieldateien.** Die App liest nur die `lockfile`, die der League-Client selbst in seinen Installationsordner schreibt. Sie listet keine Prozesse auf und liest keine Kommandozeilen.
- **Nur die lokale Client-API (LCU)** auf `127.0.0.1`, nur per `GET` und nur über eine Allow-List aus 6 lesenden Endpoints (`src/lcu.js`): Challenges, Spieler, Spielphase, Champion-Namen und Champion-Icons. Riot sagt dazu: *„Apps developed using the LCU … are still expected to work.“*
- **Kein Overlay, keine Injection, keine Automatisierung**, keine Aktionen im Client.
- **Während eines Matches** wird nur die Spielphase abgefragt, sonst nichts.
- **Kein Internet:** Das Fenster kann nichts aus dem Netz laden.
- Stat-Tracking eigener Werte nennt Riot ausdrücklich als erlaubten Anwendungsfall.

Hinweis: Die LCU wird von Riot geduldet, aber nicht offiziell unterstützt. Endpoints können sich also ohne Ankündigung ändern. Wer die App an andere weitergibt, muss sie laut Riot-Richtlinien im Developer Portal registrieren.

## Test-Modus

Umgebungsvariablen: `CHALLENGEWERK_DEMO=1` (Beispieldaten aus `test/sample.json`), `CHALLENGEWERK_DATA` (eigener userData-Ordner), `CHALLENGEWERK_SNAPSHOT` (Pfad für einen PNG-Screenshot, danach beendet sich die App), `CHALLENGEWERK_STEPS` (JS-Schritte, getrennt durch `;;`, `wait N`).

## Lizenz & Rechtliches

Der Code steht unter der [MIT-Lizenz](LICENSE).

Challengewerk isn't endorsed by Riot Games and doesn't reflect the views or opinions of Riot Games or anyone officially involved in producing or managing Riot Games properties. Riot Games, and all associated properties are trademarks or registered trademarks of Riot Games, Inc.
