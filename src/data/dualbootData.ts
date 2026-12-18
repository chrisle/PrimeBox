export interface ControlMapping {
  id: string;
  section: 'global' | 'deck1' | 'deck2' | 'mixer1' | 'mixer2' | 'fx';
  primeGoName: string;
  midiChannel: number;
  midiType: 'note' | 'cc' | 'cc14' | 'encoder';
  midiCode: string;
  noteOrCc: number;
  noteOrCcLo?: number;
  rx3Keycode: number;
  rx3Name: string;
  opType: 'press' | 'rotate' | 'value';
  channelArg: number;
  notes?: string;
}

export const CONTROL_MAPPINGS: ControlMapping[] = [
  // Global (MIDI ch 16 -> 0-based ch 15)
  { id: 'g-view', section: 'global', primeGoName: 'VIEW', midiChannel: 15, midiType: 'note', midiCode: 'Note 7', noteOrCc: 7, rx3Keycode: 0x0202, rx3Name: 'K_BROWSE', opType: 'press', channelArg: 15 },
  { id: 'g-fwd', section: 'global', primeGoName: 'FWD', midiChannel: 15, midiType: 'note', midiCode: 'Note 4', noteOrCc: 4, rx3Keycode: 0x0207, rx3Name: 'K_SOURCE', opType: 'press', channelArg: 15 },
  { id: 'g-back', section: 'global', primeGoName: 'BACK', midiChannel: 15, midiType: 'note', midiCode: 'Note 3', noteOrCc: 3, rx3Keycode: 0x420d, rx3Name: 'K_BACK', opType: 'press', channelArg: 15 },
  { id: 'g-browse-push', section: 'global', primeGoName: 'Browse Push', midiChannel: 15, midiType: 'note', midiCode: 'Note 6', noteOrCc: 6, rx3Keycode: 0x420c, rx3Name: 'K_SELECTOR', opType: 'press', channelArg: 15, notes: 'Selects USB1 in Source menu' },
  { id: 'g-browse-turn', section: 'global', primeGoName: 'Browse Encoder', midiChannel: 15, midiType: 'encoder', midiCode: 'CC 5', noteOrCc: 5, rx3Keycode: 0x420c, rx3Name: 'K_SELECTOR', opType: 'rotate', channelArg: 15, notes: "Two's complement (1=CW, 127=CCW)" },
  { id: 'g-shift', section: 'global', primeGoName: 'SHIFT', midiChannel: 15, midiType: 'note', midiCode: 'Note 8', noteOrCc: 8, rx3Keycode: 0x0203, rx3Name: 'K_TAGLIST', opType: 'press', channelArg: 15 },
  { id: 'g-eject', section: 'global', primeGoName: 'MEDIA / EJECT', midiChannel: 15, midiType: 'note', midiCode: 'Note 20', noteOrCc: 20, rx3Keycode: 0x0206, rx3Name: 'K_MENU', opType: 'press', channelArg: 15 },
  { id: 'g-load1', section: 'global', primeGoName: 'LOAD 1', midiChannel: 15, midiType: 'note', midiCode: 'Note 1', noteOrCc: 1, rx3Keycode: 0x4311, rx3Name: 'K_LOAD (D1)', opType: 'press', channelArg: 1, notes: 'Streams on global ch 15' },
  { id: 'g-load2', section: 'global', primeGoName: 'LOAD 2', midiChannel: 15, midiType: 'note', midiCode: 'Note 2', noteOrCc: 2, rx3Keycode: 0x4311, rx3Name: 'K_LOAD (D2)', opType: 'press', channelArg: 2, notes: 'Streams on global ch 15' },
  { id: 'g-cuemix', section: 'global', primeGoName: 'CUE MIX', midiChannel: 15, midiType: 'cc', midiCode: 'CC 12', noteOrCc: 12, rx3Keycode: 0x4405, rx3Name: 'K_HPMIX', opType: 'value', channelArg: 15 },
  { id: 'g-cuegain', section: 'global', primeGoName: 'CUE GAIN', midiChannel: 15, midiType: 'cc', midiCode: 'CC 13', noteOrCc: 13, rx3Keycode: 0x4406, rx3Name: 'K_HPLEVEL', opType: 'value', channelArg: 15 },
  { id: 'g-xfader', section: 'global', primeGoName: 'CROSSFADER', midiChannel: 15, midiType: 'cc', midiCode: 'CC 14', noteOrCc: 14, rx3Keycode: 0x6017, rx3Name: 'K_XFADER', opType: 'value', channelArg: 15 },

  // Deck 1 (MIDI ch 3 -> 0-based ch 2)
  { id: 'd1-play', section: 'deck1', primeGoName: 'PLAY / PAUSE', midiChannel: 2, midiType: 'note', midiCode: 'Note 10', noteOrCc: 10, rx3Keycode: 0x4101, rx3Name: 'PLAY', opType: 'press', channelArg: 1 },
  { id: 'd1-cue', section: 'deck1', primeGoName: 'CUE', midiChannel: 2, midiType: 'note', midiCode: 'Note 9', noteOrCc: 9, rx3Keycode: 0x4102, rx3Name: 'CUE', opType: 'press', channelArg: 1 },
  { id: 'd1-sync', section: 'deck1', primeGoName: 'SYNC', midiChannel: 2, midiType: 'note', midiCode: 'Note 8', noteOrCc: 8, rx3Keycode: 0x4112, rx3Name: 'SYNC', opType: 'press', channelArg: 1 },
  { id: 'd1-vinyl', section: 'deck1', primeGoName: 'VINYL', midiChannel: 2, midiType: 'note', midiCode: 'Note 35', noteOrCc: 35, rx3Keycode: 0x4104, rx3Name: 'VINYL', opType: 'press', channelArg: 1 },
  { id: 'd1-pb-minus', section: 'deck1', primeGoName: 'PITCH BEND -', midiChannel: 2, midiType: 'note', midiCode: 'Note 29', noteOrCc: 29, rx3Keycode: 0x4107, rx3Name: 'TEMPO RANGE', opType: 'press', channelArg: 1 },
  { id: 'd1-pb-plus', section: 'deck1', primeGoName: 'PITCH BEND +', midiChannel: 2, midiType: 'note', midiCode: 'Note 30', noteOrCc: 30, rx3Keycode: 0x4108, rx3Name: 'MASTER TEMPO', opType: 'press', channelArg: 1 },
  { id: 'd1-aloop-push', section: 'deck1', primeGoName: 'AUTO LOOP Push', midiChannel: 2, midiType: 'note', midiCode: 'Note 39', noteOrCc: 39, rx3Keycode: 0x4114, rx3Name: 'ALOOP', opType: 'press', channelArg: 1 },
  { id: 'd1-aloop-turn', section: 'deck1', primeGoName: 'AUTO LOOP Turn', midiChannel: 2, midiType: 'encoder', midiCode: 'CC 32', noteOrCc: 32, rx3Keycode: 0x4114, rx3Name: 'ALOOP', opType: 'rotate', channelArg: 1 },
  { id: 'd1-jog-touch', section: 'deck1', primeGoName: 'JOG Touch', midiChannel: 2, midiType: 'note', midiCode: 'Note 33', noteOrCc: 33, rx3Keycode: 0x4306, rx3Name: 'JOGTOUCH', opType: 'press', channelArg: 1 },
  { id: 'd1-jog-rot', section: 'deck1', primeGoName: 'JOG Rotate', midiChannel: 2, midiType: 'cc14', midiCode: 'CC 0x37 / 0x4D', noteOrCc: 0x37, noteOrCcLo: 0x4d, rx3Keycode: 0x4305, rx3Name: 'JOGROT', opType: 'rotate', channelArg: 1 },
  { id: 'd1-pitch', section: 'deck1', primeGoName: 'PITCH Fader', midiChannel: 2, midiType: 'cc14', midiCode: 'CC 0x1F / 0x4B', noteOrCc: 0x1f, noteOrCcLo: 0x4b, rx3Keycode: 0x4109, rx3Name: 'TEMPO SLIDER', opType: 'value', channelArg: 1 },

  // Deck 2 (MIDI ch 4 -> 0-based ch 3)
  { id: 'd2-play', section: 'deck2', primeGoName: 'PLAY / PAUSE', midiChannel: 3, midiType: 'note', midiCode: 'Note 10', noteOrCc: 10, rx3Keycode: 0x4101, rx3Name: 'PLAY', opType: 'press', channelArg: 2 },
  { id: 'd2-cue', section: 'deck2', primeGoName: 'CUE', midiChannel: 3, midiType: 'note', midiCode: 'Note 9', noteOrCc: 9, rx3Keycode: 0x4102, rx3Name: 'CUE', opType: 'press', channelArg: 2 },
  { id: 'd2-sync', section: 'deck2', primeGoName: 'SYNC', midiChannel: 3, midiType: 'note', midiCode: 'Note 8', noteOrCc: 8, rx3Keycode: 0x4112, rx3Name: 'SYNC', opType: 'press', channelArg: 2 },
  { id: 'd2-vinyl', section: 'deck2', primeGoName: 'VINYL', midiChannel: 3, midiType: 'note', midiCode: 'Note 35', noteOrCc: 35, rx3Keycode: 0x4104, rx3Name: 'VINYL', opType: 'press', channelArg: 2 },
  { id: 'd2-jog-touch', section: 'deck2', primeGoName: 'JOG Touch', midiChannel: 3, midiType: 'note', midiCode: 'Note 33', noteOrCc: 33, rx3Keycode: 0x4306, rx3Name: 'JOGTOUCH', opType: 'press', channelArg: 2 },
  { id: 'd2-jog-rot', section: 'deck2', primeGoName: 'JOG Rotate', midiChannel: 3, midiType: 'cc14', midiCode: 'CC 0x37 / 0x4D', noteOrCc: 0x37, noteOrCcLo: 0x4d, rx3Keycode: 0x4305, rx3Name: 'JOGROT', opType: 'rotate', channelArg: 2 },
  { id: 'd2-pitch', section: 'deck2', primeGoName: 'PITCH Fader', midiChannel: 3, midiType: 'cc14', midiCode: 'CC 0x1F / 0x4B', noteOrCc: 0x1f, noteOrCcLo: 0x4b, rx3Keycode: 0x4109, rx3Name: 'TEMPO SLIDER', opType: 'value', channelArg: 2 },

  // Mixer 1 & 2 (ch 0 / ch 1)
  { id: 'm1-trim', section: 'mixer1', primeGoName: 'CH1 TRIM', midiChannel: 0, midiType: 'cc', midiCode: 'CC 3', noteOrCc: 3, rx3Keycode: 0x5019, rx3Name: 'TRIM', opType: 'value', channelArg: 1 },
  { id: 'm1-eqh', section: 'mixer1', primeGoName: 'CH1 TREBLE', midiChannel: 0, midiType: 'cc', midiCode: 'CC 4', noteOrCc: 4, rx3Keycode: 0x501a, rx3Name: 'EQH', opType: 'value', channelArg: 1 },
  { id: 'm1-eqm', section: 'mixer1', primeGoName: 'CH1 MID', midiChannel: 0, midiType: 'cc', midiCode: 'CC 6', noteOrCc: 6, rx3Keycode: 0x501b, rx3Name: 'EQM', opType: 'value', channelArg: 1 },
  { id: 'm1-eql', section: 'mixer1', primeGoName: 'CH1 BASS', midiChannel: 0, midiType: 'cc', midiCode: 'CC 8', noteOrCc: 8, rx3Keycode: 0x501c, rx3Name: 'EQL', opType: 'value', channelArg: 1 },
  { id: 'm1-fader', section: 'mixer1', primeGoName: 'CH1 FADER', midiChannel: 0, midiType: 'cc', midiCode: 'CC 14', noteOrCc: 14, rx3Keycode: 0x501e, rx3Name: 'FADER', opType: 'value', channelArg: 1 },
  { id: 'm1-sweep', section: 'mixer1', primeGoName: 'CH1 SWEEP FX', midiChannel: 0, midiType: 'cc', midiCode: 'CC 11', noteOrCc: 11, rx3Keycode: 0x509d, rx3Name: 'COLOR', opType: 'value', channelArg: 1 },

  { id: 'm2-trim', section: 'mixer2', primeGoName: 'CH2 TRIM', midiChannel: 1, midiType: 'cc', midiCode: 'CC 3', noteOrCc: 3, rx3Keycode: 0x5019, rx3Name: 'TRIM', opType: 'value', channelArg: 2 },
  { id: 'm2-eqh', section: 'mixer2', primeGoName: 'CH2 TREBLE', midiChannel: 1, midiType: 'cc', midiCode: 'CC 4', noteOrCc: 4, rx3Keycode: 0x501a, rx3Name: 'EQH', opType: 'value', channelArg: 2 },
  { id: 'm2-eqm', section: 'mixer2', primeGoName: 'CH2 MID', midiChannel: 1, midiType: 'cc', midiCode: 'CC 6', noteOrCc: 6, rx3Keycode: 0x501b, rx3Name: 'EQM', opType: 'value', channelArg: 2 },
  { id: 'm2-eql', section: 'mixer2', primeGoName: 'CH2 BASS', midiChannel: 1, midiType: 'cc', midiCode: 'CC 8', noteOrCc: 8, rx3Keycode: 0x501c, rx3Name: 'EQL', opType: 'value', channelArg: 2 },
  { id: 'm2-fader', section: 'mixer2', primeGoName: 'CH2 FADER', midiChannel: 1, midiType: 'cc', midiCode: 'CC 14', noteOrCc: 14, rx3Keycode: 0x501e, rx3Name: 'FADER', opType: 'value', channelArg: 2 },
  { id: 'm2-sweep', section: 'mixer2', primeGoName: 'CH2 SWEEP FX', midiChannel: 1, midiType: 'cc', midiCode: 'CC 11', noteOrCc: 11, rx3Keycode: 0x509d, rx3Name: 'COLOR', opType: 'value', channelArg: 2 },

  // FX (ch 4)
  { id: 'fx-on', section: 'fx', primeGoName: 'FX ON/OFF', midiChannel: 4, midiType: 'note', midiCode: 'Note 6', noteOrCc: 6, rx3Keycode: 0x448d, rx3Name: 'EFFECT (0x2012)', opType: 'press', channelArg: 15 },
  { id: 'fx-depth', section: 'fx', primeGoName: 'FX WET/DRY', midiChannel: 4, midiType: 'cc', midiCode: 'CC 4', noteOrCc: 4, rx3Keycode: 0x448f, rx3Name: 'DEPTH (0x2013)', opType: 'value', channelArg: 15 },
  { id: 'fx-a1', section: 'fx', primeGoName: 'ASSIGN 1 (<)', midiChannel: 4, midiType: 'note', midiCode: 'Note 11', noteOrCc: 11, rx3Keycode: 0x4490, rx3Name: 'BEAT -1 (0x2015)', opType: 'press', channelArg: 15 },
  { id: 'fx-a2', section: 'fx', primeGoName: 'ASSIGN 2 (>)', midiChannel: 4, midiType: 'note', midiCode: 'Note 12', noteOrCc: 12, rx3Keycode: 0x4491, rx3Name: 'BEAT +1 (0x2016)', opType: 'press', channelArg: 15 },
  { id: 'fx-sel', section: 'fx', primeGoName: 'FX SELECT Push', midiChannel: 4, midiType: 'note', midiCode: 'Note 7', noteOrCc: 7, rx3Keycode: 0x448b, rx3Name: 'BFX TYPE (0x2011)', opType: 'press', channelArg: 15 },
  { id: 'fx-tap', section: 'fx', primeGoName: 'FX TIME Push', midiChannel: 4, midiType: 'note', midiCode: 'Note 8', noteOrCc: 8, rx3Keycode: 0x4492, rx3Name: 'TAP (0x2017)', opType: 'press', channelArg: 15 },
  { id: 'fx-time', section: 'fx', primeGoName: 'FX TIME Turn', midiChannel: 4, midiType: 'encoder', midiCode: 'CC 34', noteOrCc: 34, rx3Keycode: 0x448e, rx3Name: 'TIME (0x2014)', opType: 'rotate', channelArg: 15 },
];

