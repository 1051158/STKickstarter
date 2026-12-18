import { router } from 'expo-router';
import { useState } from 'react';
import BoardLink from '../components/BoardLink';
import { Button, GlassCircle, Hint, Screen, Title } from '../components/ui';
import type { Session } from '../lib/ble';
import { reportLost } from '../lib/board';
import { t } from '../lib/i18n';
import { useApp } from '../lib/state';

export default function Lost() {
  const { board, setBoard } = useApp();
  const [relay, setRelay] = useState(false);
  const [sentTo, setSentTo] = useState<string | null>(null);

  if (!board || !board.canBeLost) {
    return (
      <Screen key="none">
        <GlassCircle icon="locate" />
        <Title subtitle={board ? t.lost.tooOld : t.lost.noBoard}>{t.lost.title}</Title>
      </Screen>
    );
  }

  if (relay) {
    const pass = async (session: Session) => {
      await reportLost(session, board.deviceId);
      setSentTo(session.deviceId);
      setRelay(false);
    };
    return (
      <Screen key="relay">
        <BoardLink icon="people" title={t.lost.relayTitle} subtitle={t.lost.relay} skip={board.deviceId} onUnlocked={pass} />
      </Screen>
    );
  }

  if (board.lost) {
    return (
      <Screen key="lost">
        <GlassCircle icon={sentTo ? 'checkmark' : 'locate'} />
        <Title subtitle={sentTo ? t.lost.sent(sentTo) : t.lost.active}>{sentTo ? t.lost.sentTitle : t.lost.title}</Title>
        <Button label={t.lost.found} onPress={() => router.dismissTo({ pathname: '/connect', params: { found: '1' } })} />
        <Button label={t.lost.again} onPress={() => setRelay(true)} />
      </Screen>
    );
  }

  return (
    <Screen key="start">
      <GlassCircle icon="locate" />
      <Title subtitle={t.lost.intro}>{t.lost.title}</Title>
      <Hint>{t.lost.how}</Hint>
      <Button
        danger
        label={t.lost.start}
        onPress={() => {
          setBoard({ ...board, lost: true });
          setRelay(true);
        }}
      />
    </Screen>
  );
}
