import { router, useLocalSearchParams } from 'expo-router';
import { useState } from 'react';
import BoardLink from '../../components/BoardLink';
import { Body, Button, Card, GlassCircle, Screen, Title } from '../../components/ui';
import type { Session } from '../../lib/ble';
import { setUpBoard } from '../../lib/board';
import { t } from '../../lib/i18n';
import { useApp } from '../../lib/state';

// Without a good connection we use what the phone remembers: setup on the Vindje stays open for only 2 minutes.
const REFRESH_MS = 5000;
const giveUp = () => new Promise<null>((resolve) => setTimeout(resolve, REFRESH_MS, null));

export default function Connect() {
  const { found } = useLocalSearchParams<{ found?: string }>(); // from the lost screen
  const { room, members, userId, profile, board, boardStale, refresh, setBoard } = useApp();
  const [done, setDone] = useState(false);
  const [again, setAgain] = useState(false);

  async function setUp(session: Session, lost: boolean) {
    const group = (await Promise.race([refresh().catch(() => null), giveUp()])) ?? (room && { room, members });
    if (!group || !userId || !profile) throw new Error();
    setBoard(await setUpBoard(session, lost, group.room, group.members, userId, profile));
    setAgain(false);
    setDone(true);
  }

  if (!room) {
    return (
      <Screen key="none">
        <GlassCircle icon="people" />
        <Title subtitle={t.connect.noGroup}>{t.connect.title}</Title>
        <Button label={t.connect.toGroup} onPress={() => router.navigate('/group')} />
      </Screen>
    );
  }

  if (board && !again && !(found && board.lost)) {
    const fresh = done && !boardStale && !board.lost; // just connected, and nothing changed since
    const friends = members.filter((m) => m.user_id !== userId && m.device_id).length;
    const status = board.lost
      ? t.lost.active
      : boardStale
        ? board.roomId === room.id
          ? t.connect.stale
          : t.connect.otherGroup
        : t.connect.upToDate;
    return (
      <Screen key="mine">
        <GlassCircle icon={boardStale || board.lost ? 'radio' : 'checkmark'} />
        <Title subtitle={fresh ? t.connect.doneSubtitle(board.deviceId) : undefined}>
          {fresh ? t.connect.done : t.connect.yours}
        </Title>
        <Card label={`Vindje-${board.deviceId}`}>
          <Body>{fresh ? t.connect.friends(friends) : status}</Body>
        </Card>
        <Button
          label={t.connect.again}
          onPress={() => {
            setDone(false);
            setAgain(true);
          }}
        />
      </Screen>
    );
  }

  return (
    <Screen key="link">
      <BoardLink
        icon="radio"
        title={t.connect.title}
        subtitle={board?.lost ? `${t.lost.foundHint} ${t.lost.foundQuestion}` : t.connect.subtitle}
        onUnlocked={setUp}
      />
      {board && again ? <Button label={t.back} onPress={() => setAgain(false)} /> : null}
    </Screen>
  );
}
