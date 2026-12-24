'use strict';
const fs = require('fs');
const zlib = require('zlib');

function parseArc(p) {
  const b = fs.readFileSync(p);
  const cnt = b.readUInt16LE(6);
  const out = {};
  for (let i = 0; i < cnt; i++) {
    const off = 12 + i * 80;
    const name = b.toString('ascii', off, off + 64).replace(/\0.*$/, '');
    const t = b.readUInt32LE(off + 64);
    const s = b.readUInt32LE(off + 68);
    const o = b.readUInt32LE(off + 76);
    out[name + '#' + t.toString(16).padStart(8, '0')] = zlib.inflateSync(b.subarray(o, o + s));
  }
  return out;
}

const origGq = parseArc('D:/Games/V0.20.0/runtime/data/romfs/nativeNX/loc/arc/quest/gq2.arc');
const donorMap = {};
for (const [k, v] of Object.entries(origGq)) {
  const m = k.match(/^loc\\.*questData_(\d+)/);
  if (!m) continue;
  donorMap[parseInt(m[1], 10)] = v[20]; /* map_id byte in cQuestData */
}

const qMap = {};
for (const mod of ['SanctuaryArena', 'SanctuaryHyper']) {
  const gq = parseArc(`D:/Games/V0.20.0/mods/${mod}/romfs/nativeNX/loc/arc/quest/gq2.arc`);
  for (const [k, v] of Object.entries(gq)) {
    const m = k.match(/^loc\\.*questData_(\d+)/);
    if (!m) continue;
    const qid = parseInt(m[1], 10);
    qMap[qid] = { em: v[100], sub: v[101], code: v[100] + 100 * v[101], hyp: v[103] };
  }
}

const csv = fs.readFileSync('D:/codex test/MHGU/SanctuaryArena/任务对照表.csv', 'utf8')
  .replace(/^\uFEFF/, '').trim().split(/\r?\n/);

const entries = [];
for (let i = 1; i < csv.length; i++) {
  const p = csv[i].split(',');
  if (p.length < 7) continue;
  const isHyper = p[0] === '狞猛' ? 1 : 0;
  const rank = parseInt(p[1].replace('G', ''), 10) || 1;
  const cn = p[2];
  const qid = parseInt(p[4], 10);
  const donor = parseInt(p[6], 10);
  const info = qMap[qid];
  if (!info) throw new Error('Missing qid ' + qid);
  const mapId = donorMap[donor] || 1;
  entries.push({ qid, donor, mapId, code: info.code, em: info.em, sub: info.sub, rank, isHyper, cn });
}

let h = `#pragma once
#include <stdint.h>

typedef struct ArenaQuestEntry {
    uint32_t quest_id;
    uint32_t donor_quest_id;
    uint16_t monster_code; /* em_id + 100 * sub_id */
    uint8_t  em_id;
    uint8_t  sub_id;
    uint8_t  donor_map_id; /* Original G-rank quest map_id for map-theme fallback */
    uint8_t  g_rank;       /* 1..4 */
    uint8_t  is_hyper;     /* 0=regular, 1=hyper */
    const char *cn_name;
} ArenaQuestEntry;

#define ARENA_QUEST_COUNT ${entries.length}

static const ArenaQuestEntry kArenaQuests[ARENA_QUEST_COUNT] = {
`;

for (const e of entries) {
  h += `    { ${e.qid}u, ${e.donor}u, ${e.code}u, ${e.em}u, ${e.sub}u, ${e.mapId}u, ${e.rank}u, ${e.isHyper}u, ${JSON.stringify(e.cn)} },\n`;
}
h += `};\n`;

fs.writeFileSync('D:/Games/mhgu_mod_dev/src/shared/arena_roster.h', h, 'utf8');
console.log(`Generated arena_roster.h: ${entries.length} quests (${entries.filter(e => !e.isHyper).length} regular + ${entries.filter(e => e.isHyper).length} hyper).`);
