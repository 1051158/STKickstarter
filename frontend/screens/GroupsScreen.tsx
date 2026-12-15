import { useState } from 'react';
import { createRoom, joinRoom, Room } from '../lib/supabase';
import { Button, ErrorText, Field, SegmentedControl, Title } from '../ui';

const modes = ['Join', 'Create'] as const;
type Props = { displayName: string; onOpened: (room: Room, created: boolean) => void };

export default function GroupsScreen({ displayName, onOpened }: Props) {
  const [mode, setMode] = useState<(typeof modes)[number]>('Join');
  const [name, setName] = useState('');
  const [pin, setPin] = useState('');
  const [loading, setLoading] = useState(false);
  const [error, setError] = useState<string | null>(null);

  const join = mode === 'Join';
  const valid = name.trim() !== '' && (!join || /^\d{6}$/.test(pin));

  async function submit() {
    setLoading(true);
    setError(null);
    try {
      const room = join
        ? await joinRoom(name.trim(), pin, displayName)
        : await createRoom(name.trim(), displayName);
      setLoading(false);
      if (!room?.id) return setError('Group not found. Check the name and PIN.');
      onOpened(room, !join);
    } catch (e) {
      setLoading(false);
      setError((e as Error).message);
    }
  }

  return (
    <>
      <Title subtitle="Join your friends or start a new group">Groups</Title>
      <SegmentedControl
        options={modes}
        value={mode}
        onChange={(m) => {
          setMode(m);
          setError(null);
        }}
      />
      <Field label="Group name" value={name} onChangeText={setName} maxLength={40} />
      {join && (
        <Field
          label="PIN"
          value={pin}
          onChangeText={(text) => setPin(text.replace(/\D/g, ''))}
          keyboardType="number-pad"
          inputMode="numeric"
          maxLength={6}
        />
      )}
      <Button label={join ? 'Join group' : 'Create group'} onPress={submit} disabled={!valid || loading} />
      <ErrorText message={error} />
    </>
  );
}
