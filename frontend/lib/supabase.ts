// Lightweight Supabase client (Auth + PostgREST + Realtime Broadcast) using native fetch & WebSocket.
// Replaces the full @supabase/supabase-js bundle (~250 KB with unused Storage/Functions/WebAuthn/MFA)
// while remaining 100% wire- and localStorage-compatible with Supabase.

const rawUrl = process.env.EXPO_PUBLIC_SUPABASE_URL;
const key = process.env.EXPO_PUBLIC_SUPABASE_PUBLISHABLE_KEY;

if (!rawUrl || !key) {
  throw new Error(
    'Missing EXPO_PUBLIC_SUPABASE_URL or EXPO_PUBLIC_SUPABASE_PUBLISHABLE_KEY. Copy .env.example to .env.local and fill them in.',
  );
}

const baseUrl = rawUrl.replace(/\/+$/, '');
const apiKey: string = key;

// Warm up TCP + TLS connection to Supabase as early as possible on web.
if (typeof document !== 'undefined' && document.head) {
  try {
    const origin = new URL(baseUrl).origin;
    const link = document.createElement('link');
    link.rel = 'preconnect';
    link.href = origin;
    link.crossOrigin = 'anonymous';
    document.head.appendChild(link);
  } catch {
    // ignore invalid URLs
  }
}

export type Room = {
  id: string;
  name: string;
  pin: string;
  created_by: string;
  created_at: string;
  group_id: string; // radio group for the boards: 8 hex characters, uppercase
  group_key: string; // its AES key: 32 hex characters
  presets: string[]; // quick messages for the boards: 1 to 8, each 1 to 26 printable ASCII characters
};

export type Member = {
  user_id: string;
  display_name: string;
  joined_at: string;
  device_id: string | null; // the member's board, as in Buddy-<ID>
};

type StoredSession = {
  access_token: string;
  refresh_token: string;
  expires_at?: number;
  expires_in?: number;
  user: { id: string };
};

// Matches @supabase/supabase-js default storage key so existing browser sessions stay signed in.
const storageKey = (() => {
  try {
    const host = new URL(baseUrl).hostname.split('.')[0];
    return `sb-${host}-auth-token`;
  } catch {
    return 'sb-auth-token';
  }
})();

let memSession: StoredSession | null = null;
let pendingAuth: Promise<StoredSession> | null = null;

function readStoredSession(): StoredSession | null {
  if (memSession) return memSession;
  if (typeof localStorage === 'undefined') return null;
  try {
    const raw = localStorage.getItem(storageKey);
    if (!raw) return null;
    const parsed = JSON.parse(raw) as StoredSession;
    if (parsed?.access_token && parsed?.user?.id) {
      memSession = parsed;
      return parsed;
    }
  } catch {
    // ignore corrupt storage
  }
  return null;
}

function saveSession(session: StoredSession): StoredSession {
  if (!session.expires_at && session.expires_in) {
    session.expires_at = Math.floor(Date.now() / 1000) + session.expires_in;
  }
  memSession = session;
  if (typeof localStorage !== 'undefined') {
    try {
      localStorage.setItem(storageKey, JSON.stringify(session));
    } catch {
      // ignore quota/private-mode errors
    }
  }
  return session;
}

function isFresh(session: StoredSession): boolean {
  if (!session.expires_at) return true;
  return session.expires_at - Math.floor(Date.now() / 1000) > 60;
}

async function authRequest(path: string, body: Record<string, unknown>): Promise<StoredSession> {
  const res = await fetch(`${baseUrl}/auth/v1/${path}`, {
    method: 'POST',
    headers: { apikey: apiKey, 'Content-Type': 'application/json' },
    body: JSON.stringify(body),
  });
  const json = await res.json().catch(() => ({}));
  if (!res.ok || !json?.access_token || !json?.user?.id) {
    throw new Error(json?.msg || json?.error_description || json?.message || 'Sign-in failed.');
  }
  return saveSession(json as StoredSession);
}

