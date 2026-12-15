// Setup of a Buddy board over Web Bluetooth. Protocol: firmware/README.md "Bluetooth" and firmware/demo/setup.py.
// The user holds the board's USER button for 3 seconds; for 2 minutes it advertises as Buddy-<ID> and shows a
// 6-digit code. Writes count only after the right code from the same connection, and disconnecting after the
// writes closes the window.

const uuid = (n: string) => `424f000${n}-ceeb-4013-a183-aeb2de5dbed2`;
const SERVICE = uuid('1');
const UNLOCK = uuid('2');
const GROUP = uuid('3');
const NAME = uuid('4');
const FRIENDS = uuid('5');
const PRESETS = uuid('6');

const NAME_LEN = 12;
const MAX_FRIENDS = 8;
export const PRESET_LEN = 26;
export const MAX_PRESETS = 8;
const TIMEOUT_MS = 20000;

// The few Web Bluetooth types we use; TypeScript's DOM lib doesn't have them.
type Characteristic = {
  writeValueWithResponse(value: BufferSource): Promise<void>;
  readValue(): Promise<DataView>;
};
type Gatt = {
  connected: boolean;
  connect(): Promise<Gatt>;
  disconnect(): void;
  getPrimaryService(uuid: string): Promise<{ getCharacteristic(uuid: string): Promise<Characteristic> }>;
};
type Device = EventTarget & { name?: string; gatt?: Gatt };
type Bluetooth = {
  requestDevice(options: { filters: { namePrefix: string }[]; optionalServices: string[] }): Promise<Device>;
};

function bluetooth(): Bluetooth | undefined {
  return typeof navigator === 'undefined' ? undefined : (navigator as Navigator & { bluetooth?: Bluetooth }).bluetooth;
}

export const bleSupported = () => bluetooth() !== undefined;

export type BleErrorKind = 'cancelled' | 'closed' | 'wrongCode' | 'tooManyTries' | 'failed';

export class BleError extends Error {
  constructor(public kind: BleErrorKind, message: string) {
    super(message);
  }
}

const messages: Record<BleErrorKind, string> = {
  cancelled: 'No board picked. Hold the button on your board for 3 seconds, then try again.',
  closed: 'The board closed setup. Hold its button for 3 seconds and try again.',
  wrongCode: 'That code is wrong. Check the code on the board.',
  tooManyTries: 'Three wrong codes closed setup. Hold the button on your board for 3 seconds and try again.',
  failed: 'Something went wrong with Bluetooth. Try again.',
};

export const bleError = (kind: BleErrorKind) => new BleError(kind, messages[kind]);
const fail = bleError;

// Text on the board is printable ASCII: drop accents, replace anything else, cut to maxLen. Can be empty.
export function boardText(text: string, maxLen = Infinity): string {
  return text
    .normalize('NFKD')
    .replace(/[̀-ͯ]/g, '')
    .replace(/[^\x20-\x7e]/g, '?')
    .trim()
    .slice(0, maxLen)
    .trim();
}

export type Friend = { deviceId: string; name: string };

function friendsText(friends: Friend[]): string {
  return friends
    .slice(0, MAX_FRIENDS)
    .map((f) => `${f.deviceId} ${boardText(f.name, NAME_LEN) || f.deviceId}`)
    .join('\n');
}

const encoder = new TextEncoder();

function hexBytes(hex: string): Uint8Array {
  const len = hex.length >> 1;
  const out = new Uint8Array(len);
  for (let i = 0; i < len; i++) {
    out[i] = parseInt(hex.slice(i << 1, (i << 1) + 2), 16);
  }
  return out;
}

const ascii = (text: string) => encoder.encode(text);

export type Session = {
  deviceId: string;
  unlock(code: string): Promise<void>;
  write(group: { id: string; key: string }, name: string, friends: Friend[], presets: string[]): Promise<void>;
  disconnect(): void;
  onDisconnect(handler: () => void): void;
};

export async function connectBoard(): Promise<Session> {
  const bt = bluetooth();
  if (!bt) throw fail('failed');

  let device: Device;
  try {
    device = await bt.requestDevice({ filters: [{ namePrefix: 'Buddy-' }], optionalServices: [SERVICE] });
  } catch (e) {
    throw (e as DOMException).name === 'NotFoundError' ? fail('cancelled') : fail('failed');
  }
  const deviceId = /^Buddy-([0-9A-F]{4})$/i.exec(device.name ?? '')?.[1]?.toUpperCase();
  const gatt = device.gatt;
  if (!deviceId || !gatt) throw fail('failed');

  let wrongTries = 0;
  let disconnectHandler = () => {};
  device.addEventListener('gattserverdisconnected', () => disconnectHandler());

  // Turns a failed or hanging Bluetooth call into a clear error: a dropped link means setup closed on the board.
  async function step<T>(work: () => Promise<T>): Promise<T> {
    let timer: ReturnType<typeof setTimeout> | undefined;
    const timeout = new Promise<never>((_, reject) => {
      timer = setTimeout(() => reject(fail('closed')), TIMEOUT_MS);
    });
    try {
      return await Promise.race([work(), timeout]);
    } catch (e) {
      if (e instanceof BleError) throw e;
      if (!gatt!.connected) throw fail('closed');
      throw fail('failed');
    } finally {
      clearTimeout(timer);
    }
  }

  const server = await step(() => gatt.connect());
  const service = await step(() => server.getPrimaryService(SERVICE));
  const [unlockChr, groupChr, nameChr, friendsChr, presetsChr] = await step(() =>
    Promise.all([UNLOCK, GROUP, NAME, FRIENDS, PRESETS].map((u) => service.getCharacteristic(u))),
  );

  return {
    deviceId,
    async unlock(code) {
      // The first write makes the OS pair (Just Works); the board then checks the code for this connection.
      let unlocked: DataView;
      try {
        await step(() => unlockChr.writeValueWithResponse(ascii(code)));
        unlocked = await step(() => unlockChr.readValue());
      } catch (e) {
        // After a third wrong code the board drops the link before we can read the answer.
        throw (e as BleError).kind === 'closed' && wrongTries >= 2 ? fail('tooManyTries') : e;
      }
      if (unlocked.byteLength !== 1 || unlocked.getUint8(0) !== 1) {
        wrongTries++;
        throw fail(wrongTries >= 3 ? 'tooManyTries' : 'wrongCode');
      }
    },
    async write(group, name, friends, presets) {
      await step(() => groupChr.writeValueWithResponse(new Uint8Array([...hexBytes(group.id), ...hexBytes(group.key)])));
      await step(() => nameChr.writeValueWithResponse(ascii(boardText(name, NAME_LEN) || 'Buddy')));
      await step(() => friendsChr.writeValueWithResponse(ascii(friendsText(friends))));
      // Empty brings back the board's six defaults.
      const lines = presets.map((p) => boardText(p, PRESET_LEN)).filter(Boolean).slice(0, MAX_PRESETS);
      await step(() => presetsChr.writeValueWithResponse(ascii(lines.join('\n'))));
    },
    disconnect() {
      disconnectHandler = () => {};
      if (gatt.connected) gatt.disconnect();
    },
    onDisconnect(handler) {
      disconnectHandler = handler;
    },
  };
}
