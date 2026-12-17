export const LOAD_BIAS = 0x8000;
export const STOCK_RBP_MD5 = '4f2efcfc0c9e3f539289f863acfddcc6';
export const PATCHED_RBP_MD5 = '3706c68f7242779d46afa09f35a39acf';

export interface RbpPatchSpec {
  va: number;
  oldWord: number;
  newWord: number;
  note: string;
}

export const RBP_PATCHES: RbpPatchSpec[] = [
  // base USB / browse / panel / startup fixes ("rbp-dbsfix" lineage)
  { va: 0x020af0, oldWord: 0x0a000022, newWord: 0xe1000000, note: 'dbsfix: short-circuit vendor startup check' },
  { va: 0x020afc, oldWord: 0xeb0490f4, newWord: 0xe1000000, note: 'dbsfix: short-circuit vendor startup call' },
  { va: 0x020b08, oldWord: 0x0a000013, newWord: 0xe1000000, note: 'dbsfix: short-circuit vendor startup branch' },
  { va: 0x020c54, oldWord: 0x003fe218, newWord: 0x64656d2f, note: "dbsfix: '/media/usb1/sda1' mount path string (1/5)" },
  { va: 0x020c58, oldWord: 0x02435738, newWord: 0x752f6169, note: 'dbsfix: mount path string (2/5)' },
  { va: 0x020c5c, oldWord: 0x024355e8, newWord: 0x2f316273, note: 'dbsfix: mount path string (3/5)' },
  { va: 0x020c60, oldWord: 0x004e3054, newWord: 0x31616473, note: 'dbsfix: mount path string (4/5)' },
  { va: 0x020c64, oldWord: 0x004d52c0, newWord: 0x004d5200, note: 'dbsfix: mount path string (5/5)' },
  { va: 0x159ce8, oldWord: 0xe5c9300f, newWord: 0xe320f000, note: 'dbsfix: NOP vendor status write' },
  { va: 0x2bb87c, oldWord: 0x012fff1e, newWord: 0xe1a00000, note: 'touch A/F: IReceptionForMAIN::startUp never early-returns' },
  { va: 0x2d6cb0, oldWord: 0x18bd8038, newWord: 0xe1a00000, note: 'touch D: TouchPanel::openDevice never bails' },
  { va: 0x31ddb0, oldWord: 0x1a000014, newWord: 0xe1a00000, note: 'touch E: startUp never bails on panel flag' },
  { va: 0x31ddb8, oldWord: 0x0a00000e, newWord: 0xeaffffff, note: 'touch B: startUp skips failing internal init' },
  { va: 0x366530, oldWord: 0x1a000004, newWord: 0xea000004, note: 'touch G: PanelComPeerLinux::postMessage deadlock fix' },

  // code cave used by the browse/USB routing patches
  { va: 0x09b678, oldWord: 0x00000000, newWord: 0xe3a01000, note: 'usb: code cave (mov r1,#0)' },
  { va: 0x09b67c, oldWord: 0x00000000, newWord: 0xea0b8337, note: 'usb: code cave branch -> setBrowseMode(12)' },

  // key dispatch / throw-hardening ("rbp-fixthrow" lineage)
  { va: 0x2cf7a0, oldWord: 0xe3a00004, newWord: 0xe8bd8070, note: 'fixthrow: UiTimer throw path -> pop/return' },
  { va: 0x366cd0, oldWord: 0xe3a01002, newWord: 0xe3001802, note: 'fixthrow: socketpair() non-blocking' },
  { va: 0x3779c0, oldWord: 0xe92d4ff8, newWord: 0xe12fff1e, note: 'notimer: UiTimer callback -> immediate return (bx lr)' },
  { va: 0x37ad90, oldWord: 0x0a00014b, newWord: 0x0a000007, note: 'fixthrow: KeyInput dispatch slot search (1/3)' },
  { va: 0x37ad94, oldWord: 0xe5900004, newWord: 0xea000019, note: 'fixthrow: KeyInput dispatch slot search (2/3)' },
  { va: 0x37adb0, oldWord: 0x1a000012, newWord: 0xea000012, note: 'fixthrow: KeyInput dispatch slot search (3/3)' },
  { va: 0x37b5d0, oldWord: 0xaa0002ab, newWord: 0xe320f000, note: 'fixthrow: IKeyInput bounds check NOP' },
  { va: 0x37bc30, oldWord: 0xaa0000cc, newWord: 0xeafffff8, note: 'fixthrow: FixedAddressArray::add throw -> skip' },
  { va: 0x37bc38, oldWord: 0xda0000ca, newWord: 0xeafffff6, note: 'fixthrow: FixedAddressArray::add throw -> skip' },
  { va: 0x37bf34, oldWord: 0xda00000b, newWord: 0xea000052, note: 'fixthrow: FixedAddressArray bounds -> no-throw path' },
  { va: 0x37bf68, oldWord: 0xe3a00004, newWord: 0xeaf47dc2, note: 'fixthrow: return no-free-slot via cave' },
  { va: 0x37c048, oldWord: 0xaa00000d, newWord: 0xe320f000, note: 'fixthrow: key-target array bound NOP' },
  { va: 0x37c050, oldWord: 0xda00000b, newWord: 0xe320f000, note: 'fixthrow: key-target array bound NOP' },
  { va: 0x37c084, oldWord: 0xe3a00004, newWord: 0xeaf47d7b, note: 'fixthrow: return no-free-slot via cave' },
  { va: 0x37c364, oldWord: 0x0affff46, newWord: 0xe320f000, note: 'fixthrow: key-target removal guard NOP' },
  { va: 0x37c710, oldWord: 0xe58450a4, newWord: 0xe58480a4, note: 'fixthrow: KeyManager pending-bitmask init' },

  // power-manager NULL-this guards
  { va: 0x121d9c, oldWord: 0xe92d41f0, newWord: 0xe3a00000, note: 'pm: IPowerManager helper -> mov r0,#0' },
  { va: 0x121da0, oldWord: 0xeb01955a, newWord: 0xe12fff1e, note: 'pm: IPowerManager helper -> bx lr' },
  { va: 0x12203c, oldWord: 0xe92d4038, newWord: 0xe3a00000, note: 'pm: IPowerManager helper -> mov r0,#0' },
  { va: 0x122040, oldWord: 0xeb0194b2, newWord: 0xe12fff1e, note: 'pm: IPowerManager helper -> bx lr' },
  { va: 0x122078, oldWord: 0xe92d45f0, newWord: 0xe3a00000, note: 'pm: IPowerManager helper -> mov r0,#0' },
  { va: 0x12207c, oldWord: 0xe24dd00c, newWord: 0xe12fff1e, note: 'pm: IPowerManager helper -> bx lr' },
  { va: 0x2c6bf0, oldWord: 0xe92d4038, newWord: 0xe12fff1e, note: 'pm: notifyPermissionChanged -> bx lr (NULL this)' },
  { va: 0x2c7004, oldWord: 0xe92d4070, newWord: 0xe12fff1e, note: 'pm: notifyPreparedToStandby -> bx lr (NULL this)' },
  { va: 0x32e728, oldWord: 0xe92d45f8, newWord: 0xe12fff1e, note: 'pm: USB/power notification helper -> bx lr' },
  { va: 0x3871d0, oldWord: 0xe1a00006, newWord: 0xe3a00000, note: 'pm: notification helper -> mov r0,#0' },

  // display: middle scrolling waveform enabled unconditionally
  { va: 0x24fc88, oldWord: 0x1a000004, newWord: 0xe1a07004, note: 'display: waveform gate (1/2)' },
  { va: 0x24fc8c, oldWord: 0xe5943070, newWord: 0xea00007e, note: 'display: waveform gate -> always render' },

  // touch: caution gate + playlist drag-scroll deadlock
  { va: 0x2dc228, oldWord: 0xe1a07000, newWord: 0xe3a07000, note: 'touch: solveCoordToKey ignores caution id' },
  { va: 0x2dc46c, oldWord: 0x0a000008, newWord: 0xea000008, note: 'touch: touchOn bypasses caution check' },
  { va: 0x363774, oldWord: 0xe5943030, newWord: 0xea000028, note: 'touch: playlist drag -> always scroll' },
  { va: 0x363794, oldWord: 0xe5845030, newWord: 0xe320f000, note: 'touch: drag-scroll counter NOP' },

  // panel / comm helpers
  { va: 0x3664b4, oldWord: 0xe0633000, newWord: 0xe3a03000, note: 'panel: comm helper -> r3 = 0' },

  // audio: force RX3 device list on non-i.MX6 CPU
  { va: 0x3c665c, oldWord: 0x1a000054, newWord: 0xea000054, note: 'audio: ALSAAudioIODeviceType::scanForDevices force RX3 list' },

  // udev FIFO paths: /proc/udev_* -> /tmp/udev_*
  { va: 0x4dede4, oldWord: 0x6f72702f, newWord: 0x706d742f, note: "udev: '/proc/udev_usb1' -> '/tmp/udev_usb1' (1/4)" },
  { va: 0x4dede8, oldWord: 0x64752f63, newWord: 0x6564752f, note: 'udev: usb1 path (2/4)' },
  { va: 0x4dedec, oldWord: 0x755f7665, newWord: 0x73755f76, note: 'udev: usb1 path (3/4)' },
  { va: 0x4dedf0, oldWord: 0x00316273, newWord: 0x00003162, note: 'udev: usb1 path (4/4)' },
  { va: 0x4dedf4, oldWord: 0x6f72702f, newWord: 0x706d742f, note: "udev: '/proc/udev_usb2' -> '/tmp/udev_usb2' (1/4)" },
  { va: 0x4dedf8, oldWord: 0x64752f63, newWord: 0x6564752f, note: 'udev: usb2 path (2/4)' },
  { va: 0x4dedfc, oldWord: 0x755f7665, newWord: 0x73755f76, note: 'udev: usb2 path (3/4)' },
  { va: 0x4dee00, oldWord: 0x00326273, newWord: 0x00003262, note: 'udev: usb2 path (4/4)' },
  { va: 0x4e0e54, oldWord: 0x6f72702f, newWord: 0x706d742f, note: "udev: '/proc/udev_usbctn1' -> '/tmp/udev_usbctn1' (1/5)" },
  { va: 0x4e0e58, oldWord: 0x64752f63, newWord: 0x6564752f, note: 'udev: ctn1 path (2/5)' },
  { va: 0x4e0e5c, oldWord: 0x755f7665, newWord: 0x73755f76, note: 'udev: ctn1 path (3/5)' },
  { va: 0x4e0e60, oldWord: 0x74636273, newWord: 0x6e746362, note: 'udev: ctn1 path (4/5)' },
  { va: 0x4e0e64, oldWord: 0x0000316e, newWord: 0x00000031, note: 'udev: ctn1 path (5/5)' },
  { va: 0x4e0e68, oldWord: 0x6f72702f, newWord: 0x706d742f, note: "udev: '/proc/udev_usbctn2' -> '/tmp/udev_usbctn2' (1/5)" },
  { va: 0x4e0e6c, oldWord: 0x64752f63, newWord: 0x6564752f, note: 'udev: ctn2 path (2/5)' },
  { va: 0x4e0e70, oldWord: 0x755f7665, newWord: 0x73755f76, note: 'udev: ctn2 path (3/5)' },
  { va: 0x4e0e74, oldWord: 0x74636273, newWord: 0x6e746362, note: 'udev: ctn2 path (4/5)' },
  { va: 0x4e0e78, oldWord: 0x0000326e, newWord: 0x00000032, note: 'udev: ctn2 path (5/5)' },
];

