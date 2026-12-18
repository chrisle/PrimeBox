import React, { useEffect, useState } from 'react';
import {
  Cpu,
  FileCode2,
  HardDrive,
  Sliders,
  Terminal,
  BookOpen,
  ShieldCheck,
  Play,
  Download,
  RefreshCw,
} from 'lucide-react';
import {
  CONTROL_MAPPINGS,
  FUNCTION_SYMBOLS,
  HARDWARE_COMPARISON,
  PRIME4_CONTROL_MAPPINGS,
  PRIME4_HARDWARE_COMPARISON,
  PRIME4_SYSEX_REFERENCE,
  RUNTIME_GLOBALS,
} from './data/dualbootData';
import {
  decodeBrowseEncoder,
  decodeMixerCc7Bit,
  decodePitchFader14Bit,
  translateEvdevTouch,
  type PlayerTouchModel,
} from './lib/shimsLogic';

interface DocListItem {
  slug: string;
  title: string;
  relPath: string;
  category: 'Overview' | 'Subsystem' | 'Reference';
}

interface DocContent extends DocListItem {
  content: string;
}

type TabId = 'overview' | 'firmware' | 'controls' | 'touch' | 'docs';

export function App() {
  const [activeTab, setActiveTab] = useState<TabId>('overview');
  const [docs, setDocs] = useState<DocListItem[]>([]);
  const [selectedSlug, setSelectedSlug] = useState<string>('00-overview');
  const [docContent, setDocContent] = useState<DocContent | null>(null);
  const [docLoading, setDocLoading] = useState(false);

  // Synthetic rx3dec test state
  const [keyText, setKeyText] = useState('DUALBOOT_SYNTHETIC_TEST_KEY_31B');
  const [volumeId, setVolumeId] = useState('UsbAuto');
  const [rx3TestResult, setRx3TestResult] = useState<Record<string, unknown> | null>(null);
  const [rx3Busy, setRx3Busy] = useState(false);

  // Synthetic rbp patch test state
  const [rbpTestResult, setRbpTestResult] = useState<Record<string, unknown> | null>(null);
  const [rbpBusy, setRbpBusy] = useState(false);

  // Target device toggle (Prime 4 JC11 vs Prime GO JP11)
  const [deviceTarget, setDeviceTarget] = useState<'prime4' | 'primego'>('prime4');

  // Interactive shim lab state
  const [pitch14, setPitch14] = useState(0x2000);
  const [mixerCc, setMixerCc] = useState(64);
  const [browseCc, setBrowseCc] = useState(1);
  const [touchRawX, setTouchRawX] = useState(1024);
  const [touchRawY, setTouchRawY] = useState(1024);
  const [touchMaxRange, setTouchMaxRange] = useState(2048);
  const [touchRot, setTouchRot] = useState<0 | 90 | 180 | 270>(0);
  const [touchModel, setTouchModel] = useState<PlayerTouchModel>('xz');
  const [sectionFilter, setSectionFilter] = useState<string>('all');

  useEffect(() => {
    fetch('/api/docs')
      .then((r) => r.json())
      .then((data) => {
        if (Array.isArray(data.docs)) {
          setDocs(data.docs);
        }
      })
      .catch(() => {});
  }, []);

  useEffect(() => {
    if (activeTab !== 'docs' || !selectedSlug) return;
    setDocLoading(true);
    fetch(`/api/docs/${encodeURIComponent(selectedSlug)}`)
      .then((r) => r.json())
      .then((data) => {
        if (data && typeof data.content === 'string') {
          setDocContent(data);
        }
      })
      .catch(() => {})
      .finally(() => setDocLoading(false));
  }, [activeTab, selectedSlug]);

  async function runSyntheticRx3Dec() {
    setRx3Busy(true);
    try {
      const res = await fetch('/api/rx3dec/synthetic', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ keyText, volumeId }),
      });
      const json = await res.json();
      setRx3TestResult(json);
    } catch (err) {
      setRx3TestResult({ ok: false, error: String(err) });
    } finally {
      setRx3Busy(false);
    }
  }

  async function runSyntheticRbpPatch() {
    setRbpBusy(true);
    try {
      const synthRes = await fetch('/api/rbp/synthetic');
      const buf = await synthRes.arrayBuffer();
      const patchRes = await fetch('/api/rbp/process?mode=patch', {
        method: 'POST',
        headers: { 'Content-Type': 'application/octet-stream' },
        body: buf,
      });
      const json = await patchRes.json();
      setRbpTestResult(json);
    } catch (err) {
      setRbpTestResult({ ok: false, error: String(err) });
    } finally {
      setRbpBusy(false);
    }
  }

  const pitchDecoded = decodePitchFader14Bit(pitch14);
  const mixerDecoded = decodeMixerCc7Bit(mixerCc);
  const browseDecoded = decodeBrowseEncoder(browseCc);
  const touchDecoded = translateEvdevTouch(touchRawX, touchRawY, touchMaxRange, touchRot, true, touchModel);

  const activeMappings = deviceTarget === 'prime4' ? PRIME4_CONTROL_MAPPINGS : CONTROL_MAPPINGS;
  const filteredControls =
    sectionFilter === 'all'
      ? activeMappings
      : activeMappings.filter((c) => c.section === sectionFilter);

  const tabs: { id: TabId; label: string; icon: React.ReactNode }[] = [
    { id: 'overview', label: 'Architecture', icon: <Cpu className="h-4 w-4" /> },
    { id: 'firmware', label: 'Firmware & Patcher', icon: <ShieldCheck className="h-4 w-4" /> },
    { id: 'controls', label: 'MIDI & Shims', icon: <Sliders className="h-4 w-4" /> },
    { id: 'touch', label: 'Touch & Memory Map', icon: <Terminal className="h-4 w-4" /> },
    { id: 'docs', label: 'Docs', icon: <BookOpen className="h-4 w-4" /> },
  ];

  return (
    <div className="min-h-screen bg-zinc-950 text-zinc-100">
      <header className="border-b border-zinc-800 bg-zinc-900/70 backdrop-blur">
        <div className="mx-auto flex max-w-7xl flex-wrap items-center justify-between gap-4 px-6 py-4">
          <div className="flex items-center gap-3">
            <div className="flex h-10 w-10 items-center justify-center rounded-lg bg-amber-500/15 text-amber-400 ring-1 ring-amber-500/30">
              <HardDrive className="h-5 w-5" />
            </div>
            <div>
              <h1 className="text-lg font-semibold tracking-tight text-white">
                DualBoot Engine Prime4 Workbench
              </h1>
              <p className="text-xs text-zinc-400">
                XDJ-XZ (v1.26) &amp; XDJ-RX3 (v1.20) ARM32 soft-float runtime for EngineX Prime 4
              </p>
            </div>
          </div>

          <div className="flex flex-wrap items-center gap-3">
            <div className="flex items-center rounded-md border border-zinc-800 bg-zinc-950 p-0.5 text-xs">
              <button
                onClick={() => setDeviceTarget('prime4')}
                className={`rounded px-2.5 py-1 font-medium transition ${
                  deviceTarget === 'prime4'
                    ? 'bg-emerald-500 text-zinc-950'
                    : 'text-zinc-400 hover:text-zinc-200'
                }`}
              >
                Prime 4 (JC11)
              </button>
              <button
                onClick={() => setDeviceTarget('primego')}
                className={`rounded px-2.5 py-1 font-medium transition ${
                  deviceTarget === 'primego'
                    ? 'bg-amber-500 text-zinc-950'
                    : 'text-zinc-400 hover:text-zinc-200'
                }`}
              >
                Prime GO (JP11)
              </button>
            </div>

            <nav className="flex flex-wrap gap-1.5">
              {tabs.map((tab) => {
                const active = activeTab === tab.id;
                return (
                  <button
                    key={tab.id}
                    onClick={() => setActiveTab(tab.id)}
                    className={`flex items-center gap-2 rounded-md px-3 py-1.5 text-sm font-medium transition ${
                      active
                        ? 'bg-amber-500 text-zinc-950'
                        : 'bg-zinc-900 text-zinc-300 hover:bg-zinc-800 hover:text-white'
                    }`}
                  >
                    {tab.icon}
                    {tab.label}
                  </button>
                );
              })}
            </nav>
          </div>
        </div>
      </header>

      <main className="mx-auto max-w-7xl px-6 py-6">
        {activeTab === 'overview' && (
          <div className="space-y-6">
            <section className="rounded-xl border border-zinc-800 bg-zinc-900/50 p-5">
              <div className="mb-3 flex flex-wrap items-center justify-between gap-2">
                <h2 className="text-base font-semibold text-white">
                  Hardware Translation Matrix —{' '}
                  {deviceTarget === 'prime4' ? 'Denon Prime 4 (1st Gen, JC11)' : 'Denon Prime GO (JP11)'}
                </h2>
                <span className="font-mono text-xs text-zinc-400">
                  DUALBOOT_DEVICE={deviceTarget === 'prime4' ? 'JC11' : 'JP11'}
                </span>
              </div>
              <div className="overflow-x-auto">
                <table className="w-full text-left text-sm">
                  <thead>
                    <tr className="border-b border-zinc-800 text-xs uppercase tracking-wider text-zinc-400">
                      <th className="py-2 pr-4">Subsystem</th>
                      <th className="py-2 pr-4">XDJ-RX3 (Source)</th>
                      <th className="py-2 pr-4">Target Hardware</th>
                      <th className="py-2">DualBoot Shim / Solution</th>
                    </tr>
                  </thead>
                  <tbody className="divide-y divide-zinc-800/70">
                    {(deviceTarget === 'prime4'
                      ? PRIME4_HARDWARE_COMPARISON.map((r) => ({
                          subsystem: r.subsystem,
                          rx3: r.rx3,
                          target: r.target,
                          solution: r.solution,
                        }))
                      : HARDWARE_COMPARISON.map((r) => ({
                          subsystem: r.subsystem,
                          rx3: r.rx3,
                          target: r.primeGo,
                          solution: r.solution,
                        }))
                    ).map((row) => (
                      <tr key={row.subsystem} className="align-top">
                        <td className="py-3 pr-4 font-medium text-amber-300">{row.subsystem}</td>
                        <td className="py-3 pr-4 text-zinc-300">{row.rx3}</td>
                        <td className="py-3 pr-4 text-zinc-300">{row.target}</td>
                        <td className="py-3 text-zinc-400">{row.solution}</td>
                      </tr>
                    ))}
                  </tbody>
                </table>
              </div>
            </section>

            <section className="rounded-xl border border-zinc-800 bg-zinc-900/50 p-5 space-y-2">
              <h3 className="text-sm font-semibold text-white">
                Single-Command Ubuntu Build (`scripts/build-dualboot-prime4.sh` / `scripts/build-enginex-prime4.sh`)
              </h3>
              <pre className="overflow-x-auto rounded-lg border border-zinc-800 bg-zinc-950 p-3 font-mono text-xs text-emerald-300">
{deviceTarget === 'prime4'
  ? `# 1. One-time root setup (checks existing tools, installs only missing packages, caches offline deps):
sudo ./scripts/build-enginex-prime4.sh --install-deps --fetch-enginex

# 2. Isolated / non-root build for EngineX test-482-prime4 + dual-os-switch-1.1.0:
./scripts/build-enginex-prime4.sh

# Or standalone DualBoot Engine Prime4 Prime 4 build without Dual OS Switch packaging:
./scripts/build-dualboot-prime4.sh --target=prime4`
  : `# 1. One-time root setup (checks existing tools, installs only missing packages, caches offline deps):
sudo ./scripts/build-dualboot-prime4.sh --install-deps

# 2. Isolated / non-root build:
./scripts/build-dualboot-prime4.sh --target=primego`}
              </pre>
            </section>
          </div>
        )}

        {activeTab === 'firmware' && (
          <div className="grid gap-6 md:grid-cols-2">
            <section className="rounded-xl border border-zinc-800 bg-zinc-900/50 p-5 space-y-4">
              <div className="flex items-center justify-between">
                <h2 className="flex items-center gap-2 text-base font-semibold text-white">
                  <FileCode2 className="h-4 w-4 text-amber-400" />
                  rx3dec (.UPD AES-256-CBC Roundtrip)
                </h2>
                <button
                  onClick={runSyntheticRx3Dec}
                  disabled={rx3Busy}
                  className="inline-flex items-center gap-1.5 rounded-md bg-amber-500 px-3 py-1.5 text-xs font-semibold text-zinc-950 hover:bg-amber-400 disabled:opacity-50"
                >
                  {rx3Busy ? <RefreshCw className="h-3.5 w-3.5 animate-spin" /> : <Play className="h-3.5 w-3.5" />}
                  Verify Roundtrip
                </button>
              </div>
              <div className="grid gap-3 sm:grid-cols-2">
                <label className="block text-xs text-zinc-400">
                  Test Key String
                  <input
                    value={keyText}
                    onChange={(e) => setKeyText(e.target.value)}
                    className="mt-1 w-full rounded border border-zinc-700 bg-zinc-950 px-2.5 py-1.5 font-mono text-xs text-zinc-100"
                  />
                </label>
                <label className="block text-xs text-zinc-400">
                  ISO Volume ID
                  <input
                    value={volumeId}
                    onChange={(e) => setVolumeId(e.target.value)}
                    className="mt-1 w-full rounded border border-zinc-700 bg-zinc-950 px-2.5 py-1.5 font-mono text-xs text-zinc-100"
                  />
                </label>
              </div>
              {rx3TestResult && (
                <pre className="overflow-x-auto rounded-lg border border-zinc-800 bg-zinc-950 p-3 font-mono text-xs text-emerald-300">
                  {JSON.stringify(rx3TestResult, null, 2)}
                </pre>
              )}
            </section>

            <section className="rounded-xl border border-zinc-800 bg-zinc-900/50 p-5 space-y-4">
              <div className="flex items-center justify-between">
                <h2 className="flex items-center gap-2 text-base font-semibold text-white">
                  <ShieldCheck className="h-4 w-4 text-amber-400" />
                  rbp_patch (ARM32 ELF Binary Patcher)
                </h2>
                <div className="flex items-center gap-2">
                  <a
                    href="/api/rbp/synthetic"
                    className="inline-flex items-center gap-1 rounded-md border border-zinc-700 px-2.5 py-1.5 text-xs text-zinc-200 hover:bg-zinc-800"
                  >
                    <Download className="h-3.5 w-3.5" />
                    Stub ELF
                  </a>
                  <button
                    onClick={runSyntheticRbpPatch}
                    disabled={rbpBusy}
                    className="inline-flex items-center gap-1.5 rounded-md bg-amber-500 px-3 py-1.5 text-xs font-semibold text-zinc-950 hover:bg-amber-400 disabled:opacity-50"
                  >
                    {rbpBusy ? <RefreshCw className="h-3.5 w-3.5 animate-spin" /> : <Play className="h-3.5 w-3.5" />}
                    Verify Patches
                  </button>
                </div>
              </div>
              {rbpTestResult && (
                <pre className="max-h-72 overflow-auto rounded-lg border border-zinc-800 bg-zinc-950 p-3 font-mono text-xs text-sky-300">
                  {JSON.stringify(rbpTestResult, null, 2)}
                </pre>
              )}
            </section>
          </div>
        )}

        {activeTab === 'controls' && (
          <div className="space-y-6">
            <section className="grid gap-4 rounded-xl border border-zinc-800 bg-zinc-900/50 p-5 md:grid-cols-3">
              <div>
                <div className="mb-1 flex justify-between text-xs text-zinc-400">
                  <span>14-bit Pitch Fader</span>
                  <span className="font-mono text-amber-300">0x{pitch14.toString(16).padStart(4, '0')}</span>
                </div>
                <input
                  type="range"
                  min={0}
                  max={0x3fff}
                  value={pitch14}
                  onChange={(e) => setPitch14(Number(e.target.value))}
                  className="w-full accent-amber-500"
                />
                <div className="mt-2 font-mono text-xs text-zinc-300">
                  norm={pitchDecoded.norm.toFixed(3)} · v10={pitchDecoded.v10} · CC hi=0x{pitchDecoded.ccHi.toString(16)} lo=0x{pitchDecoded.ccLo.toString(16)}
                </div>
              </div>

              <div>
                <div className="mb-1 flex justify-between text-xs text-zinc-400">
                  <span>7-bit Mixer CC</span>
                  <span className="font-mono text-amber-300">{mixerCc}</span>
                </div>
                <input
                  type="range"
                  min={0}
                  max={127}
                  value={mixerCc}
                  onChange={(e) => setMixerCc(Number(e.target.value))}
                  className="w-full accent-amber-500"
                />
                <div className="mt-2 font-mono text-xs text-zinc-300">
                  v10={mixerDecoded.v10} · fval={mixerDecoded.fval.toFixed(4)}
                </div>
              </div>

              <div>
                <div className="mb-1 flex justify-between text-xs text-zinc-400">
                  <span>Browse Encoder CC (2&apos;s comp)</span>
                  <span className="font-mono text-amber-300">{browseCc}</span>
                </div>
                <input
                  type="range"
                  min={1}
                  max={127}
                  value={browseCc}
                  onChange={(e) => setBrowseCc(Number(e.target.value))}
                  className="w-full accent-amber-500"
                />
                <div className="mt-2 font-mono text-xs text-zinc-300">
                  delta={browseDecoded.delta} · scaled={browseDecoded.scaled}
                </div>
              </div>
            </section>

            <section className="rounded-xl border border-zinc-800 bg-zinc-900/50 p-5">
              <div className="mb-4 flex flex-wrap items-center justify-between gap-2">
                <h2 className="text-base font-semibold text-white">
                  MIDI → RX3 Keycode Map ({filteredControls.length})
                </h2>
                <select
                  value={sectionFilter}
                  onChange={(e) => setSectionFilter(e.target.value)}
                  className="rounded border border-zinc-700 bg-zinc-950 px-2.5 py-1 text-xs text-zinc-200"
                >
                  <option value="all">All Sections</option>
                  <option value="global">Global (ch 15)</option>
                  <option value="deck1">{deviceTarget === 'prime4' ? 'Deck 1 / Left (ch 4)' : 'Deck 1 (ch 2)'}</option>
                  <option value="deck2">{deviceTarget === 'prime4' ? 'Deck 2 / Right (ch 5)' : 'Deck 2 (ch 3)'}</option>
                  <option value="mixer1">Mixer 1 (ch 0)</option>
                  <option value="mixer2">Mixer 2 (ch 1)</option>
                  <option value="fx">{deviceTarget === 'prime4' ? 'FX 1 & 2 (ch 6 / 7)' : 'FX (ch 4)'}</option>
                </select>
              </div>
              <div className="overflow-x-auto">
                <table className="w-full text-left text-xs">
                  <thead>
                    <tr className="border-b border-zinc-800 uppercase tracking-wider text-zinc-400">
                      <th className="py-2 pr-3">Control</th>
                      <th className="py-2 pr-3">MIDI Ch</th>
                      <th className="py-2 pr-3">MIDI Event</th>
                      <th className="py-2 pr-3">RX3 Key</th>
                      <th className="py-2 pr-3">Op</th>
                      <th className="py-2">Notes</th>
                    </tr>
                  </thead>
                  <tbody className="divide-y divide-zinc-800/60 font-mono">
                    {filteredControls.map((c) => (
                      <tr key={c.id}>
                        <td className="py-2 pr-3 font-sans font-medium text-zinc-100">{c.primeGoName}</td>
                        <td className="py-2 pr-3 text-zinc-400">{c.midiChannel}</td>
                        <td className="py-2 pr-3 text-sky-300">{c.midiCode}</td>
                        <td className="py-2 pr-3 text-amber-300">
                          0x{c.rx3Keycode.toString(16).padStart(4, '0')} ({c.rx3Name})
                        </td>
                        <td className="py-2 pr-3 text-zinc-300">{c.opType}</td>
                        <td className="py-2 font-sans text-zinc-400">{c.notes ?? '—'}</td>
                      </tr>
                    ))}
                  </tbody>
                </table>
              </div>
            </section>

            {deviceTarget === 'prime4' && (
              <>
                <section className="rounded-xl border border-zinc-800 bg-zinc-900/50 p-5 space-y-4">
                  <div className="flex flex-wrap items-center justify-between gap-2">
                    <h2 className="text-base font-semibold text-white">
                      Prime 4 Dual FX 8-OLED Live Layout
                    </h2>
                    <span className="font-mono text-xs text-zinc-400">
                      SysEx 0x08 0x08 (text/clear) + 0x08 0x09 (meter) · 25 Hz diff-flush
                    </span>
                  </div>
                  <div className="grid gap-4 lg:grid-cols-2">
                    <div className="rounded-lg border border-zinc-800 bg-zinc-950 p-3 space-y-2">
                      <div className="text-xs font-semibold uppercase tracking-wider text-amber-300">
                        FX1 Strip (ch 6) — Beat FX Engine
                      </div>
                      <div className="grid grid-cols-4 gap-2 font-mono text-xs">
                        {[
                          { idx: 'oled[0]', title: 'DELAY', sub: 'SELECT CC1' },
                          { idx: 'oled[1]', title: 'TIME 50%', sub: 'CC2 / TAP' },
                          { idx: 'oled[2]', title: 'TO: MST', sub: 'ROUTE CC3' },
                          { idx: 'oled[3]', title: '1/1 ON', sub: 'WET/DRY' },
                        ].map((o) => (
                          <div key={o.idx} className="rounded border border-zinc-800 bg-black p-2 text-center">
                            <div className="text-[10px] text-zinc-500">{o.idx}</div>
                            <div className="mt-1 font-bold text-white">{o.title}</div>
                            <div className="mt-1.5 h-1.5 w-full rounded bg-zinc-800 overflow-hidden">
                              <div className="h-full w-1/2 bg-emerald-400" />
                            </div>
                            <div className="mt-1 text-[10px] text-zinc-400">{o.sub}</div>
                          </div>
                        ))}
                      </div>
                    </div>
                    <div className="rounded-lg border border-zinc-800 bg-zinc-950 p-3 space-y-2">
                      <div className="text-xs font-semibold uppercase tracking-wider text-emerald-300">
                        FX2 Strip (ch 7) — Sound Color FX &amp; Monitors
                      </div>
                      <div className="grid grid-cols-4 gap-2 font-mono text-xs">
                        {[
                          { idx: 'oled[4]', title: 'CFX:FILTER', sub: '6 MODES CC1' },
                          { idx: 'oled[5]', title: 'CH1: C', sub: 'COLOR / QNT' },
                          { idx: 'oled[6]', title: 'CH2: C', sub: 'COLOR CC11' },
                          { idx: 'oled[7]', title: 'MST 1/1*', sub: 'BFX MIRROR' },
                        ].map((o) => (
                          <div key={o.idx} className="rounded border border-zinc-800 bg-black p-2 text-center">
                            <div className="text-[10px] text-zinc-500">{o.idx}</div>
                            <div className="mt-1 font-bold text-white">{o.title}</div>
                            <div className="mt-1.5 h-1.5 w-full rounded bg-zinc-800 overflow-hidden">
                              <div className="h-full w-1/2 bg-amber-400" />
                            </div>
                            <div className="mt-1 text-[10px] text-zinc-400">{o.sub}</div>
                          </div>
                        ))}
                      </div>
                    </div>
                  </div>
                </section>

                <section className="rounded-xl border border-zinc-800 bg-zinc-900/50 p-5">
                  <h2 className="mb-3 text-base font-semibold text-white">
                    Denon Prime 4 (JC11) SysEx Commands
                  </h2>
                  <div className="overflow-x-auto">
                    <table className="w-full text-left text-xs">
                      <thead>
                        <tr className="border-b border-zinc-800 uppercase tracking-wider text-zinc-400">
                          <th className="py-2 pr-3">Command</th>
                          <th className="py-2 pr-3">SysEx Payload</th>
                          <th className="py-2">Purpose</th>
                        </tr>
                      </thead>
                      <tbody className="divide-y divide-zinc-800/60">
                        {PRIME4_SYSEX_REFERENCE.map((s) => (
                          <tr key={s.name}>
                            <td className="py-2 pr-3 font-medium text-zinc-100">{s.name}</td>
                            <td className="py-2 pr-3 font-mono text-emerald-300">{s.hex}</td>
                            <td className="py-2 text-zinc-400">{s.purpose}</td>
                          </tr>
                        ))}
                      </tbody>
                    </table>
                  </div>
                </section>
              </>
            )}
          </div>
        )}

        {activeTab === 'touch' && (
          <div className="grid gap-6 lg:grid-cols-2">
            <section className="rounded-xl border border-zinc-800 bg-zinc-900/50 p-5 space-y-4">
              <div className="flex flex-wrap items-center justify-between gap-2">
                <h2 className="text-base font-semibold text-white">
                  evdev → ak4187 / tsc2007 Touch Translation
                </h2>
                <div className="flex flex-wrap gap-2 text-xs">
                  <select
                    value={touchModel}
                    onChange={(e) => setTouchModel(e.target.value as PlayerTouchModel)}
                    className="rounded border border-zinc-700 bg-zinc-950 px-2 py-1 text-zinc-200"
                  >
                    <option value="xz">XDJ-XZ (800×480 ak4187)</option>
                    <option value="rx3">XDJ-RX3 (1280×800 tsc2007)</option>
                  </select>
                  <select
                    value={touchRot}
                    onChange={(e) => setTouchRot(Number(e.target.value) as 0 | 90 | 180 | 270)}
                    className="rounded border border-zinc-700 bg-zinc-950 px-2 py-1 text-zinc-200"
                  >
                    <option value={0}>0° (Prime 4 1280×800)</option>
                    <option value={90}>90° (left)</option>
                    <option value={180}>180°</option>
                    <option value={270}>270° (right)</option>
                  </select>
                  <select
                    value={touchMaxRange}
                    onChange={(e) => setTouchMaxRange(Number(e.target.value))}
                    className="rounded border border-zinc-700 bg-zinc-950 px-2 py-1 text-zinc-200"
                  >
                    <option value={2048}>Max 2048</option>
                    <option value={4096}>Max 4096</option>
                    <option value={1280}>Max 1280</option>
                  </select>
                </div>
              </div>
              <div className="grid gap-4 sm:grid-cols-2">
                <label className="block text-xs text-zinc-400">
                  Raw X ({touchRawX})
                  <input
                    type="range"
                    min={0}
                    max={touchMaxRange - 1}
                    value={Math.min(touchRawX, touchMaxRange - 1)}
                    onChange={(e) => setTouchRawX(Number(e.target.value))}
                    className="mt-1 w-full accent-amber-500"
                  />
                </label>
                <label className="block text-xs text-zinc-400">
                  Raw Y ({touchRawY})
                  <input
                    type="range"
                    min={0}
                    max={touchMaxRange - 1}
                    value={Math.min(touchRawY, touchMaxRange - 1)}
                    onChange={(e) => setTouchRawY(Number(e.target.value))}
                    className="mt-1 w-full accent-amber-500"
                  />
                </label>
              </div>
              <pre className="rounded-lg border border-zinc-800 bg-zinc-950 p-3 font-mono text-xs text-emerald-300">
                {JSON.stringify(touchDecoded, null, 2)}
              </pre>
            </section>

            <section className="rounded-xl border border-zinc-800 bg-zinc-900/50 p-5 space-y-4">
              <h2 className="text-base font-semibold text-white">
                rbp Runtime Globals & Symbols
              </h2>
              <div className="max-h-80 overflow-auto space-y-3">
                {RUNTIME_GLOBALS.map((g) => (
                  <div key={g.address} className="rounded border border-zinc-800 bg-zinc-950 p-2.5 text-xs">
                    <div className="flex justify-between font-mono">
                      <span className="text-amber-300">{g.address}</span>
                      <span className="text-zinc-500">{g.type}</span>
                    </div>
                    <div className="mt-1 text-zinc-200">{g.meaning}</div>
                    <div className="mt-0.5 font-mono text-zinc-400">{g.primeGoValue}</div>
                  </div>
                ))}
                {FUNCTION_SYMBOLS.map((s) => (
                  <div key={s.va} className="flex justify-between rounded border border-zinc-800/70 bg-zinc-950 px-2.5 py-1.5 font-mono text-xs">
                    <span className="text-sky-300">{s.va}</span>
                    <span className="text-zinc-300">{s.symbol}</span>
                  </div>
                ))}
              </div>
            </section>
          </div>
        )}

        {activeTab === 'docs' && (
          <div className="grid gap-6 lg:grid-cols-4">
            <aside className="space-y-1 rounded-xl border border-zinc-800 bg-zinc-900/50 p-3">
              {docs.map((d) => (
                <button
                  key={d.slug}
                  onClick={() => setSelectedSlug(d.slug)}
                  className={`block w-full rounded px-2.5 py-1.5 text-left text-xs transition ${
                    selectedSlug === d.slug
                      ? 'bg-amber-500/20 font-medium text-amber-300'
                      : 'text-zinc-300 hover:bg-zinc-800'
                  }`}
                >
                  {d.title}
                </button>
              ))}
            </aside>
            <article className="lg:col-span-3 rounded-xl border border-zinc-800 bg-zinc-900/50 p-5">
              {docLoading ? (
                <div className="text-sm text-zinc-400">Loading document…</div>
              ) : docContent ? (
                <pre className="whitespace-pre-wrap font-mono text-xs leading-relaxed text-zinc-200">
                  {docContent.content}
                </pre>
              ) : (
                <div className="text-sm text-zinc-400">Select a document from the sidebar.</div>
              )}
            </article>
          </div>
        )}
      </main>
    </div>
  );
}

export default App;
