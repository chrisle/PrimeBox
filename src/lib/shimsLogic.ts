// Exact hardware translation mathematics ported from scripts/shims/knobshim2.c and fbshim-tsc.c

export const OP_CODES = {
  OP_PRESS: 0,
  OP_RELEASE: 2,
  OP_ROTATE: 4,
  OP_VALUE: 5,
} as const;

export interface KeyEventLog {
  id: number;
  sourceLabel: string;
  midiDesc: string;
  keycode: number;
  keyName: string;
  op: number;
  opName: string;
  channel: number;
  param: number;
  fval: number;
  lval: number;
  seqinjectCmd: string;
}

export function decodeBrowseEncoder(rawCcVal: number, knobScale = 1) {
  const delta = rawCcVal >= 64 ? rawCcVal - 128 : rawCcVal;
  return {
    delta,
    scaled: delta * knobScale,
  };
}

export function decodePitchFader14Bit(pos14: number) {
  const clamped = Math.max(0, Math.min(0x3fff, Math.round(pos14)));
  const norm = (0x2000 - clamped) / 8192.0; // -1..+1 (note: avoids historical 0x2000f integer bug!)
  const v10 = Math.round((norm + 1.0) * 511.5);
  const ccHi = (clamped >> 7) & 0x7f;
  const ccLo = clamped & 0x7f;
  return { clamped, norm, v10, ccHi, ccLo };
}

export function decodeMixerCc7Bit(ccVal: number) {
  const clamped = Math.max(0, Math.min(127, Math.round(ccVal)));
  const v10 = Math.floor((clamped * 1023) / 127);
  const fval = v10 / 1023.0;
  return { clamped, v10, fval };
}

export function decodeJogDelta(deltaCounts: number, dtMs: number, ppr = 128, reverse = false) {
  const signedDelta = reverse ? -deltaCounts : deltaCounts;
  const dtSec = Math.max(0.004, dtMs / 1000.0);
  const revs = signedDelta / ppr;
  const speed = Math.max(-8.0, Math.min(8.0, revs / dtSec));
  return { signedDelta, speed };
}

export type PlayerTouchModel = 'rx3' | 'xz';
export type TouchProtocol = 'tsc2007' | 'ak4187';

export interface TouchTranslationResult {
  model: PlayerTouchModel;
  protocol: TouchProtocol;
  rawX: number;
  rawY: number;
  portraitX: number;
  portraitY: number;
  logicalX: number;
  logicalY: number;
  rx3RawX: number;
  rx3RawY: number;
  calibratedX: number;
  calibratedY: number;
  packetHex: string;
  debounceFrames: number;
  hitRegion: string | null;
}

export interface BrowseHitRegion {
  name: string;
  xMin: number;
  xMax: number;
  yMin: number;
  yMax: number;
  action: string;
  keycode: string;
}

export const BROWSE_HIT_REGIONS: BrowseHitRegion[] = [
  { name: 'KeyboardAppear', xMin: 175, xMax: 887, yMin: 11, yMax: 44, action: 'Search bar', keycode: '0x02a0' },
  { name: 'KeywordAllClear', xMin: 728, xMax: 758, yMin: 12, yMax: 62, action: 'Clear search', keycode: '0x02a1' },
  { name: 'InfoBtn', xMin: 1180, xMax: 1260, yMin: 10, yMax: 57, action: 'INFO panel', keycode: '0x02a9' },
  { name: 'ListScroll', xMin: 100, xMax: 737, yMin: 49, yMax: 756, action: 'Track list (tap + drag)', keycode: '0x02b2' },
  { name: 'ListLayerDown', xMin: 737, xMax: 1280, yMin: 100, yMax: 705, action: 'Right column', keycode: '0x02b3' },
  { name: 'CategoryBtn', xMin: 0, xMax: 100, yMin: 0, yMax: 748, action: 'Left category sidebar', keycode: '0x02b4' },
  { name: 'TimeMode1', xMin: 18, xMax: 97, yMin: 713, yMax: 784, action: 'Deck 1 Time/Remain', keycode: '0x410a' },
  { name: 'TimeMode2', xMin: 658, xMax: 737, yMin: 713, yMax: 784, action: 'Deck 2 Time/Remain', keycode: '0x410a' },
];

