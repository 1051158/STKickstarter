// Setup of a Vindje over Bluetooth. Protocol: firmware/README.md "Setup over Bluetooth" and firmware-display/README.md
// "Names, colours and lost mode". The user holds the button for 3 seconds; for 2 minutes the Vindje advertises and
// shows a 6-digit code. Writes count only after the right code from the same connection, and disconnecting after the
// writes closes the window.
import { PermissionsAndroid, Platform } from 'react-native';
import BleManager, { BleState } from 'react-native-ble-manager';
import { t } from './i18n';
import { NAME_LEN } from './profile';

const uuid = (n: number) => `424f000${n}-ceeb-4013-a183-aeb2de5dbed2`;
const SERVICE = uuid(1);
const UNLOCK = uuid(2);
const GROUP = uuid(3);
const NAME = uuid(4);
const FRIENDS = uuid(5);
const PRESETS = uuid(6);
const COLOR = uuid(7);
const SECRET = uuid(8);
const LOCK = uuid(9);

export const PRESET_LEN = 26;
export const MAX_PRESETS = 8;
const TIMEOUT_MS = 20000;
const MAX_WRITE = 512; // the library cuts a write in pieces of 20 bytes by default, which the Vindje would refuse

export class BleError extends Error {
  constructor(public kind: keyof typeof t.ble) {
    super(t.ble[kind]);
  }
}

// Text on the Vindje is printable ASCII: drop accents, replace anything else, cut to maxLen. Can be empty.
export function boardText(text: string, maxLen = Infinity): string {
  return text
    .normalize('NFKD')
    .replace(/[̀-ͯ]/g, '')
    .replace(/[^\x20-\x7e]/g, '?')
    .trim()
    .slice(0, maxLen)
    .trim();
}

export const ascii = (text: string) => Array.from(text, (c) => c.charCodeAt(0));
export const hexBytes = (hex: string) => (hex.match(/../g) ?? []).map((b) => parseInt(b, 16));

export type Board = { id: string; deviceId: string }; // id: the phone's own name for it. deviceId: as in Vindje-<ID>
export type BoardSetup = {
  group: { id: string; key: string };
  name: string;
  color: string;
  friends: { deviceId: string; name: string }[];
  presets: string[];
  secret: number[];
};
export type Session = {
  deviceId: string;
  canBeLost: boolean; // false on old firmware
  unlock(code: string): Promise<'open' | 'lost'>;
  prove(secret: number[]): Promise<boolean>; // unlocks a lost Vindje with the secret of its owner
  write(setup: BoardSetup): Promise<void>;
  lock(deviceId: string, tag: number[]): Promise<void>; // tells this Vindje that another one is lost
  disconnect(): void;
  onDisconnect(handler: () => void): void;
};

async function bluetoothOn(): Promise<void> {
  await BleManager.start({ showAlert: false });
  if (Platform.OS === 'android') {
    const { BLUETOOTH_SCAN, BLUETOOTH_CONNECT, ACCESS_FINE_LOCATION } = PermissionsAndroid.PERMISSIONS;
    const wanted = Number(Platform.Version) >= 31 ? [BLUETOOTH_SCAN, BLUETOOTH_CONNECT] : [ACCESS_FINE_LOCATION];
    const got = await PermissionsAndroid.requestMultiple(wanted);
    if (wanted.some((p) => got[p] !== 'granted')) throw new BleError('denied');
  }
  let state = await BleManager.checkState();
  if (state === BleState.Unknown || state === BleState.Resetting) {
    // iOS is still starting Bluetooth, or asking for permission
    state = await new Promise<BleState>((resolve) => {
      const sub = BleManager.onDidUpdateState((e) => {
        if (e.state === BleState.Unknown || e.state === BleState.Resetting) return;
        sub.remove();
        resolve(e.state);
      });
    });
  }
  if (state === BleState.Unauthorized) throw new BleError('denied');
  if (state === BleState.Unsupported) throw new BleError('unsupported');
  if (state !== BleState.On) {
    if (Platform.OS !== 'android') throw new BleError('off');
    await BleManager.enableBluetooth().catch(() => Promise.reject(new BleError('off')));
  }
}

