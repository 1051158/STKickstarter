import * as Clipboard from 'expo-clipboard';
import { useEffect, useState } from 'react';
import { StyleSheet, Text } from 'react-native';
import { boardText, MAX_PRESETS, PRESET_LEN } from '../lib/ble';
import { Room, supabase } from '../lib/supabase';
import { colors, font } from '../theme';
import { Body, Button, Card, Chip, ErrorText, Field, Title } from '../ui';

type Member = { user_id: string; display_name: string; joined_at: string };
type Props = { room: Room; userId: string; onLeft: () => void };

export default function RoomScreen({ room, userId, onLeft }: Props) {
  const [members, setMembers] = useState<Member[]>([]);
  const [leaving, setLeaving] = useState(false);
  const [copied, setCopied] = useState(false);
  const [error, setError] = useState<string | null>(null);
  const [presets, setPresets] = useState<string[]>([]);
  const [draft, setDraft] = useState<string | null>(null); // the presets being edited, one per line
  const [saving, setSaving] = useState(false);
  const [presetError, setPresetError] = useState<string | null>(null);

  useEffect(() => {
    async function load() {
      const { data, error } = await supabase
        .from('room_members')
        .select('user_id, display_name, joined_at')
        .eq('room_id', room.id)
        .order('joined_at');
      if (error) setError(error.message);
      else setMembers(data);
    }
    async function loadPresets() {
      const { data, error } = await supabase.from('rooms').select('presets').eq('id', room.id).single();
      if (error) setError(error.message);
      else setPresets(data.presets);
    }
    load();
    loadPresets();
    const channel = supabase
      .channel(`room:${room.id}`, { config: { private: true } })
      .on('broadcast', { event: 'members_changed' }, load)
      .on('broadcast', { event: 'presets_changed' }, loadPresets)
      .subscribe();
    return () => {
      supabase.removeChannel(channel);
    };
  }, [room.id]);

  async function copy() {
    setCopied(await Clipboard.setStringAsync(room.pin));
  }

  function editPresets() {
    setPresetError(null);
    setDraft(presets.join('\n'));
  }

  async function savePresets() {
    const lines = (draft ?? '').split('\n').map((l) => boardText(l)).filter(Boolean);
    if (lines.length === 0 || lines.length > MAX_PRESETS) {
      return setPresetError(`Write 1 to ${MAX_PRESETS} messages, one per line.`);
    }
    if (lines.some((l) => l.length > PRESET_LEN)) {
      return setPresetError(`Keep each message to ${PRESET_LEN} characters.`);
    }
    setSaving(true);
    setPresetError(null);
    const { error } = await supabase.rpc('set_room_presets', { p_room_id: room.id, p_presets: lines });
    setSaving(false);
    if (error) return setPresetError(error.message);
    setPresets(lines);
    setDraft(null);
  }

  async function leave() {
    setLeaving(true);
    setError(null);
    const { error } = await supabase
      .from('room_members')
      .delete()
      .eq('room_id', room.id)
      .eq('user_id', userId);
    setLeaving(false);
    if (error) return setError(error.message);
    onLeft();
  }

  return (
    <>
      <Title subtitle="Share this name and PIN with your group">{room.name}</Title>
      <Card label="PIN" right={<Chip icon="copy-outline" label={copied ? 'Copied' : 'Copy'} onPress={copy} />}>
        <Text style={styles.pin} selectable>
          {room.pin}
        </Text>
      </Card>
      <Card label="Members">
        {members.map((m) => (
          <Body key={m.user_id}>
            {m.display_name}
            {m.user_id === userId ? ' (you)' : ''}
          </Body>
        ))}
      </Card>
      {draft === null ? (
        <Card label="Quick messages" right={<Chip icon="create-outline" label="Edit" onPress={editPresets} />}>
          {presets.map((p, i) => (
            <Body key={i}>{p}</Body>
          ))}
        </Card>
      ) : (
        <>
          <Card label="Quick messages">
            <Body>One per line, up to 8, 26 characters each. They go to your board when you connect it.</Body>
          </Card>
          <Field
            label="Quick messages"
            value={draft}
            onChangeText={(text) => {
              setDraft(text);
              setPresetError(null);
            }}
            multiline
            numberOfLines={MAX_PRESETS}
            autoFocus
          />
          <Button label={saving ? 'Saving...' : 'Save'} onPress={savePresets} disabled={saving} />
          <Button label="Cancel" onPress={() => setDraft(null)} disabled={saving} />
          <ErrorText message={presetError} />
        </>
      )}
      <Button label="Leave group" onPress={leave} disabled={leaving} />
      <ErrorText message={error} />
    </>
  );
}

const styles = StyleSheet.create({
  pin: { ...font.pin, fontVariant: ['tabular-nums'], color: colors.text },
});
