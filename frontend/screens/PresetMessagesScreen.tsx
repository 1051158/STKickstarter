import { CSSProperties, useCallback, useEffect, useRef, useState } from 'react';
import { boardText, MAX_PRESETS, PRESET_LEN } from '../lib/ble';
import { loadLocalPresets, saveLocalPresets } from '../lib/profile';
import { fetchRoomPresets, Room, setRoomPresets, subscribeRoom } from '../lib/supabase';
import { colors, font, layout, radius, size, space } from '../theme';
import { ErrorText, Icon, Title } from '../ui';

type Props = {
  room: Room | null;
  onPresetsUpdated?: (presets: string[]) => void;
};

function padSlots(list: string[]): string[] {
  const out = list.slice(0, MAX_PRESETS);
  while (out.length < MAX_PRESETS) out.push('');
  return out;
}

export default function PresetMessagesScreen({ room, onPresetsUpdated }: Props) {
  const [slots, setSlots] = useState<string[]>(() =>
    padSlots(room?.presets?.length ? room.presets : loadLocalPresets()),
  );
  const [focusedIndex, setFocusedIndex] = useState<number | null>(null);
  const [saving, setSaving] = useState(false);
  const [error, setError] = useState<string | null>(null);
  const lastSavedRef = useRef<string[]>(
    room?.presets?.length ? room.presets : loadLocalPresets(),
  );

  const roomId = room?.id ?? null;
  const hasInitialPresets = Boolean(room?.presets?.length);

  useEffect(() => {
    if (!roomId) return;

    let active = true;
    async function load() {
      if (!roomId) return;
      try {
        const data = await fetchRoomPresets(roomId);
        if (active) {
          lastSavedRef.current = data;
          setSlots(padSlots(data));
          onPresetsUpdated?.(data);
        }
      } catch (e) {
        if (active) setError((e as Error).message);
      }
    }

    if (!hasInitialPresets) {
      load();
    }

    const unsubscribe = subscribeRoom(roomId, {
      onMembersChanged: () => {},
      onPresetsChanged: load,
    });

    return () => {
      active = false;
      unsubscribe();
    };
  }, [roomId, hasInitialPresets, onPresetsUpdated]);

  const persist = useCallback(
    async (candidateSlots: string[]) => {
      const cleaned = candidateSlots
        .map((line) => boardText(line, PRESET_LEN))
        .filter(Boolean)
        .slice(0, MAX_PRESETS);

      if (cleaned.length === 0) {
        setError('Keep at least 1 preset message.');
        setSlots(padSlots(lastSavedRef.current));
        return;
      }

      const prev = lastSavedRef.current;
      const unchanged =
        cleaned.length === prev.length && cleaned.every((item, i) => item === prev[i]);

      setSlots(padSlots(cleaned));
      if (unchanged) {
        setError(null);
        return;
      }

      setSaving(true);
      setError(null);
      try {
        if (room) {
          await setRoomPresets(room.id, cleaned);
        }
        saveLocalPresets(cleaned);
        lastSavedRef.current = cleaned;
        onPresetsUpdated?.(cleaned);
      } catch (e) {
        setError((e as Error).message);
        setSlots(padSlots(prev));
      } finally {
        setSaving(false);
      }
    },
    [room, onPresetsUpdated],
  );

  function handleChange(index: number, value: string) {
    setError(null);
    setSlots((prev) => {
      const next = [...prev];
      next[index] = value;
      return next;
    });
  }

  function handleDelete(index: number) {
    const next = slots.filter((_, i) => i !== index);
    persist(next);
  }

  return (
    <>
      <Title subtitle="Add or delete preset messages">Messages</Title>

      <div style={listStyle}>
        {slots.map((text, index) => {
          const filled = text.trim().length > 0;
          const focused = focusedIndex === index;
          const pillStyle: CSSProperties = {
            ...pillBaseStyle,
            backgroundColor: filled || focused ? colors.glass : colors.glassMuted,
            borderColor: focused ? colors.focusBorder : colors.glassBorder,
          };

          return (
            <div key={index} style={pillStyle}>
              <input
                type="text"
                className="stk-input-muted"
                aria-label={`Preset message ${index + 1}`}
                placeholder="Tap to add message"
                value={text}
                maxLength={PRESET_LEN}
                disabled={saving}
                style={inputStyle}
                onChange={(e) => handleChange(index, e.target.value)}
                onFocus={() => setFocusedIndex(index)}
                onBlur={() => {
                  setFocusedIndex(null);
                  persist(slots);
                }}
                onKeyDown={(e) => {
                  if (e.key === 'Enter') {
                    e.currentTarget.blur();
                  }
                }}
              />
              {filled ? (
                <button
                  type="button"
                  className="stk-btn"
                  aria-label={`Delete preset message ${index + 1}`}
                  disabled={saving}
                  onMouseDown={(e) => e.preventDefault()}
                  onClick={() => handleDelete(index)}
                  style={deleteBtnStyle}
                >
                  <Icon name="close" size={14} color={colors.danger} />
                </button>
              ) : null}
            </div>
          );
        })}
      </div>

      {!room ? (
        <div style={hintStyle}>Join or create a group to sync these messages to your board.</div>
      ) : null}
      <ErrorText message={error} />
    </>
  );
}

const listStyle: CSSProperties = {
  width: '100%',
  display: 'flex',
  flexDirection: 'column',
  alignItems: 'center',
  gap: 12,
};

const pillBaseStyle: CSSProperties = {
  width: size.input,
  maxWidth: '100%',
  height: size.presetRow,
  borderRadius: radius.pill,
  border: `${layout.borderWidth}px solid ${colors.glassBorder}`,
  paddingLeft: 22,
  paddingRight: 12,
  display: 'flex',
  flexDirection: 'row',
  alignItems: 'center',
  gap: space.s,
  boxSizing: 'border-box',
};

const inputStyle: CSSProperties = {
  ...font.body,
  color: colors.text,
  flex: 1,
  minWidth: 0,
  height: '100%',
  background: 'transparent',
  border: 'none',
  outline: 'none',
  padding: 0,
};

const deleteBtnStyle: CSSProperties = {
  width: 28,
  height: 28,
  borderRadius: 14,
  backgroundColor: colors.dangerBg,
  border: `${layout.borderWidth}px solid ${colors.dangerBorder}`,
  display: 'flex',
  alignItems: 'center',
  justifyContent: 'center',
  flexShrink: 0,
  boxSizing: 'border-box',
};

const hintStyle: CSSProperties = {
  ...font.label,
  color: colors.textSecondary,
  textAlign: 'center',
  maxWidth: size.input,
};
