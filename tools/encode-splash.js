"use strict";
/* Encodes a splash text for splash.json (base32 + XOR, same mask the app
   decodes at boot). Usage: node tools/encode-splash.js "texto" */
const MASK = Buffer.from("xpr-splash-2026", "utf8");
const ALPH = "ABCDEFGHIJKLMNOPQRSTUVWXYZ234567";

function encode(text) {
  const raw = Buffer.from(String(text), "utf8");
  const xored = Buffer.alloc(raw.length);
  for (let i = 0; i < raw.length; i++) xored[i] = raw[i] ^ MASK[i % MASK.length];
  let bits = 0;
  let value = 0;
  let out = "";
  for (const byte of xored) {
    value = (value << 8) | byte;
    bits += 8;
    while (bits >= 5) {
      out += ALPH[(value >>> (bits - 5)) & 31];
      bits -= 5;
    }
  }
  if (bits > 0) out += ALPH[(value << (5 - bits)) & 31];
  return out;
}

const text = process.argv.slice(2).join(" ");
if (!text) {
  console.log('Uso: node tools/encode-splash.js "texto"');
  process.exit(1);
}
console.log(encode(text));