export const RUNTIME_GLOBALS = [
  { address: '0x02685f2c', type: 'void*', meaning: 'uiObjectManager global -> object', primeGoValue: 'heap ptr' },
  { address: '*(0x2685f2c)+100', type: 'void*', meaning: 'ui::KeyManager singleton', primeGoValue: 'heap ptr' },
  { address: '0x03256888', type: 'u32', meaning: 'drive 0 Kind 2 (USB 1) detect flag', primeGoValue: '2' },
  { address: '0x0325688c', type: '168 B', meaning: 'DevicePropertyInfo (USB 1)', primeGoValue: 'populated natively by DeviceSQL' },
  { address: '0x03256944', type: 'u32', meaning: 'drive 0 Kind 3 (USB 2) detect flag', primeGoValue: '0 (suppressed)' },
  { address: '0x03256a00', type: 'u32', meaning: 'drive 0 Kind 4 (LINK)', primeGoValue: '—' },
  { address: '0x0326f8b4', type: 'u32', meaning: 'uiConnectedMedia bitmask', primeGoValue: '0x2 (USB 1)' },
  { address: '0x0326f8b8', type: 'u32', meaning: 'browseMode', primeGoValue: '5 list, 12 source, 1 decks' },
  { address: '0x0326f8bc', type: 'u32', meaning: 'browseDevice', primeGoValue: '3 (USB 1)' },
  { address: '0x0326e128', type: 'u32', meaning: 'display refresh flag', primeGoValue: '1' },
  { address: '0x05a191fc', type: 'u32', meaning: 'browse caution message id', primeGoValue: '0 (cleared)' },
  { address: '0x0114ca10', type: 'u32[4]', meaning: 'sDbDeviceCheckFlg', primeGoValue: '[1, 0, 0, 0]' },
  { address: '0x0114c2d0', type: 'void*', meaning: 'BrowseUiIf singleton', primeGoValue: 'ptr' },
  { address: '0x01149f50', type: 'u32', meaning: 'mixer ch 1 route', primeGoValue: '0x01149f08 (deck 1)' },
  { address: '0x01149f54', type: 'u32', meaning: 'mixer ch 2 route', primeGoValue: '0x01149f10 (deck 2)' },
  { address: '0x0327488c', type: 'table', meaning: 'BrowseKeyTable (16 B stride)', primeGoValue: 'slot 3 = UiKey_Usb1' },
];