export interface RbpPatchResult {
  ok: boolean;
  error?: string;
  applied: number;
  already: number;
  total: number;
  outputData?: Uint8Array;
}

export function applyRbpPatches(input: Buffer | Uint8Array, checkOnly = false): RbpPatchResult {
  const data = Buffer.from(input);
  let applied = 0;
  let already = 0;

  for (const p of RBP_PATCHES) {
    const off = p.va - LOAD_BIAS;
    if (off < 0 || off + 4 > data.length) {
      return {
        ok: false,
        error: `VA 0x${p.va.toString(16).padStart(6, '0')} outside binary (${data.length} bytes)`,
        applied,
        already,
        total: RBP_PATCHES.length,
      };
    }

    const cur = data.readUInt32LE(off);
    if (cur === p.newWord >>> 0) {
      already++;
      continue;
    }
    if (cur !== p.oldWord >>> 0) {
      return {
        ok: false,
        error: `Mismatch at VA 0x${p.va.toString(16).padStart(6, '0')}: expected 0x${(p.oldWord >>> 0).toString(16).padStart(8, '0')}, found 0x${cur.toString(16).padStart(8, '0')} (${p.note})`,
        applied,
        already,
        total: RBP_PATCHES.length,
      };
    }

    if (!checkOnly) {
      data.writeUInt32LE(p.newWord >>> 0, off);
    }
    applied++;
  }

  return {
    ok: true,
    applied,
    already,
    total: RBP_PATCHES.length,
    outputData: checkOnly ? undefined : data,
  };
}

export function generateSyntheticStockRbp(): Buffer {
  const maxEnd = Math.max(...RBP_PATCHES.map((p) => p.va - LOAD_BIAS + 4));
  const buf = Buffer.alloc(maxEnd, 0);
  // Minimal ELF header magic for realism
  Buffer.from([0x7f, 0x45, 0x4c, 0x46, 0x01, 0x01, 0x01]).copy(buf, 0);
  for (const p of RBP_PATCHES) {
    buf.writeUInt32LE(p.oldWord >>> 0, p.va - LOAD_BIAS);
  }
  return buf;
}
