import crypto from 'node:crypto';

const SECTOR = 512;
const TRAILER = 16;

export interface UpdDecryptResult {
  ok: boolean;
  error?: string;
  keyPreview: string;
  keyLengthUsed: number;
  bodyBytes: number;
  sectorCount: number;
  trailerHex: string;
  trailerLabel: string;
  trailerCrcHex: string;
  isoCd001Found: boolean;
  isoVolumeId: string;
  outputMd5: string;
  outputData?: Buffer;
}

function buildEffectiveKey(keyfile: Buffer): { key32: Buffer; keyLengthUsed: number; keyPreview: string } {
  const nlIdx = keyfile.indexOf(0x0a);
  const firstLine = nlIdx >= 0 ? keyfile.subarray(0, nlIdx) : keyfile;
  const keyLengthUsed = Math.min(firstLine.length, 31);
  const key32 = Buffer.alloc(32, 0);
  firstLine.copy(key32, 0, 0, keyLengthUsed);

  const rawText = firstLine.subarray(0, keyLengthUsed).toString('utf8');
  const keyPreview =
    rawText.length <= 8
      ? rawText
      : `${rawText.slice(0, 4)}...${rawText.slice(-4)} (${keyLengthUsed}B)`;

  return { key32, keyLengthUsed, keyPreview };
}

function parseTrailer(trailer: Buffer) {
  const trailerHex = trailer.toString('hex');
  const labelSlice = trailer.subarray(0, 12);
  const nul = labelSlice.indexOf(0);
  const trailerLabel = (nul >= 0 ? labelSlice.subarray(0, nul) : labelSlice)
    .toString('ascii')
    .replace(/[^\x20-\x7e]/g, '');
  const trailerCrcHex = trailer.subarray(12, 16).toString('hex');
  return { trailerHex, trailerLabel, trailerCrcHex };
}

export function decryptUpdBuffer(input: Buffer, keyfile: Buffer): UpdDecryptResult {
  const { key32, keyLengthUsed, keyPreview } = buildEffectiveKey(keyfile);

  if (input.length < TRAILER) {
    return {
      ok: false,
      error: `Input too small (${input.length} bytes < ${TRAILER}-byte trailer).`,
      keyPreview,
      keyLengthUsed,
      bodyBytes: 0,
      sectorCount: 0,
      trailerHex: input.toString('hex'),
      trailerLabel: '',
      trailerCrcHex: '',
      isoCd001Found: false,
      isoVolumeId: '',
      outputMd5: '',
    };
  }

  const bodyLen = input.length - TRAILER;
  const trailer = input.subarray(bodyLen);
  const { trailerHex, trailerLabel, trailerCrcHex } = parseTrailer(trailer);

  if (bodyLen % SECTOR !== 0) {
    return {
      ok: false,
      error: `Body size ${bodyLen} is not 512-byte aligned; not a valid XDJ-RX3 .UPD.`,
      keyPreview,
      keyLengthUsed,
      bodyBytes: bodyLen,
      sectorCount: 0,
      trailerHex,
      trailerLabel,
      trailerCrcHex,
      isoCd001Found: false,
      isoVolumeId: '',
      outputMd5: '',
    };
  }

  const sectorCount = bodyLen / SECTOR;
  const out = Buffer.allocUnsafe(bodyLen);
  const iv = Buffer.alloc(16, 0);

  for (let sector = 0; sector < sectorCount; sector++) {
    iv.writeUInt32LE(sector >>> 0, 0);
    const decipher = crypto.createDecipheriv('aes-256-cbc', key32, iv);
    decipher.setAutoPadding(false);
    const chunk = input.subarray(sector * SECTOR, (sector + 1) * SECTOR);
    const dec1 = decipher.update(chunk);
    const dec2 = decipher.final();
    const combined = dec2.length ? Buffer.concat([dec1, dec2]) : dec1;
    combined.copy(out, sector * SECTOR);
  }

  const pvdOff = 64 * SECTOR;
  const isoCd001Found =
    out.length >= 65 * SECTOR && out.subarray(pvdOff + 1, pvdOff + 6).toString('ascii') === 'CD001';
  const isoVolumeId = isoCd001Found
    ? out.subarray(pvdOff + 40, pvdOff + 72).toString('ascii').trim()
    : '';
  const outputMd5 = crypto.createHash('md5').update(out).digest('hex');

  return {
    ok: true,
    keyPreview,
    keyLengthUsed,
    bodyBytes: bodyLen,
    sectorCount,
    trailerHex,
    trailerLabel,
    trailerCrcHex,
    isoCd001Found,
    isoVolumeId,
    outputMd5,
    outputData: out,
  };
}

export function generateSyntheticUpd(keyText: string, volumeId: string): Buffer {
  const { key32 } = buildEffectiveKey(Buffer.from(keyText, 'utf8'));
  const sectors = 66;
  const plain = Buffer.alloc(sectors * SECTOR, 0);
  const pvdOff = 64 * SECTOR;
  plain[pvdOff] = 0x01;
  Buffer.from('CD001', 'ascii').copy(plain, pvdOff + 1);
  plain[pvdOff + 6] = 0x01;
  const paddedVol = volumeId.slice(0, 32).padEnd(32, ' ');
  Buffer.from(paddedVol, 'ascii').copy(plain, pvdOff + 40);

  const enc = Buffer.alloc(sectors * SECTOR + TRAILER, 0);
  const iv = Buffer.alloc(16, 0);
  for (let s = 0; s < sectors; s++) {
    iv.writeUInt32LE(s >>> 0, 0);
    const cipher = crypto.createCipheriv('aes-256-cbc', key32, iv);
    cipher.setAutoPadding(false);
    const c1 = cipher.update(plain.subarray(s * SECTOR, (s + 1) * SECTOR));
    const c2 = cipher.final();
    const block = c2.length ? Buffer.concat([c1, c2]) : c1;
    block.copy(enc, s * SECTOR);
  }

  const trailerOff = sectors * SECTOR;
  Buffer.from('XDJRX3', 'ascii').copy(enc, trailerOff);
  enc.writeUInt32LE(0x12345678, trailerOff + 12);
  return enc;
}