export const FUNCTION_SYMBOLS = [
  { va: '0x00320a28', symbol: 'ui::UsbMountManager::run' },
  { va: '0x00321a98', symbol: 'ui::UsbStorageManager::notify_usb_mount' },
  { va: '0x0033ba30', symbol: 'ui::DbProxy::reqAttach' },
  { va: '0x00141d9c', symbol: 'db::DbIF::mount' },
  { va: '0x000f93e4', symbol: 'Total_MainUsbMessageProc' },
  { va: '0x0027d374', symbol: 'compConnectedMedia' },
  { va: '0x0011a3cc', symbol: 'UiKey_Usb1' },
  { va: '0x000cfc58', symbol: 'BrowseUiIf::InputKey' },
  { va: '0x00363a74', symbol: 'TouchAdValueHysteresis::procAdaptValue' },
  { va: '0x002dc104', symbol: 'solveCoordToKey' },
  { va: '0x002dc440', symbol: 'TouchPanelHandler::touchOn' },
  { va: '0x002d734c', symbol: 'commRxDataProc' },
  { va: '0x00363730', symbol: 'TouchAreaProc_ListScroll::holdTouch' },
  { va: '0x001a40c0', symbol: 'DS_HW_Core_Surface_Create' },
  { va: '0x003c665c', symbol: 'ALSAAudioIODeviceType::scanForDevices + 0x54' },
  { va: '0x000104d0', symbol: 'DjEngineIF::initializeAudioDevice (stock bne preserved)' },
  { va: '0x003064cc', symbol: 'ui::PlayerInnards::onPhysicalKey' },
  { va: '0x00302a30', symbol: 'ui::PlayerInnards::onKey_TempoSlider' },
  { va: '0x002cfd5c', symbol: 'ui::Mixer::asEventCode' },
  { va: '0x00250e54', symbol: 'djengine::c_str(EnBeatEffectSelectChannel)' },
];