// Looks for Vindjes with their setup open, until you call the function it returns.
export async function scanBoards(onFound: (board: Board) => void): Promise<() => void> {
  await bluetoothOn();
  const sub = BleManager.onDiscoverPeripheral((p) => {
    // The name in the advert first: iOS remembers an old name.
    const deviceId = /^(?:Vindje|Buddy)-([0-9A-F]{4})$/i.exec(p.advertising.localName ?? p.name ?? '')?.[1];
    if (deviceId) onFound({ id: p.id, deviceId: deviceId.toUpperCase() });
  });
  const stop = () => {
    sub.remove();
    BleManager.stopScan().catch(() => {});
  };
  try {
    await BleManager.scan({ serviceUUIDs: [SERVICE], allowDuplicates: true });
  } catch {
    stop();
    throw new BleError('failed');
  }
  return stop;
}

export async function connectBoard({ id, deviceId }: Board): Promise<Session> {
  let wrongTries = 0;
  let disconnectHandler = () => {};
  let drop = (_: BleError) => {};
  const dropped = new Promise<never>((_, reject) => {
    drop = reject;
  });
  dropped.catch(() => {});
  const sub = BleManager.onDisconnectPeripheral((e) => {
    if (e.peripheral !== id) return;
    sub.remove();
    drop(new BleError('closed'));
    disconnectHandler();
  });

  function disconnect() {
    sub.remove();
    BleManager.disconnect(id).catch(() => {});
  }

  // Turns a failed or hanging Bluetooth call into a clear error: a dropped link means setup closed on the Vindje.
  async function step<T>(work: Promise<T>): Promise<T> {
    let timer: ReturnType<typeof setTimeout> | undefined;
    const timeout = new Promise<never>((_, reject) => {
      timer = setTimeout(() => reject(new BleError('closed')), TIMEOUT_MS);
    });
    try {
      return await Promise.race([work, dropped, timeout]);
    } catch (e) {
      if (e instanceof BleError) throw e;
      // The library can report the failed call just before it reports the dropped link.
      const connected = await BleManager.isPeripheralConnected(id).catch(() => false);
      throw new BleError(connected ? 'failed' : 'closed');
    } finally {
      clearTimeout(timer);
    }
  }
  const write = (chr: string, data: number[]) => step(BleManager.write(id, SERVICE, chr, data, MAX_WRITE));
  const unlockState = async () => (await step(BleManager.read(id, SERVICE, UNLOCK)))[0];

  let known: Set<string>;
  try {
    await step(BleManager.connect(id));
    if (Platform.OS === 'android') {
      await step(BleManager.createBond(id)); // iOS pairs by itself at the first write
      await BleManager.requestMTU(id, 517).catch(() => {});
    }
    const info = await step(BleManager.retrieveServices(id, [SERVICE]));
    known = new Set(info.characteristics?.map((c) => c.characteristic.toLowerCase()));
  } catch (e) {
    disconnect();
    throw e;
  }
  const modern = known.has(LOCK);

  return {
    deviceId,
    canBeLost: modern,
    async unlock(code) {
      let state: number;
      try {
        await write(UNLOCK, ascii(code));
        state = await unlockState();
      } catch (e) {
        // After a third wrong code the Vindje drops the link before we can read the answer.
        throw (e as BleError).kind === 'closed' && wrongTries >= 2 ? new BleError('tooManyTries') : e;
      }
      if (state === 1) return 'open';
      if (state === 2) return 'lost';
      wrongTries++;
      throw new BleError(wrongTries >= 3 ? 'tooManyTries' : 'wrongCode');
    },
    async prove(secret) {
      await write(SECRET, secret);
      return (await unlockState()) === 1;
    },
    async write({ group, name, color, friends, presets, secret }) {
      await write(GROUP, [...hexBytes(group.id), ...hexBytes(group.key)]);
      await write(NAME, ascii(boardText(name, NAME_LEN) || deviceId));
      const lines = friends
        .slice(0, modern ? 9 : 8)
        .map((f) => `${f.deviceId} ${boardText(f.name, NAME_LEN) || f.deviceId}`);
      await write(FRIENDS, ascii(lines.join('\n')));
      // Empty brings back the six defaults.
      const texts = presets.map((p) => boardText(p, PRESET_LEN)).filter(Boolean);
      await write(PRESETS, ascii(texts.slice(0, MAX_PRESETS).join('\n')));
      if (!modern) return;
      await write(COLOR, hexBytes(color.slice(1)));
      await write(SECRET, secret);
    },
    lock: (lostId, tag) => write(LOCK, [...ascii(lostId), ...tag]),
    disconnect,
    onDisconnect(handler) {
      disconnectHandler = handler;
    },
  };
}
