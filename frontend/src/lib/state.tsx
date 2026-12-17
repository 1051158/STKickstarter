// Everything the screens share: who you are, your group and your Vindje. Opens with what the phone remembers, so the
// app also works without internet, and then asks the server.
import { createContext, ReactNode, useCallback, useContext, useEffect, useRef, useState } from 'react';
import { AppState as PhoneState } from 'react-native';
import { fingerprint, loadBoard, MyBoard, saveBoard } from './board';
import { t } from './i18n';
import { loadProfile, newProfile, saveProfile, UserProfile } from './profile';
import { load, loadSecret, save, saveSecret } from './store';
import {
  ApiError,
  cachedUserId,
  ensureUserId,
  fetchLatestRoomWithMembers,
  leaveRoom,
  Member,
  Room,
  setDeviceId,
  setLost,
  setProfile as sendProfile,
  subscribeRoom,
} from './supabase';

type Group = { room: Room; members: Member[] };

// The text to show for a failed request.
export function errorText(e: unknown): string {
  if (!(e instanceof ApiError)) return t.errors.offline;
  return t.errors[e.code as keyof typeof t.errors] ?? t.errors.other;
}

function useAppState() {
  const [userId, setUserId] = useState(cachedUserId);
  const [profile, setProfileState] = useState(loadProfile);
  const [board, setBoardState] = useState(loadBoard);
  const [group, setGroupState] = useState<Group | null>(() => {
    const room = loadSecret<Room>('room'); // it has the group key
    return room && { room, members: load<Member[]>('members') ?? [] };
  });
  const boardNow = useRef(board);

  const setBoard = useCallback((next: MyBoard | null) => {
    boardNow.current = next;
    saveBoard(next);
    setBoardState(next);
  }, []);

  const setGroup = useCallback((next: Group | null) => {
    saveSecret('room', next?.room ?? null);
    save('members', next?.members ?? []);
    setGroupState(next);
  }, []);

  const keepProfile = useCallback((next: UserProfile) => {
    saveProfile(next);
    setProfileState(next);
  }, []);

  // Asks the server for the group. Returns null when you are in none, throws without internet.
  const refresh = useCallback(async (): Promise<Group | null> => {
    const id = await ensureUserId();
    setUserId(id);
    let latest = await fetchLatestRoomWithMembers();
    const mine = boardNow.current;
    if (latest && mine && !mine.saved && mine.roomId === latest.room.id) {
      // The Vindje was connected or lost while there was no internet.
      await setDeviceId(latest.room.id, mine.deviceId);
      await setLost(latest.room.id, mine.lost);
      if (boardNow.current === mine) setBoard({ ...mine, saved: true });
      latest = await fetchLatestRoomWithMembers();
    }
    setGroup(latest);
    const me = latest?.members.find((m) => m.user_id === id);
    if (me && !loadProfile()) keepProfile({ ...newProfile(me.display_name), ...(me.color && { color: me.color }) });
    return latest;
  }, [setBoard, setGroup, keepProfile]);

  const refreshQuietly = useCallback(() => {
    refresh().catch(() => {}); // no internet: keep what we have
  }, [refresh]);

  useEffect(() => {
    const first = setTimeout(refreshQuietly);
    const sub = PhoneState.addEventListener('change', (s) => s === 'active' && refreshQuietly());
    return () => {
      clearTimeout(first);
      sub.remove();
    };
  }, [refreshQuietly]);

  const roomId = group?.room.id;
  useEffect(() => (roomId ? subscribeRoom(roomId, refreshQuietly) : undefined), [roomId, refreshQuietly]);

  return {
    userId,
    profile,
    room: group?.room ?? null,
    members: group?.members ?? [],
    board,
    // Is there something new that isn't on the Vindje yet?
    boardStale: Boolean(board && profile && group && board.synced !== fingerprint(group.room, profile)),
    refresh,
    async setProfile(next: UserProfile) {
      if (group) await sendProfile(group.room.id, next);
      keepProfile(next);
      refreshQuietly();
    },
    async leave() {
      if (group && userId) await leaveRoom(group.room.id, userId);
      setGroup(null);
    },
    // Remembers it on the phone first; the server hears it now or as soon as there is internet.
    setBoard(next: MyBoard) {
      setBoard({ ...next, saved: false });
      refreshQuietly();
    },
  };
}

const Context = createContext<ReturnType<typeof useAppState> | null>(null);

export function StateProvider({ children }: { children: ReactNode }) {
  return <Context.Provider value={useAppState()}>{children}</Context.Provider>;
}

export const useApp = () => useContext(Context)!;