export const HARDWARE_COMPARISON = [
  { subsystem: 'SoC / CPU ABI', rx3: 'NXP i.MX6 Quad, ARMv7 soft-float', primeGo: 'Rockchip RK3288, ARMv7 hard-float', solution: 'Soft-float glibc 2.13 chroot (/data/rbx3-run); kernel runs EABI5 soft-float natively' },
  { subsystem: 'Display', rx3: '1280x800 landscape, mxcfb RGB565 (16 bpp)', primeGo: '800x1280 portrait, rockchipdrmfb RGB32, triple-buffered', solution: 'fbshim-tsc.so fakes 1280x800 RGB565 + rebuilt libdirectfb_fbdev.so rotates & converts' },
  { subsystem: 'Touchscreen', rx3: 'Resistive tsc2007 (/dev/tsc2007_2-0048), 6-byte read', primeGo: 'Capacitive ILI2117 (/dev/input/event0), [0,2048)^2', solution: 'fbshim-tsc.so translates evdev -> tsc2007 pipe + rotation + 2-frame debounce burst' },
  { subsystem: 'Controls', rx3: 'EUP / SUB microcontrollers over SPI', primeGo: 'ALSA MIDI "PRIME GO Control Surface" (seq 16:0)', solution: 'knobshim2.so subscribes seq 16:0 and calls ui::KeyManager::sendKey()' },
  { subsystem: 'Audio', rx3: '3x CS4344 stereo DACs + ESAI ADC', primeGo: 'Single JP11 4-ch codec (hw:1,0), 44.1kHz S24_LE', solution: 'audioshim.so intercepts ALSA PCM & ctl, interleaves master (ch0/1) + phones (ch2/3)' },
  { subsystem: 'USB & Library', rx3: '2 host ports + udev /proc/udev_usb*', primeGo: '1 rear USB-A host port (usb3/usb4) + edisksd', solution: 'Stop edisksd, usb-watch.sh mounts /media/usb1/sda1 -> /tmp/udev_usb1 FIFO + edb_streamd' },
];

