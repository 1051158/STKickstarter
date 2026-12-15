import { CSSProperties, useCallback, useEffect, useState } from 'react';
import {
  fetchRoomMembers,
  fetchRoomPresets,
  leaveRoom,
  Member,
  Room,
  subscribeRoom,
} from '../lib/supabase';
import { colors, font } from '../theme';
import { Body, Button, Card, Chip, ErrorText, Title } from '../ui';

type Props = {
  room: Room;
  userId: string;
  initialMembers?: Member[] | null;
  onPresetsChanged?: (presets: string[]) => void;
  onLeft: () => void;
};

async function copyText(text: string): Promise<boolean> {
  if (typeof navigator !== 'undefined' && navigator.clipboard?.writeText) {
    try {
      await navigator.clipboard.writeText(text);
      return true;
    } catch {
      // fall through to legacy copy
    }
  }
  if (typeof document !== 'undefined') {
    const el = document.createElement('textarea');
    el.value = text;
    el.style.position = 'fixed';
    el.style.opacity = '0';
    document.body.appendChild(el);
    el.select();
    const ok = document.execCommand('copy');
    document.body.removeChild(el);
    return ok;
  }
  return false;
}

export default function RoomScreen({ room, userId, initialMembers, onPresetsChanged, onLeft }: Props) {
  const [members, setMembers] = useState<Pick<Member, 'user_id' | 'display_name' | 'joined_at'>[]>(
    () => initialMembers ?? [],
  );
  const [leaving, setLeaving] = useState(false);
  const [copied, setCopied] = useState(false);
  const [error, setError] = useState<string | null>(null);

  useEffect(() => {
    let active = true;
    async function loadMembers() {
      try {
        const data = await fetchRoomMembers(room.id);
        if (active) setMembers(data);
      } catch (e) {
        if (active) setError((e as Error).message);
      }
    }
    async function loadPresets() {
      try {
        const data = await fetchRoomPresets(room.id);
        if (active) onPresetsChanged?.(data);
      } catch {
        // presets will reload when opening Preset messages
      }
    }

    if (!initialMembers) loadMembers();

    const unsubscribe = subscribeRoom(room.id, {
      onMembersChanged: loadMembers,
      onPresetsChanged: loadPresets,
    });
    return () => {
      active = false;
      unsubscribe();
    };
  }, [room.id, initialMembers, onPresetsChanged]);

  const copy = useCallback(async () => {
    setCopied(await copyText(room.pin));
  }, [room.pin]);

  async function leave() {
    setLeaving(true);
    setError(null);
    try {
      await leaveRoom(room.id, userId);
      onLeft();
    } catch (e) {
      setLeaving(false);
      setError((e as Error).message);
    }
  }

  return (
    <>
      <Title subtitle="Share this name and PIN with your group">{room.name}</Title>
      <Card label="PIN" right={<Chip icon="copy-outline" label={copied ? 'Copied' : 'Copy'} onPress={copy} />}>
        <div style={pinStyle}>{room.pin}</div>
      </Card>
      <Card label="Members">
        {members.map((m) => (
          <Body key={m.user_id}>
            {m.display_name}
            {m.user_id === userId ? ' (you)' : ''}
          </Body>
        ))}
      </Card>
      <Button label="Leave group" onPress={leave} disabled={leaving} />
      <ErrorText message={error} />
    </>
  );
}

const pinStyle: CSSProperties = {
  ...font.pin,
  fontVariantNumeric: 'tabular-nums',
  color: colors.text,
  userSelect: 'text',
};