async function ensureSession(): Promise<StoredSession> {
  const existing = readStoredSession();
  if (existing && isFresh(existing)) return existing;
  if (pendingAuth) return pendingAuth;
  pendingAuth = (async () => {
    try {
      if (existing?.refresh_token) {
        try {
          return await authRequest('token?grant_type=refresh_token', { refresh_token: existing.refresh_token });
        } catch {
          // refresh token invalid/expired; fall through to anonymous sign-in
        }
      }
      return await authRequest('signup', {});
    } finally {
      pendingAuth = null;
    }
  })();
  return pendingAuth;
}

export function getCachedUserId(): string | null {
  const s = readStoredSession();
  return s && isFresh(s) ? s.user.id : null;
}

export async function ensureUserId(): Promise<string> {
  const session = await ensureSession();
  return session.user.id;
}

async function rest<T>(path: string, init?: { method?: string; body?: unknown; single?: boolean }): Promise<T> {
  const session = await ensureSession();
  const headers: Record<string, string> = {
    apikey: apiKey,
    Authorization: `Bearer ${session.access_token}`,
  };
  if (init?.body !== undefined) headers['Content-Type'] = 'application/json';
  if (init?.single) headers.Accept = 'application/vnd.pgrst.object+json';

  const res = await fetch(`${baseUrl}/rest/v1/${path}`, {
    method: init?.method ?? 'GET',
    headers,
    body: init?.body !== undefined ? JSON.stringify(init.body) : undefined,
  });

  if (res.status === 204) return undefined as T;
  const text = await res.text();
  const data = text ? JSON.parse(text) : null;
  if (!res.ok) {
    throw new Error(data?.message || data?.hint || data?.error || `Request failed (${res.status})`);
  }
  return data as T;
}

export type RoomWithMembers = Room & { room_members: Member[] };

// Fetches the latest room, its presets, and all its members in a single HTTP round trip.
export async function fetchLatestRoomWithMembers(): Promise<{ room: Room; members: Member[] } | null> {
  const rows = await rest<RoomWithMembers[]>(
    'rooms?select=*,room_members(user_id,display_name,joined_at,device_id)&order=created_at.desc&limit=1',
  );
  const first = rows?.[0];
  if (!first) return null;
  const { room_members, ...room } = first;
  const members = [...(room_members ?? [])].sort((a, b) => a.joined_at.localeCompare(b.joined_at));
  return { room, members };
}

export async function fetchRoomMembers(roomId: string): Promise<Member[]> {
  return rest<Member[]>(
    `room_members?select=user_id,display_name,joined_at,device_id&room_id=eq.${encodeURIComponent(roomId)}&order=joined_at.asc`,
  );
}

export async function fetchRoomPresets(roomId: string): Promise<string[]> {
  const row = await rest<{ presets: string[] }>(
    `rooms?select=presets&id=eq.${encodeURIComponent(roomId)}`,
    { single: true },
  );
  return row.presets;
}

export type RoomSetupData = {
  presets: string[];
  room_members: Pick<Member, 'user_id' | 'display_name' | 'device_id'>[];
};

// Single joined query for Bluetooth setup (replaces 2 sequential queries).
export async function fetchRoomSetupData(roomId: string): Promise<RoomSetupData> {
  return rest<RoomSetupData>(
    `rooms?select=presets,room_members(user_id,display_name,device_id)&id=eq.${encodeURIComponent(roomId)}`,
    { single: true },
  );
}

export async function joinRoom(name: string, pin: string, displayName: string): Promise<Room | null> {
  return rest<Room | null>('rpc/join_room', {
    method: 'POST',
    body: { p_name: name, p_pin: pin, p_display_name: displayName },
  });
}

export async function createRoom(name: string, displayName: string): Promise<Room | null> {
  return rest<Room | null>('rpc/create_room', {
    method: 'POST',
    body: { p_name: name, p_display_name: displayName },
  });
}