export const PRIME4_HARDWARE_COMPARISON = [
  { subsystem: 'SoC / CPU ABI', rx3: 'NXP i.MX6 Quad, ARMv7 soft-float', target: 'Rockchip RK3288 (JC11), Linux PREEMPT_RT ARMv7 hard-float', solution: 'Soft-float glibc 2.13 chroot (/data/rbx3-run); kernel runs EABI5 soft-float natively' },
  { subsystem: 'Display', rx3: '1280x800 landscape, mxcfb RGB565 (16 bpp)', target: '10.1" MIPI-DSI (urt,umo-p080md-t), RGB32, DT inmusic,panel-rotation', solution: 'fbshim-tsc.so fakes 1280x800 RGB565; rebuilt libdirectfb_fbdev.so reads DFB_ROTATE / DFB_CONVERT_32' },
  { subsystem: 'Touchscreen', rx3: 'Resistive tsc2007 (/dev/tsc2007_2-0048), 6-byte read', target: 'Capacitive evdev (/dev/input/event*) queried dynamically via EVIOCGABS', solution: 'fbshim-tsc.so auto-probes EV_ABS evdev, reads min/max bounds, applies rotation matrix' },
  { subsystem: 'Controls', rx3: 'EUP / SUB microcontrollers over SPI', target: 'ALSA MIDI PRIME 4 Control Surface & Mixer (ch 0-3, 4-5, 6-7, 15)', solution: 'knobshim2.so auto-detects JC11, binds ALSA seq ports, sends SysEx init/LED/OLED & translates MIDI' },
  { subsystem: 'Audio', rx3: '3x CS4344 stereo DACs + ESAI ADC', target: 'XMOS USB Audio ("PRIME 4 Audio"), multi-channel S24_LE/S32_LE', solution: 'audioshim.so scans /proc/asound/cards, negotiates hw channels (4/8/10ch) & interleaves Master + Cue' },
  { subsystem: 'Storage (USB/SD/SATA)', rx3: '2 host ports + udev /proc/udev_usb*', target: '4 USB ports, external SD card bay (sd-mux), internal SATA-USB bay (jms578)', solution: 'usb-watch.sh (JC11 all-mode) mounts non-system USB/SATA/SD -> /media/usb1/sda1 -> /tmp/udev_usb1' },
];

