import * as Clipboard from 'expo-clipboard';
import { useState } from 'react';
import { Alert, StyleSheet, Text, View } from 'react-native';
import JoinGroup from '../../components/JoinGroup';
import { Avatar, Body, Button, Card, Chip, ErrorText, Hint, Screen, Title } from '../../components/ui';
import { t } from '../../lib/i18n';
import { shareInvite } from '../../lib/invite';
import { errorText, useApp } from '../../lib/state';
import { colors, font, space } from '../../theme';

const MAX_MEMBERS = 10;

export default function Group() {
  const { room, members, userId, board, boardStale, leave } = useApp();
  const [copied, setCopied] = useState(false);
  const [error, setError] = useState<string | null>(null);

  if (!room) {
    return (
      <Screen key="join">
        <JoinGroup />
        {board ? <Hint>{t.connect.noGroupLeft}</Hint> : null}
      </Screen>
    );
  }

  const confirmLeave = () =>
    Alert.alert(t.group.leaveTitle(room.name), t.group.leaveText, [
      { text: t.cancel, style: 'cancel' },
      {
        text: t.group.leave,
        style: 'destructive',
        onPress: () => leave().then(() => setError(null), (e) => setError(errorText(e))),
      },
    ]);

  return (
    <Screen key="room">
      <Title>{room.name}</Title>
      {members.length < MAX_MEMBERS ? (
        <Button label={t.group.invite} onPress={() => shareInvite(room)} />
      ) : (
        <Hint>{t.group.full}</Hint>
      )}
      {boardStale ? <Hint>{board?.roomId === room.id ? t.connect.stale : t.connect.otherGroup}</Hint> : null}
      <Card label={t.group.members(members.length)}>
        {members.map((m) => {
          const status = m.lost_at ? t.group.lost : m.device_id ? null : t.group.noBoard;
          return (
            <View key={m.user_id} style={styles.member}>
              <Avatar name={m.display_name} color={m.color ?? colors.defaultAvatar} />
              <View style={styles.memberText}>
                <Body>{m.user_id === userId ? `${m.display_name} (${t.group.you})` : m.display_name}</Body>
                {status ? <Text style={[styles.status, m.lost_at && styles.lost]}>{status}</Text> : null}
              </View>
            </View>
          );
        })}
      </Card>
      <Card
        label={t.group.pinLabel}
        right={
          <Chip
            icon="copy-outline"
            label={copied ? t.group.copied : t.group.copy}
            onPress={() => Clipboard.setStringAsync(room.pin).then(() => setCopied(true))}
          />
        }
      >
        <Text selectable style={styles.pin}>
          {room.pin}
        </Text>
      </Card>
      <Button danger label={t.group.leave} onPress={confirmLeave} />
      <ErrorText message={error} />
    </Screen>
  );
}

const styles = StyleSheet.create({
  member: { flexDirection: 'row', alignItems: 'center', gap: space.m },
  memberText: { flex: 1 },
  status: { ...font.label, color: colors.textSecondary },
  lost: { color: colors.error },
  pin: { ...font.pin, color: colors.text },
});