export async function leaveRoom(roomId: string, userId: string): Promise<void> {
  await rest<void>(
    `room_members?room_id=eq.${encodeURIComponent(roomId)}&user_id=eq.${encodeURIComponent(userId)}`,
    { method: 'DELETE' },
  );
}

export async function setDeviceId(roomId: string, deviceId: string): Promise<void> {
  await rest<void>('rpc/set_device_id', {
    method: 'POST',
    body: { p_room_id: roomId, p_device_id: deviceId },
  });
}

export async function setRoomPresets(roomId: string, presets: string[]): Promise<void> {
  await rest<void>('rpc/set_room_presets', {
    method: 'POST',
    body: { p_room_id: roomId, p_presets: presets },
  });
}

// Lightweight Supabase Realtime private broadcast channel over native WebSocket (Phoenix vsn=1.0.0).
export function subscribeRoom(
  roomId: string,
  handlers: { onMembersChanged: () => void; onPresetsChanged: () => void },
): () => void {
  let closed = false;
  let ws: WebSocket | null = null;
  let hbTimer: ReturnType<typeof setInterval> | null = null;
  let reconnectTimer: ReturnType<typeof setTimeout> | null = null;
  let ref = 0;
  let attempt = 0;
  const topic = `realtime:room:${roomId}`;

  function clearTimers() {
    if (hbTimer) {
      clearInterval(hbTimer);
      hbTimer = null;
    }
    if (reconnectTimer) {
      clearTimeout(reconnectTimer);
      reconnectTimer = null;
    }
  }

  async function connect() {
    if (closed) return;
    let token: string;
    try {
      token = (await ensureSession()).access_token;
    } catch {
      return;
    }
    if (closed) return;
    const wsUrl = `${baseUrl.replace(/^http/, 'ws')}/realtime/v1/websocket?apikey=${encodeURIComponent(apiKey)}&vsn=1.0.0`;
    const socket = new WebSocket(wsUrl);
    ws = socket;

    socket.onopen = () => {
      if (closed) {
        socket.close();
        return;
      }
      attempt = 0;
      const joinRef = String(++ref);
      socket.send(
        JSON.stringify({
          topic,
          event: 'phx_join',
          payload: {
            config: {
              broadcast: { ack: false, self: false },
              presence: { key: '', enabled: false },
              private: true,
            },
            access_token: token,
          },
          ref: joinRef,
          join_ref: joinRef,
        }),
      );
      hbTimer = setInterval(() => {
        if (socket.readyState === WebSocket.OPEN) {
          socket.send(JSON.stringify({ topic: 'phoenix', event: 'heartbeat', payload: {}, ref: String(++ref) }));
        }
      }, 25000);
    };

    socket.onmessage = (ev) => {
      if (typeof ev.data !== 'string') return;
      try {
        const msg = JSON.parse(ev.data) as { topic?: string; event?: string; payload?: { event?: string } };
        if (msg.topic !== topic || msg.event !== 'broadcast') return;
        const broadcastEvent = msg.payload?.event;
        if (broadcastEvent === 'members_changed') handlers.onMembersChanged();
        else if (broadcastEvent === 'presets_changed') handlers.onPresetsChanged();
      } catch {
        // ignore malformed frames
      }
    };

    socket.onclose = () => {
      clearTimers();
      if (!closed) {
        const delay = Math.min(1000 * Math.pow(2, attempt++), 10000);
        reconnectTimer = setTimeout(connect, delay);
      }
    };
  }

  connect();

  return () => {
    closed = true;
    clearTimers();
    if (ws) {
      if (ws.readyState === WebSocket.OPEN) {
        try {
          ws.send(JSON.stringify({ topic, event: 'phx_leave', payload: {}, ref: String(++ref) }));
        } catch {
          // ignore
        }
      }
      ws.close();
      ws = null;
    }
  };
}