export const PRIME4_CONTROL_MAPPINGS: ControlMapping[] = [
  // Global (ch 15)
  { id: 'p4-g-view', section: 'global', primeGoName: 'VIEW', midiChannel: 15, midiType: 'note', midiCode: 'Note 7', noteOrCc: 7, rx3Keycode: 0x0202, rx3Name: 'K_BROWSE', opType: 'press', channelArg: 15 },
  { id: 'p4-g-fwd', section: 'global', primeGoName: 'FWD', midiChannel: 15, midiType: 'note', midiCode: 'Note 4', noteOrCc: 4, rx3Keycode: 0x0207, rx3Name: 'K_SOURCE', opType: 'press', channelArg: 15 },
  { id: 'p4-g-back', section: 'global', primeGoName: 'BACK', midiChannel: 15, midiType: 'note', midiCode: 'Note 3', noteOrCc: 3, rx3Keycode: 0x420d, rx3Name: 'K_BACK', opType: 'press', channelArg: 15 },
  { id: 'p4-g-browse-push', section: 'global', primeGoName: 'Browse Push', midiChannel: 15, midiType: 'note', midiCode: 'Note 6', noteOrCc: 6, rx3Keycode: 0x420c, rx3Name: 'K_SELECTOR', opType: 'press', channelArg: 15 },
  { id: 'p4-g-browse-turn', section: 'global', primeGoName: 'Browse Encoder', midiChannel: 15, midiType: 'encoder', midiCode: 'CC 5', noteOrCc: 5, rx3Keycode: 0x420c, rx3Name: 'K_SELECTOR', opType: 'rotate', channelArg: 15 },
  { id: 'p4-g-load1', section: 'global', primeGoName: 'LOAD L (Deck 1)', midiChannel: 15, midiType: 'note', midiCode: 'Note 1', noteOrCc: 1, rx3Keycode: 0x4311, rx3Name: 'K_LOAD (D1)', opType: 'press', channelArg: 1 },
  { id: 'p4-g-load2', section: 'global', primeGoName: 'LOAD R (Deck 2)', midiChannel: 15, midiType: 'note', midiCode: 'Note 2', noteOrCc: 2, rx3Keycode: 0x4311, rx3Name: 'K_LOAD (D2)', opType: 'press', channelArg: 2 },
  { id: 'p4-g-cuemix', section: 'global', primeGoName: 'HEADPHONES MIX', midiChannel: 15, midiType: 'cc', midiCode: 'CC 9', noteOrCc: 9, rx3Keycode: 0x4405, rx3Name: 'K_HPMIX', opType: 'value', channelArg: 15, notes: 'Prime 4 Mixxx/JC11 CC 9 (vs GO CC 12)' },
  { id: 'p4-g-cuegain', section: 'global', primeGoName: 'HEADPHONES VOL', midiChannel: 15, midiType: 'cc', midiCode: 'CC 10', noteOrCc: 10, rx3Keycode: 0x4406, rx3Name: 'K_HPLEVEL', opType: 'value', channelArg: 15, notes: 'Prime 4 Mixxx/JC11 CC 10 (vs GO CC 13)' },
  { id: 'p4-g-split', section: 'global', primeGoName: 'SPLIT CUE', midiChannel: 15, midiType: 'note', midiCode: 'Note 11', noteOrCc: 11, rx3Keycode: 0x4407, rx3Name: 'K_SPLIT', opType: 'press', channelArg: 15 },
  { id: 'p4-g-xfader', section: 'global', primeGoName: 'CROSSFADER', midiChannel: 15, midiType: 'cc', midiCode: 'CC 14', noteOrCc: 14, rx3Keycode: 0x6017, rx3Name: 'K_XFADER', opType: 'value', channelArg: 15 },

  // Deck 1 (Left Platter -> ch 4 on Prime 4)
  { id: 'p4-d1-play', section: 'deck1', primeGoName: 'PLAY / PAUSE', midiChannel: 4, midiType: 'note', midiCode: 'Note 10', noteOrCc: 10, rx3Keycode: 0x4101, rx3Name: 'PLAY', opType: 'press', channelArg: 1 },
  { id: 'p4-d1-cue', section: 'deck1', primeGoName: 'CUE', midiChannel: 4, midiType: 'note', midiCode: 'Note 9', noteOrCc: 9, rx3Keycode: 0x4102, rx3Name: 'CUE', opType: 'press', channelArg: 1 },
  { id: 'p4-d1-sync', section: 'deck1', primeGoName: 'SYNC', midiChannel: 4, midiType: 'note', midiCode: 'Note 8', noteOrCc: 8, rx3Keycode: 0x4112, rx3Name: 'SYNC', opType: 'press', channelArg: 1 },
  { id: 'p4-d1-censor', section: 'deck1', primeGoName: 'CENSOR / REV', midiChannel: 4, midiType: 'note', midiCode: 'Note 1', noteOrCc: 1, rx3Keycode: 0x4103, rx3Name: 'SLIP REV', opType: 'press', channelArg: 1 },
  { id: 'p4-d1-keylock', section: 'deck1', primeGoName: 'KEY LOCK', midiChannel: 4, midiType: 'note', midiCode: 'Note 34', noteOrCc: 34, rx3Keycode: 0x4108, rx3Name: 'MASTER TEMPO', opType: 'press', channelArg: 1 },
  { id: 'p4-d1-slip', section: 'deck1', primeGoName: 'SLIP', midiChannel: 4, midiType: 'note', midiCode: 'Note 36', noteOrCc: 36, rx3Keycode: 0x4105, rx3Name: 'SLIP', opType: 'press', channelArg: 1 },
  { id: 'p4-d1-loopin', section: 'deck1', primeGoName: 'LOOP IN', midiChannel: 4, midiType: 'note', midiCode: 'Note 37', noteOrCc: 37, rx3Keycode: 0x410d, rx3Name: 'LOOP IN', opType: 'press', channelArg: 1 },
  { id: 'p4-d1-loopout', section: 'deck1', primeGoName: 'LOOP OUT', midiChannel: 4, midiType: 'note', midiCode: 'Note 38', noteOrCc: 38, rx3Keycode: 0x410e, rx3Name: 'LOOP OUT', opType: 'press', channelArg: 1 },
  { id: 'p4-d1-jog-touch', section: 'deck1', primeGoName: 'JOG Touch', midiChannel: 4, midiType: 'note', midiCode: 'Note 33', noteOrCc: 33, rx3Keycode: 0x4306, rx3Name: 'JOGTOUCH', opType: 'press', channelArg: 1 },
  { id: 'p4-d1-jog-rot', section: 'deck1', primeGoName: 'JOG Rotate (14-bit)', midiChannel: 4, midiType: 'cc14', midiCode: 'CC 0x37 / 0x4D', noteOrCc: 0x37, noteOrCcLo: 0x4d, rx3Keycode: 0x4305, rx3Name: 'JOGROT', opType: 'rotate', channelArg: 1, notes: 'JOG_PPR=512 default on JC11' },
  { id: 'p4-d1-pitch', section: 'deck1', primeGoName: 'PITCH Fader (14-bit)', midiChannel: 4, midiType: 'cc14', midiCode: 'CC 0x1F / 0x4B', noteOrCc: 0x1f, noteOrCcLo: 0x4b, rx3Keycode: 0x4109, rx3Name: 'TEMPO SLIDER', opType: 'value', channelArg: 1 },

  // Deck 2 (Right Platter -> ch 5 on Prime 4)
  { id: 'p4-d2-play', section: 'deck2', primeGoName: 'PLAY / PAUSE', midiChannel: 5, midiType: 'note', midiCode: 'Note 10', noteOrCc: 10, rx3Keycode: 0x4101, rx3Name: 'PLAY', opType: 'press', channelArg: 2 },
  { id: 'p4-d2-cue', section: 'deck2', primeGoName: 'CUE', midiChannel: 5, midiType: 'note', midiCode: 'Note 9', noteOrCc: 9, rx3Keycode: 0x4102, rx3Name: 'CUE', opType: 'press', channelArg: 2 },
  { id: 'p4-d2-sync', section: 'deck2', primeGoName: 'SYNC', midiChannel: 5, midiType: 'note', midiCode: 'Note 8', noteOrCc: 8, rx3Keycode: 0x4112, rx3Name: 'SYNC', opType: 'press', channelArg: 2 },
  { id: 'p4-d2-jog-touch', section: 'deck2', primeGoName: 'JOG Touch', midiChannel: 5, midiType: 'note', midiCode: 'Note 33', noteOrCc: 33, rx3Keycode: 0x4306, rx3Name: 'JOGTOUCH', opType: 'press', channelArg: 2 },
  { id: 'p4-d2-jog-rot', section: 'deck2', primeGoName: 'JOG Rotate (14-bit)', midiChannel: 5, midiType: 'cc14', midiCode: 'CC 0x37 / 0x4D', noteOrCc: 0x37, noteOrCcLo: 0x4d, rx3Keycode: 0x4305, rx3Name: 'JOGROT', opType: 'rotate', channelArg: 2 },
  { id: 'p4-d2-pitch', section: 'deck2', primeGoName: 'PITCH Fader (14-bit)', midiChannel: 5, midiType: 'cc14', midiCode: 'CC 0x1F / 0x4B', noteOrCc: 0x1f, noteOrCcLo: 0x4b, rx3Keycode: 0x4109, rx3Name: 'TEMPO SLIDER', opType: 'value', channelArg: 2 },

  // Mixer ch 0..3 (default ch 0 -> RX3 Deck 1, ch 1 -> RX3 Deck 2)
  { id: 'p4-m1-gain', section: 'mixer1', primeGoName: 'CH1 TRIM', midiChannel: 0, midiType: 'cc', midiCode: 'CC 3', noteOrCc: 3, rx3Keycode: 0x5019, rx3Name: 'TRIM', opType: 'value', channelArg: 1 },
  { id: 'p4-m1-eqh', section: 'mixer1', primeGoName: 'CH1 EQ HIGH', midiChannel: 0, midiType: 'cc', midiCode: 'CC 4', noteOrCc: 4, rx3Keycode: 0x501a, rx3Name: 'EQH', opType: 'value', channelArg: 1 },
  { id: 'p4-m1-eqm', section: 'mixer1', primeGoName: 'CH1 EQ MID', midiChannel: 0, midiType: 'cc', midiCode: 'CC 6', noteOrCc: 6, rx3Keycode: 0x501b, rx3Name: 'EQM', opType: 'value', channelArg: 1 },
  { id: 'p4-m1-eql', section: 'mixer1', primeGoName: 'CH1 EQ LOW', midiChannel: 0, midiType: 'cc', midiCode: 'CC 8', noteOrCc: 8, rx3Keycode: 0x501c, rx3Name: 'EQL', opType: 'value', channelArg: 1 },
  { id: 'p4-m1-fader', section: 'mixer1', primeGoName: 'CH1 LINE FADER', midiChannel: 0, midiType: 'cc', midiCode: 'CC 14', noteOrCc: 14, rx3Keycode: 0x501e, rx3Name: 'FADER', opType: 'value', channelArg: 1 },
  { id: 'p4-m1-filter', section: 'mixer1', primeGoName: 'CH1 SWEEP FX (oled[5])', midiChannel: 0, midiType: 'cc', midiCode: 'CC 11', noteOrCc: 11, rx3Keycode: 0x509d, rx3Name: 'COLOR', opType: 'value', channelArg: 1 },
  { id: 'p4-m1-fx1', section: 'mixer1', primeGoName: 'CH1 FX1 ASSIGN', midiChannel: 0, midiType: 'note', midiCode: 'Note 1', noteOrCc: 1, rx3Keycode: 0x448c, rx3Name: 'BFX CH (CH1/MST)', opType: 'press', channelArg: 15 },

  { id: 'p4-m2-gain', section: 'mixer2', primeGoName: 'CH2 TRIM', midiChannel: 1, midiType: 'cc', midiCode: 'CC 3', noteOrCc: 3, rx3Keycode: 0x5019, rx3Name: 'TRIM', opType: 'value', channelArg: 2 },
  { id: 'p4-m2-eqh', section: 'mixer2', primeGoName: 'CH2 EQ HIGH', midiChannel: 1, midiType: 'cc', midiCode: 'CC 4', noteOrCc: 4, rx3Keycode: 0x501a, rx3Name: 'EQH', opType: 'value', channelArg: 2 },
  { id: 'p4-m2-eqm', section: 'mixer2', primeGoName: 'CH2 EQ MID', midiChannel: 1, midiType: 'cc', midiCode: 'CC 6', noteOrCc: 6, rx3Keycode: 0x501b, rx3Name: 'EQM', opType: 'value', channelArg: 2 },
  { id: 'p4-m2-eql', section: 'mixer2', primeGoName: 'CH2 EQ LOW', midiChannel: 1, midiType: 'cc', midiCode: 'CC 8', noteOrCc: 8, rx3Keycode: 0x501c, rx3Name: 'EQL', opType: 'value', channelArg: 2 },
  { id: 'p4-m2-fader', section: 'mixer2', primeGoName: 'CH2 LINE FADER', midiChannel: 1, midiType: 'cc', midiCode: 'CC 14', noteOrCc: 14, rx3Keycode: 0x501e, rx3Name: 'FADER', opType: 'value', channelArg: 2 },
  { id: 'p4-m2-filter', section: 'mixer2', primeGoName: 'CH2 SWEEP FX (oled[6])', midiChannel: 1, midiType: 'cc', midiCode: 'CC 11', noteOrCc: 11, rx3Keycode: 0x509d, rx3Name: 'COLOR', opType: 'value', channelArg: 2 },
  { id: 'p4-m2-fx1', section: 'mixer2', primeGoName: 'CH2 FX1 ASSIGN', midiChannel: 1, midiType: 'note', midiCode: 'Note 1', noteOrCc: 1, rx3Keycode: 0x448c, rx3Name: 'BFX CH (CH2/MST)', opType: 'press', channelArg: 15 },

  // FX1 Beat FX Strip (ch 6, oled[0..3]) & FX2 Sound Color FX Strip (ch 7, oled[4..7])
  { id: 'p4-fx1-type', section: 'fx', primeGoName: 'FX1 SELECT (oled[0])', midiChannel: 6, midiType: 'encoder', midiCode: 'CC 1 (ch 6)', noteOrCc: 1, rx3Keycode: 0x448b, rx3Name: 'BFX TYPE (0x2011)', opType: 'rotate', channelArg: 15, notes: 'SHIFT + CC 1 resyncs OLED label without changing RX3 FX' },
  { id: 'p4-fx1-time', section: 'fx', primeGoName: 'FX1 TIME (oled[1])', midiChannel: 6, midiType: 'encoder', midiCode: 'CC 2 (ch 6/7)', noteOrCc: 2, rx3Keycode: 0x448e, rx3Name: 'TIME (0x2014)', opType: 'rotate', channelArg: 15 },
  { id: 'p4-fx1-route', section: 'fx', primeGoName: 'FX1/2 ROUTE (oled[2])', midiChannel: 6, midiType: 'encoder', midiCode: 'CC 3 (ch 6/7)', noteOrCc: 3, rx3Keycode: 0x448c, rx3Name: 'BFX CH (0x2010)', opType: 'value', channelArg: 15, notes: 'Selects CH 1 / CH 2 / MST / MIC' },
  { id: 'p4-fx1-depth', section: 'fx', primeGoName: 'FX1/2 WET/DRY (oled[3/7])', midiChannel: 6, midiType: 'cc', midiCode: 'CC 4 (ch 6/7)', noteOrCc: 4, rx3Keycode: 0x448f, rx3Name: 'DEPTH (0x2013)', opType: 'value', channelArg: 15 },
  { id: 'p4-fx1-on', section: 'fx', primeGoName: 'FX1 ON/OFF (oled[3])', midiChannel: 6, midiType: 'note', midiCode: 'Note 6 (ch 6)', noteOrCc: 6, rx3Keycode: 0x448d, rx3Name: 'EFFECT (0x2012)', opType: 'press', channelArg: 15, notes: 'Steady LED 127/1' },
  { id: 'p4-fx1-tap', section: 'fx', primeGoName: 'FX1 TAP (oled[1])', midiChannel: 6, midiType: 'note', midiCode: 'Note 7 (ch 6)', noteOrCc: 7, rx3Keycode: 0x4492, rx3Name: 'TAP (0x2017)', opType: 'press', channelArg: 15 },
  { id: 'p4-fx1-reset', section: 'fx', primeGoName: 'FX1 RESET (oled[1/2])', midiChannel: 6, midiType: 'note', midiCode: 'Note 8 (ch 6)', noteOrCc: 8, rx3Keycode: 0x448c, rx3Name: 'RESET -> MST', opType: 'press', channelArg: 15 },
  { id: 'p4-fx1-bm', section: 'fx', primeGoName: 'FX1/2 BEAT < / >', midiChannel: 6, midiType: 'note', midiCode: 'Note 9 / 10 (ch 6/7)', noteOrCc: 9, rx3Keycode: 0x4490, rx3Name: 'BEAT -1 / +1', opType: 'press', channelArg: 15 },
  { id: 'p4-fx2-cfx', section: 'fx', primeGoName: 'FX2 COLOR FX SELECT (oled[4])', midiChannel: 7, midiType: 'encoder', midiCode: 'CC 1 (ch 7)', noteOrCc: 1, rx3Keycode: 0x50a6, rx3Name: 'FILTER..CRUSH (6)', opType: 'press', channelArg: 1, notes: 'Cycles all 6 RX3 Color FX incl. SPACE & CRUSH on Ch 1 & 2' },
  { id: 'p4-fx2-on', section: 'fx', primeGoName: 'FX2 COLOR FX ON/OFF (oled[4])', midiChannel: 7, midiType: 'note', midiCode: 'Note 6 (ch 7)', noteOrCc: 6, rx3Keycode: 0x50a6, rx3Name: 'COLOR FX TOGGLE', opType: 'press', channelArg: 1 },
  { id: 'p4-fx2-quant', section: 'fx', primeGoName: 'FX2 QUANTIZE (oled[5])', midiChannel: 7, midiType: 'note', midiCode: 'Note 7 (ch 7)', noteOrCc: 7, rx3Keycode: 0x0493, rx3Name: 'FX QUANTIZE', opType: 'press', channelArg: 15 },
  { id: 'p4-fx2-reset', section: 'fx', primeGoName: 'FX2 RESET CFX (oled[4])', midiChannel: 7, midiType: 'note', midiCode: 'Note 8 (ch 7)', noteOrCc: 8, rx3Keycode: 0x50a6, rx3Name: 'RESET -> FILTER', opType: 'press', channelArg: 1 },
];

