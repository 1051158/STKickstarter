import { useState } from 'react';
import { Keyboard } from 'react-native';
import { t } from '../lib/i18n';
import { errorText, useApp } from '../lib/state';
import { createRoom, joinRoom } from '../lib/supabase';
import { Button, ErrorText, Field, SegmentedControl, Title } from './ui';

export default function JoinGroup() {
  const { profile, refresh } = useApp();
  const [mode, setMode] = useState<'join' | 'create'>('join');
  const [name, setName] = useState('');
  const [pin, setPin] = useState('');
  const [loading, setLoading] = useState(false);
  const [error, setError] = useState<string | null>(null);

  const join = mode === 'join';
  const valid = name.trim() !== '' && (!join || pin.length === 6);

  async function submit() {
    if (!profile) return;
    Keyboard.dismiss(); // or it covers the answer
    setLoading(true);
    setError(null);
    try {
      const room = join ? await joinRoom(name.trim(), pin, profile) : await createRoom(name.trim(), profile);
      if (room?.id) await refresh();
      else setError(t.group.notFound);
    } catch (e) {
      setError(errorText(e));
    }
    setLoading(false);
  }

  return (
    <>
      <Title subtitle={t.group.subtitle}>{t.group.title}</Title>
      <SegmentedControl
        options={[
          { key: 'join', label: t.group.join },
          { key: 'create', label: t.group.create },
        ]}
        value={mode}
        onChange={(m) => {
          setMode(m);
          setError(null);
        }}
      />
      <Field label={t.group.name} value={name} onChangeText={setName} maxLength={40} />
      {join && (
        <Field
          label={t.group.pin}
          value={pin}
          onChangeText={(text) => setPin(text.replace(/\D/g, ''))}
          keyboardType="number-pad"
          maxLength={6}
        />
      )}
      <Button label={join ? t.group.join : t.group.create} onPress={submit} disabled={!valid || loading} />
      <ErrorText message={error} />
    </>
  );
}
