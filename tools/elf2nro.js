#!/usr/bin/env node
'use strict';

const fs = require('fs');
const path = require('path');

function alignUp(v, a) {
  return (v + a - 1) & ~(a - 1);
}

function loadKnownImports(refDir) {
  const known = new Set();
  for (const fname of ['forge.c', 'forge_imgui_thunks.inc']) {
    const p = path.join(refDir, fname);
    if (!fs.existsSync(p)) continue;
    const txt = fs.readFileSync(p, 'utf8');
    const re = /HLE_FUNC\("([^"]+)"/g;
    let m;
    while ((m = re.exec(txt)) !== null) known.add(m[1]);
  }
  // Standard malloc/free/memcpy/etc. provided by sdk or forge_alloc_import
  for (const s of ['malloc', 'calloc', 'realloc', 'free', 'memcpy', 'memmove', 'memset', 'memcmp', 'strlen', 'strcmp', 'strncmp', 'snprintf', 'vsnprintf', 'sqrtf', 'sinf', 'cosf', 'fabsf', 'floorf', 'ceilf']) {
    known.add(s);
  }
  return known;
}

function main() {
  const args = process.argv.slice(2);
  if (args.length < 2) {
    console.error('Usage: node elf2nro.js <input.elf> <output.nro>');
    process.exit(1);
  }
  const elfPath = args[0];
  const nroPath = args[1];
  const elf = fs.readFileSync(elfPath);

  if (elf.readUInt32BE(0) !== 0x7f454c46 || elf[4] !== 1 || elf[5] !== 1) {
    throw new Error('Input is not 32-bit little-endian ELF');
  }
  const e_phoff = elf.readUInt32LE(28);
  const e_phentsize = elf.readUInt16LE(42);
  const e_phnum = elf.readUInt16LE(44);

  const loads = [];
  for (let i = 0; i < e_phnum; i++) {
    const off = e_phoff + i * e_phentsize;
    const p_type = elf.readUInt32LE(off + 0);
    if (p_type !== 1) continue; // PT_LOAD
    loads.push({
      p_offset: elf.readUInt32LE(off + 4),
      p_vaddr:  elf.readUInt32LE(off + 8),
      p_filesz: elf.readUInt32LE(off + 16),
      p_memsz:  elf.readUInt32LE(off + 20),
      p_flags:  elf.readUInt32LE(off + 24),
    });
  }
  loads.sort((a, b) => a.p_vaddr - b.p_vaddr);
  if (loads.length !== 3) {
    throw new Error(`Expected exactly 3 PT_LOAD segments (text, rodata, data+bss), got ${loads.length}`);
  }

  const textSeg = loads[0];
  const roSeg   = loads[1];
  const dataSeg = loads[2];

  const textOff  = textSeg.p_vaddr;
  const textSize = alignUp(textSeg.p_filesz, 0x1000);
  const roOff    = roSeg.p_vaddr;
  const roSize   = alignUp(roSeg.p_filesz, 0x1000);
  const dataOff  = dataSeg.p_vaddr;
  const dataSize = alignUp(dataSeg.p_filesz, 0x1000);
  const imageEnd = dataOff + dataSize;
  const memEnd   = alignUp(dataSeg.p_vaddr + dataSeg.p_memsz, 0x1000);
  const bssSize  = Math.max(0, memEnd - imageEnd);

  if (textOff !== 0) throw new Error(`text segment must start at 0, got 0x${textOff.toString(16)}`);
  if ((roOff & 0xfff) || (dataOff & 0xfff)) throw new Error('Segments must be 0x1000-aligned');

  const nro = Buffer.alloc(imageEnd);
  for (const s of loads) {
    elf.copy(nro, s.p_vaddr, s.p_offset, s.p_offset + s.p_filesz);
  }

  // Verify NRO0 magic & MOD0 magic
  if (nro.toString('ascii', 0x10, 0x14) !== 'NRO0') {
    throw new Error('Missing NRO0 magic at +0x10');
  }
  const mod0Off = nro.readUInt32LE(0x04);
  if (mod0Off + 8 > imageEnd || nro.toString('ascii', mod0Off, mod0Off + 4) !== 'MOD0') {
    throw new Error(`Invalid MOD0 at 0x${mod0Off.toString(16)}`);
  }

  // Patch NRO0 header fields
  nro.writeUInt32LE(imageEnd, 0x18);
  nro.writeUInt32LE(textOff,  0x20);
  nro.writeUInt32LE(textSize, 0x24);
  nro.writeUInt32LE(roOff,    0x28);
  nro.writeUInt32LE(roSize,   0x2c);
  nro.writeUInt32LE(dataOff,  0x30);
  nro.writeUInt32LE(dataSize, 0x34);
  nro.writeUInt32LE(bssSize,  0x38);

  // Validate dynamic table, DT_HASH, symbols, and relocations exactly like loader.c
  const dynOff = mod0Off + nro.readInt32LE(mod0Off + 4);
  let symtab = 0, strtab = 0, strsz = 0, hash = 0;
  const relTables = [];
  for (let p = dynOff; p + 8 <= imageEnd; p += 8) {
    const tag = nro.readInt32LE(p);
    const val = nro.readUInt32LE(p + 4);
    if (tag === 0) break;
    if (tag === 4) hash = val;
    else if (tag === 5) strtab = val;
    else if (tag === 6) symtab = val;
    else if (tag === 10) strsz = val;
    else if (tag === 17) relTables.push({ off: val, sz: 0, kind: 'DT_REL' });
    else if (tag === 18 && relTables.length) relTables[relTables.length - 1].sz = val;
    else if (tag === 23) relTables.push({ off: val, sz: 0, kind: 'DT_JMPREL' });
    else if (tag === 2 && relTables.length) {
      const jt = relTables.find(r => r.kind === 'DT_JMPREL');
      if (jt) jt.sz = val;
    }
  }
  if (!hash || !symtab || !strtab || !strsz) {
    throw new Error(`Missing required dynamic table entries (hash=${hash}, symtab=${symtab}, strtab=${strtab}, strsz=${strsz})`);
  }
  const nsyms = nro.readUInt32LE(hash + 4);
  const known = loadKnownImports(path.resolve(__dirname, '..', 'ref'));
  const imports = [];
  const exportsList = [];
  const unknownImports = [];

  for (let i = 1; i < nsyms; i++) {
    const so = symtab + i * 16;
    const nameOff = nro.readUInt32LE(so);
    const info = nro[so + 12];
    const shndx = nro.readUInt16LE(so + 14);
    const bind = info >> 4;
    let end = strtab + nameOff;
    while (end < strtab + strsz && nro[end] !== 0) end++;
    const name = nro.toString('utf8', strtab + nameOff, end);
    if (shndx === 0) {
      imports.push({ name, weak: bind === 2 });
      if (!known.has(name) && bind !== 2) unknownImports.push(name);
    } else if (name.startsWith('forge_on')) {
      exportsList.push(name);
    }
  }

  // Check relocation types supported by loader.c (0, 2, 19, 21, 22, 23)
  const supportedRelocs = new Set([0, 2, 19, 21, 22, 23]);
  let relocCount = 0;
  for (const rt of relTables) {
    for (let p = rt.off; p + 8 <= rt.off + rt.sz; p += 8) {
      const rInfo = nro.readUInt32LE(p + 4);
      const rType = rInfo & 0xff;
      if (!supportedRelocs.has(rType)) {
        throw new Error(`Unsupported ARM relocation type ${rType} in ${rt.kind}`);
      }
      relocCount++;
    }
  }

  fs.mkdirSync(path.dirname(nroPath), { recursive: true });
  fs.writeFileSync(nroPath, nro);

  console.log(`[elf2nro] Built ${path.basename(nroPath)}: ${nro.length} bytes (text=0x${textSize.toString(16)} ro=0x${roSize.toString(16)} data=0x${dataSize.toString(16)} bss=0x${bssSize.toString(16)})`);
  console.log(`[elf2nro] MOD0=0x${mod0Off.toString(16)} dyn=0x${dynOff.toString(16)} nsyms=${nsyms} relocs=${relocCount}`);
  console.log(`[elf2nro] Forge exports: ${exportsList.join(', ') || '(none)'}`);
  console.log(`[elf2nro] Imports (${imports.length}): ${imports.map(x => x.weak ? `${x.name}[weak]` : x.name).join(', ')}`);
  if (unknownImports.length > 0) {
    console.warn(`[elf2nro] WARNING: Unrecognized non-weak imports: ${unknownImports.join(', ')}`);
  }
}

main();