export const PRIME4_SYSEX_REFERENCE = [
  { name: 'Control Surface Init', hex: 'F0 00 02 0B 7F 08 60 00 04 04 01 01 03 F7', purpose: 'Wakes JC11 surface in Engine OS MIDI streaming mode' },
  { name: 'Mixer LED Enable', hex: 'F0 00 02 0B 00 08 65 00 01 01 F7', purpose: 'Enables Denon Prime 4 mixer channel/cue/VU LED feedback' },
  { name: 'Normal USB Mode', hex: 'F0 00 02 0B 00 08 63 00 01 00 F7', purpose: 'Commits standalone controller operational state' },
  { name: 'RGB Pad / Button LED', hex: 'F0 00 02 0B 7F 08 03 00 05 <zone> <ctrl> <R> <G> <B> F7', purpose: 'Sets per-button/pad 7-bit RGB color (Cue, Play, Hot Cue pads)' },
  { name: 'FX OLED Text / Clear', hex: 'F0 00 02 0B 00 08 08 00 <4+len> <screen 0..7> <size 02|03> <align 01> <pos 00> <ASCII...> F7', purpose: 'Renders ASCII label (size=02) or clears OLED (size=03, len=04) before redraw' },
  { name: 'FX OLED Bar Meter', hex: 'F0 00 02 0B 00 08 09 00 09 <screen 0..7> 7F 00 01 01 00 03 <start 0..7F> <end 0..7F> F7', purpose: 'Draws bottom progress/bipolar meter bar under OLED text without flicker' },
];