export function translateEvdevTouch(
  rawX: number,
  rawY: number,
  maxRange: number,
  rotDeg: 0 | 90 | 180 | 270,
  isNewContact: boolean,
  model: PlayerTouchModel = 'rx3',
  protocol: TouchProtocol = model === 'xz' ? 'ak4187' : 'tsc2007',
): TouchTranslationResult {
  const span = Math.max(256, Math.round(maxRange));
  const rx = Math.max(0, Math.min(span - 1, Math.round(rawX)));
  const ry = Math.max(0, Math.min(span - 1, Math.round(rawY)));

  const physW = rotDeg === 90 || rotDeg === 270 ? 800 : 1280;
  const physH = rotDeg === 90 || rotDeg === 270 ? 1280 : 800;

  const px = Math.floor((rx * physW) / span);
  const py = Math.floor((ry * physH) / span);

  const landW = rotDeg === 90 || rotDeg === 270 ? physH : physW;
  const landH = rotDeg === 90 || rotDeg === 270 ? physW : physH;

  let landX = px;
  let landY = py;
  if (rotDeg === 90) {
    landX = landW - 1 - py;
    landY = px;
  } else if (rotDeg === 180) {
    landX = landW - 1 - px;
    landY = landH - 1 - py;
  } else if (rotDeg === 270) {
    landX = py;
    landY = landH - 1 - px;
  }

  const logW = model === 'xz' ? 800 : 1280;
  const logH = model === 'xz' ? 480 : 800;

  let outW = landW;
  let outH = landH;
  if (logW !== landW || logH !== landH) {
    if (landW * logH <= landH * logW) {
      outW = landW;
      outH = Math.floor((landW * logH) / logW);
    } else {
      outH = landH;
      outW = Math.floor((landH * logW) / logH);
    }
  }
  const offX = Math.floor((landW - outW) / 2);
  const offY = Math.floor((landH - outH) / 2);
  const vx = Math.max(0, Math.min(outW - 1, landX - offX));
  const vy = Math.max(0, Math.min(outH - 1, landY - offY));

  const screenX = Math.max(0, Math.min(logW - 1, Math.floor((vx * logW) / outW)));
  const screenY = Math.max(0, Math.min(logH - 1, Math.floor((vy * logH) / outH)));

  let outX: number;
  let outY: number;
  if (model === 'xz' || protocol === 'ak4187') {
    if (protocol === 'ak4187') {
      outX = 824 + Math.floor(((logW - 1 - screenX) * 3208) / (logW - 1));
      outY = 925 + Math.floor((screenY * 3056) / (logH - 1));
    } else {
      outX = 77 + Math.floor(((logW - 1 - screenX) * 3900) / (logW - 1));
      outY = 90 + Math.floor((screenY * 3864) / (logH - 1));
    }
  } else {
    outX = Math.max(0, Math.min(logW - 1, logW - 1 - screenX));
    outY = Math.max(0, Math.min(logH - 1, screenY));
  }

  const buf = [
    0x01,
    0x00,
    outX & 0xff,
    (outX >> 8) & 0xff,
    outY & 0xff,
    (outY >> 8) & 0xff,
  ];
  const packetHex = buf.map((b) => b.toString(16).padStart(2, '0')).join(' ');

  const matched =
    model === 'rx3'
      ? BROWSE_HIT_REGIONS.find(
          (r) => screenX >= r.xMin && screenX <= r.xMax && screenY >= r.yMin && screenY <= r.yMax,
        )
      : undefined;

  return {
    model,
    protocol,
    rawX: rx,
    rawY: ry,
    portraitX: px,
    portraitY: py,
    logicalX: screenX,
    logicalY: screenY,
    rx3RawX: outX,
    rx3RawY: outY,
    calibratedX: screenX,
    calibratedY: screenY,
    packetHex,
    debounceFrames: isNewContact ? 2 : 1,
    hitRegion: matched ? `${matched.name} (${matched.action}, ${matched.keycode})` : null,
  };
}

export function translateIli2117Touch(rawX: number, rawY: number, isNewContact: boolean): TouchTranslationResult {
  return translateEvdevTouch(rawX, rawY, 2048, 90, isNewContact);
}

