// Your own Vindje: what the phone last wrote to it, and the secret that makes it yours.
import * as Crypto from 'expo-crypto';
import { ascii, BleError, Session } from './ble';
import type { UserProfile } from './profile';
import { load, loadSecret, save, saveSecret } from './store';
import type { Member, Room } from './supabase';

const BOARD_KEY = 'board';
const secretKey = (deviceId: string) => `vindje-secret-${deviceId}`;

export type MyBoard = {
  deviceId: string;
  synced: string; // what was written last, see fingerprint()
  roomId: string;
  canBeLost: boolean;
  lost: boolean;
  saved: boolean; // false: the server doesn't know the device or lost state yet
};

export const loadBoard = () => load<MyBoard>(BOARD_KEY);
export const saveBoard = (board: MyBoard | null) => save(BOARD_KEY, board);

// Everything on the Vindje that can go out of date. Names of friends are left out: the Vindjes tell each other.
export const fingerprint = (room: Room, me: UserProfile) =>
  JSON.stringify([room.group_id, me.displayName, me.color, room.presets]);

// Writes everything to a Vindje after the code was right.
export async function setUpBoard(s: Session, lost: boolean, room: Room, members: Member[], userId: string, me: UserProfile): Promise<MyBoard> {
  if (lost) {
    const old = loadSecret<number[]>(secretKey(s.deviceId));
    if (!old || !(await s.prove(old))) throw new BleError('notYours');
  }
  const secret = Array.from(Crypto.getRandomBytes(16)); // a new one each time, so old lock requests stop working
  await s.write({
    group: { id: room.group_id, key: room.group_key },
    name: me.displayName,
    color: me.color,
    friends: members
      .filter((m) => m.user_id !== userId && m.device_id && m.device_id !== s.deviceId)
      .map((m) => ({ deviceId: m.device_id!, name: m.display_name })),
    presets: room.presets,
    secret,
  });
  saveSecret(secretKey(s.deviceId), secret);
  return {
    deviceId: s.deviceId,
    synced: fingerprint(room, me),
    roomId: room.id,
    canBeLost: s.canBeLost,
    lost: false,
    saved: false,
  };
}

// Gives a friend's Vindje the request to lock ours. The lost one checks the tag against its own secret.
export async function reportLost(s: Session, deviceId: string): Promise<void> {
  const secret = loadSecret<number[]>(secretKey(deviceId));
  if (!secret) throw new BleError('notYours');
  if (!s.canBeLost) throw new BleError('tooOld');
  const data = new Uint8Array([...ascii('VINDJE LOST'), ...secret, ...ascii(deviceId)]);
  const hash = await Crypto.digest(Crypto.CryptoDigestAlgorithm.SHA256, data);
  await s.lock(deviceId, Array.from(new Uint8Array(hash)).slice(0, 8));
}
