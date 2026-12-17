// Opened by an invite link: vindje://join?name=...&pin=...
import { router, useLocalSearchParams } from 'expo-router';
import { useState } from 'react';
import AskName from '../components/AskName';
import { Button, ErrorText, GlassCircle, Screen, Title } from '../components/ui';
import { t } from '../lib/i18n';
import { errorText, useApp } from '../lib/state';
import { joinRoom } from '../lib/supabase';

export default function Join() {
  const { name, pin } = useLocalSearchParams<{ name?: string; pin?: string }>();
  const { profile, room, refresh } = useApp();
  const [loading, setLoading] = useState(false);
  const [error, setError] = useState<string | null>(null);

  if (!profile) return <AskName />;

  const toGroup = () => router.dismissTo('/group');
  if (!name || !/^\d{6}$/.test(pin ?? '')) {
    return (
      <Screen centered>
        <Title subtitle={t.invite.bad}>{t.group.title}</Title>
        <Button label={t.connect.toGroup} onPress={toGroup} />
      </Screen>
    );
  }

  const member = room?.name === name && room.pin === pin;
  async function join() {
    if (member) return toGroup();
    setLoading(true);
    setError(null);
    try {
      const joined = await joinRoom(name!, pin!, profile!);
      if (joined?.id) {
        await refresh();
        return toGroup();
      }
      setError(t.group.notFound);
    } catch (e) {
      setError(errorText(e));
    }
    setLoading(false);
  }

  return (
    <Screen centered>
      <GlassCircle icon="people" />
      <Title subtitle={room && !member ? t.invite.switch(room.name) : t.invite.subtitle}>{t.invite.title(name)}</Title>
      <Button label={t.invite.join} onPress={join} disabled={loading} />
      <Button label={t.cancel} onPress={() => router.dismissTo('/')} disabled={loading} />
      <ErrorText message={error} />
    </Screen>
  );
}
