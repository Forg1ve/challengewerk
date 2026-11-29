'use strict';
// Generates test/sample.json – fictional data shaped like the LCU's /lol-challenges/v1/challenges/local-player.
const fs = require('fs');
const path = require('path');

const L = ['IRON', 'BRONZE', 'SILVER', 'GOLD', 'PLATINUM', 'DIAMOND', 'MASTER'];
let id = 100000;
function ch(name, description, category, gameModes, steps, current, extra = {}) {
  const thresholds = {};
  L.forEach((l, i) => { if (steps[i] != null) thresholds[l] = { value: steps[i], rewards: [] }; });
  let cur = 'NONE', curT = 0, next = null, nextT = 0;
  L.forEach((l, i) => {
    if (steps[i] == null) return;
    if (current >= steps[i]) { cur = l; curT = steps[i]; } else if (!next) { next = l; nextT = steps[i]; }
  });
  return {
    id: ++id, name, description, descriptionShort: description, category, gameModes,
    currentLevel: cur, currentValue: current, currentThreshold: curT, nextLevel: next || '', nextThreshold: nextT,
    thresholds, isCapstone: false, parentName: extra.parent || '', retireTimestamp: 0, idListType: 'NONE', pointsAwarded: 0, ...extra,
  };
}
const SR = ['CLASSIC'], ARAM = ['ARAM'], ARENA = ['CHERRY'], ALL = ['CLASSIC', 'ARAM', 'CHERRY', 'URF'];
const list = [
  ch('ARAM Warrior', 'Get takedowns in ARAM', 'VETERANCY', ARAM, [100, 300, 750, 1500, 3000, 6000, 10000], 2710, { parent: 'ARAM Authority' }),
  ch('ARAM Legend', 'Earn S- or higher grades in ARAM games', 'EXPERTISE', ARAM, [1, 5, 15, 30, 60, 100, 150], 27, { parent: 'ARAM Authority' }),
  ch('Bad Medicine', 'Kill enemies who recently picked up a health relic in ARAM', 'IMAGINATION', ARAM, [5, 15, 40, 80, 150, 250, 400], 131),
  ch('Snow Day', 'Hit snowballs on champions in ARAM', 'IMAGINATION', ARAM, [10, 50, 150, 300, 600, 1200, 2000], 588),
  ch('Arena Champion Ocean', 'Win Arena games with different champions', 'COLLECTION', ARENA, [1, 5, 10, 20, 35, 50, 60], 9, { parent: 'Arena Authority', idListType: 'CHAMPION', completedIds: [1, 22, 51, 103, 157, 266, 412, 555, 888] }),
  ch('Adapt to All Situations', 'Take first place in Arena games with different champions', 'COLLECTION', ARENA, [1, 5, 10, 20, 30, 45, 60], 4, { parent: 'Arena Authority' }),
  ch('Same Penguin, Different Day', 'Place in the top 4 in Arena', 'VETERANCY', ARENA, [5, 20, 50, 100, 200, 350, 500], 184),
  ch('Solo Carry', 'Deal more than 40% of your team\'s damage in Ranked Solo/Duo games', 'EXPERTISE', SR, [1, 3, 8, 15, 30, 50, 80], 14, { parent: 'Summoner\'s Rift Specialist' }),
  ch('Ranked Climber', 'Win games in Ranked Solo/Duo or Ranked Flex', 'VETERANCY', SR, [5, 20, 50, 100, 200, 400, 700], 95),
  ch('Flex Your Teamwork', 'Win Ranked Flex games with a premade group of five', 'TEAMWORK', SR, [1, 5, 15, 30, 60, 100, 150], 0),
  ch('Lane Dominance', 'Have 20% more gold and XP than your lane opponent at 14 minutes on Summoner\'s Rift', 'EXPERTISE', SR, [5, 20, 50, 100, 200, 400, 700], 196),
  ch('Dragon Hoarder', 'Secure Dragon Soul on Summoner\'s Rift', 'TEAMWORK', SR, [3, 10, 25, 50, 100, 200, 350], 49),
  ch('Bot Basher', 'Win Co-op vs. AI games', 'VETERANCY', SR, [5, 15, 40, 80, 150, 300, 500], 37),
  ch('Robot Rumble', 'Get takedowns in Co-op vs. AI games', 'VETERANCY', SR, [50, 200, 500, 1000, 2000, 4000, 7000], 412),
  ch('Quick Thinker', 'Win Swiftplay games', 'VETERANCY', ['SWIFTPLAY'], [3, 10, 25, 50, 100, 200, 350], 22),
  ch('Ultra Rapid', 'Win games of URF', 'VETERANCY', ['URF'], [1, 5, 15, 30, 60, 100, 150], 3),
  ch('Jack of All Champs', 'Win a game with different champions', 'COLLECTION', [], [10, 30, 60, 100, 130, 150, 170], 141, { idListType: 'CHAMPION', completedIds: [1, 22, 51, 64, 86, 99, 103, 157, 236, 266, 412, 555] }),
  ch('Master Yourself', 'Earn Mastery points on different champions', 'COLLECTION', [], [10, 30, 60, 90, 120, 150, 172], 172),
  ch('Wardrobe Expansion', 'Collect skins', 'COLLECTION', [], [10, 30, 60, 100, 150, 250, 400], 74),
  ch('All Random All Champions', 'Get an S grade with different champions in ARAM', 'COLLECTION', ARAM, [5, 20, 40, 70, 100, 130, 172], 0, { idListType: 'CHAMPION', availableIds: [1, 22, 51, 64, 86] }),
  ch('Invincible', 'Win games without dying in any mode', 'EXPERTISE', ALL, [1, 3, 8, 15, 30, 50, 80], 6),
  ch('Perfectionist', 'Get the fewest deaths per game (lower is better)', 'EXPERTISE', SR, [8, 7, 6, 5, 4, 3, 2], 5.4, { isReverseDirection: true, currentLevel: 'SILVER', currentThreshold: 6, nextLevel: 'GOLD', nextThreshold: 5 }),
  ch('Old Era Legend', 'Retired seasonal challenge', 'LEGACY', SR, [1, 2, 3, 4, 5, 6, 7], 2, { retireTimestamp: 1700000000000 }),
];
// A ladder (Grandmaster+) challenge
list.push({ ...ch('Kill Streak King', 'Get pentakills on Summoner\'s Rift', 'EXPERTISE', SR, [1, 2, 4, 7, 10, 15, 20], 23), currentLevel: 'MASTER', nextLevel: 'GRANDMASTER', nextThreshold: 0, position: 4821, percentile: 0.0004 });

const CHAMPS = [[1,'Annie'],[22,'Ashe'],[51,'Caitlyn'],[64,'Lee Sin'],[86,'Garen'],[99,'Lux'],[103,'Ahri'],[157,'Yasuo'],[236,'Lucian'],[266,'Aatrox'],[412,'Thresh'],[555,'Pyke'],[888,'Renata Glasc'],[901,'Smolder'],[902,'Milio'],[910,'Hwei'],[950,'Naafiri'],[200,"Bel'Veth"],[233,'Briar'],[799,'Ambessa']];
const out = {
  champions: CHAMPS.map(([id, name]) => ({ id, name, alias: name.replace(/W/g, '') })),
  summoner: { gameName: 'Demo Spieler', tagLine: 'EUW', level: 412 },
  summary: { level: 'PLATINUM', points: 18450, title: 'Rift Explorer' },
  challenges: Object.fromEntries(list.map(c => [c.id, c])),
};
fs.writeFileSync(path.join(__dirname, 'sample.json'), JSON.stringify(out, null, 1));
console.log('sample.json:', list.length, 'challenges');
