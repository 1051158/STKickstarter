import { CSSProperties, useEffect, useRef, useState } from 'react';
import { BleError, bleError, bleSupported, connectBoard, Session } from '../lib/ble';
import { fetchRoomSetupData, Room, RoomSetupData, setDeviceId as saveDeviceId } from '../lib/supabase';
import { colors, font } from '../theme';
import { Body, Button, Card, ErrorText, Field, GlassCircle, Title } from '../ui';

type Phase = 'idle' | 'connecting' | 'code' | 'unlocking' | 'done';
type Props = { room: Room | null; userId: string; displayName: string; onJoinGroup: () => void };

export default function ConnectDeviceScreen({ room, userId, displayName, onJoinGroup }: Props) {
  const [phase, setPhase] = useState<Phase>('idle');
  const [deviceId, setDeviceId] = useState<string | null>(null);
  const [code, setCode] = useState('');
  const [result, setResult] = useState<{ deviceId: string; friends: number; presets: number } | null>(null);
  const [error, setError] = useState<string | null>(null);
  const session = useRef<Session | null>(null);
  const unlocking = useRef(false);
  // Prefetched in a single joined query while the user types the 6-digit board code.
  const prefetchedSetup = useRef<Promise<RoomSetupData> | null>(null);

  useEffect(() => () => session.current?.disconnect(), []);

  if (!bleSupported()) {
    return (
      <>
        <GlassCircle icon="bluetooth" />
        <Title subtitle="This browser can't use Bluetooth. Open this page in Chrome on a computer or an Android phone.">
          Connect
        </Title>
      </>
    );
  }

  if (!room) {
    return (
      <>
        <GlassCircle icon="people" />
        <Title subtitle="Join a group first, so your board can find your friends">Connect</Title>
        <Button label="Join a group" onPress={onJoinGroup} />
      </>
    );
  }

  // Ends the Bluetooth session and goes back to the start, with the error if there is one.
  function stop(e?: unknown) {
    session.current?.disconnect();
    session.current = null;
    unlocking.current = false;
    prefetchedSetup.current = null;
    setCode('');
    setPhase('idle');
    setError(e ? (e as Error).message : null);
  }

  async function connect() {
    setError(null);
    setPhase('connecting');
    try {
      const s = await connectBoard();
      session.current = s;
      setDeviceId(s.deviceId);
      // While unlocking or writing, the failed step reports the dropped link itself.
      s.onDisconnect(() => unlocking.current || stop(bleError('closed')));
      // Start fetching members + presets immediately while the user types the 6-digit code.
      if (room) {
        prefetchedSetup.current = fetchRoomSetupData(room.id).catch(() => {
          prefetchedSetup.current = null;
          return Promise.reject(new Error('prefetch_failed'));
        });
      }
      setPhase('code');
    } catch (e) {
      stop(e);
    }
  }

  async function unlock() {
    const s = session.current;
    if (!s || !room) return;
    setError(null);
    setPhase('unlocking');
    unlocking.current = true;

    // Ensure the single joined Supabase fetch runs in parallel with BLE unlock if prefetch failed.
    const setupPromise = prefetchedSetup.current ?? fetchRoomSetupData(room.id);
    prefetchedSetup.current = null;

    try {
      await s.unlock(code);
    } catch (e) {
      if (e instanceof BleError && e.kind === 'wrongCode') {
        unlocking.current = false;
        prefetchedSetup.current = setupPromise;
        setCode('');
        setPhase('code');
        return setError(e.message);
      }
      setupPromise.catch(() => {});
      return stop(e);
    }

    try {
      let setup: RoomSetupData;
      try {
        setup = await setupPromise;
      } catch {
        setup = await fetchRoomSetupData(room.id);
      }
      const members = setup.room_members ?? [];
      const me = members.find((m) => m.user_id === userId);
      if (!me) throw new Error('You are not in this group anymore.');
      const friends = members
        .filter((m) => m.user_id !== userId && m.device_id && m.device_id !== s.deviceId)
        .slice(0, 8)
        .map((m) => ({ deviceId: m.device_id!, name: m.display_name }));

      // Run BLE characteristic writes and Supabase device_id save concurrently.
      await Promise.all([
        s.write({ id: room.group_id, key: room.group_key }, me.display_name, friends, setup.presets),
        saveDeviceId(room.id, s.deviceId),
      ]);

      // Disconnecting after the writes closes setup on the board.
      s.disconnect();
      session.current = null;
      unlocking.current = false;
      setResult({ deviceId: s.deviceId, friends: friends.length, presets: setup.presets.length });
      setPhase('done');
    } catch (e) {
      stop(e);
    }
  }

  if (phase === 'done' && result) {
    return (
      <>
        <Title subtitle="Your device is ready">Connected</Title>
        <GlassCircle icon="checkmark" />
        <div style={deviceNameStyle}>{displayName}&apos;s device</div>
        <Card label="Board">
          <Body>Buddy-{result.deviceId}</Body>
          <Body>
            {result.friends === 0
              ? 'No friends with a board yet. Connect again after they set up theirs.'
              : `${result.friends} ${result.friends === 1 ? 'friend' : 'friends'} and ${result.presets} quick ${result.presets === 1 ? 'message' : 'messages'} synced`}
          </Body>
        </Card>
        <Button label="Disconnect" onPress={() => setPhase('idle')} />
      </>
    );
  }

  if (phase === 'code' || phase === 'unlocking') {
    return (
      <>
        <GlassCircle icon="keypad" />
        <Title subtitle={`Type the 6-digit code on the screen of board ${deviceId}`}>Code</Title>
        <Field
          label="Code"
          value={code}
          onChangeText={(text) => setCode(text.replace(/\D/g, ''))}
          keyboardType="number-pad"
          inputMode="numeric"
          autoComplete="one-time-code"
          maxLength={6}
          autoFocus
        />
        <Button label={phase === 'unlocking' ? 'Setting up...' : 'Set up board'} onPress={unlock} disabled={code.length !== 6 || phase === 'unlocking'} />
        <Button label="Cancel" onPress={() => stop()} disabled={phase === 'unlocking'} />
        <ErrorText message={error} />
      </>
    );
  }

  return (
    <>
      <GlassCircle icon="wifi" />
      <Title subtitle="Turn on Bluetooth and hold the button on your board for 3 seconds">Connect</Title>
      <Button
        label={phase === 'connecting' ? 'Connecting...' : 'Scan for devices'}
        onPress={connect}
        disabled={phase === 'connecting'}
      />
      <ErrorText message={error} />
    </>
  );
}

const deviceNameStyle: CSSProperties = {
  ...font.title,
  fontSize: 28,
  lineHeight: '34px',
  color: colors.text,
  textAlign: 'center',
};
