// Finding a Vindje, connecting to it and typing its code. What happens after the code is up to the screen.
import { useCallback, useEffect, useRef, useState } from 'react';
import { BleError, Board, connectBoard, scanBoards, Session } from '../lib/ble';
import { t } from '../lib/i18n';
import { Button, ErrorText, Field, GlassCircle, Hint, IconName, MenuRow, Title } from './ui';

const SCAN_MS = 20000;

type Props = {
  icon: IconName;
  title: string;
  subtitle: string;
  skip?: string; // device ID that can't be picked
  onUnlocked: (session: Session, lost: boolean) => Promise<void>;
};

export default function BoardLink({ icon, title, subtitle, skip, onUnlocked }: Props) {
  const [phase, setPhase] = useState<'idle' | 'scanning' | 'connecting' | 'code' | 'working'>('idle');
  const [boards, setBoards] = useState<Board[]>([]);
  const [picked, setPicked] = useState(''); // device ID
  const [code, setCode] = useState('');
  const [error, setError] = useState<string | null>(null);
  const session = useRef<Session | null>(null);
  const stopScan = useRef(() => {});
  const run = useRef(0); // goes up at every stop, so an answer that comes too late is ignored

  const stop = useCallback((e?: unknown) => {
    run.current++;
    stopScan.current();
    stopScan.current = () => {};
    session.current?.disconnect();
    session.current = null;
    setCode('');
    setBoards([]);
    setPhase('idle');
    setError(e ? (e instanceof BleError ? e : new BleError('failed')).message : null);
  }, []);

  useEffect(
    () => () => {
      run.current++;
      stopScan.current();
      session.current?.disconnect();
    },
    [],
  );

  // Nothing found after a while: say what to do. Found ones stay in the list.
  useEffect(() => {
    if (phase !== 'scanning' || boards.length) return;
    const timer = setTimeout(() => stop(new BleError('nothing')), SCAN_MS);
    return () => clearTimeout(timer);
  }, [phase, boards.length, stop]);

  async function search() {
    stop();
    const mine = run.current;
    setPhase('scanning');
    try {
      const end = await scanBoards((b) => {
        if (b.deviceId !== skip) setBoards((list) => (list.some((x) => x.id === b.id) ? list : [...list, b]));
      });
      if (mine === run.current) stopScan.current = end;
      else end();
    } catch (e) {
      if (mine === run.current) stop(e);
    }
  }

  async function connect(board: Board) {
    const mine = run.current;
    stopScan.current();
    setPhase('connecting');
    try {
      const s = await connectBoard(board);
      if (mine !== run.current) return s.disconnect();
      session.current = s;
      setPicked(s.deviceId);
      s.onDisconnect(() => stop(new BleError('closed')));
      setPhase('code');
    } catch (e) {
      if (mine === run.current) stop(e);
    }
  }

  async function unlock() {
    const s = session.current;
    if (!s) return;
    const mine = run.current;
    setError(null);
    setPhase('working');
    s.onDisconnect(() => {}); // the failed step tells what went wrong
    try {
      const state = await s.unlock(code);
      await onUnlocked(s, state === 'lost');
      if (mine === run.current) stop(); // disconnecting closes setup on the Vindje
    } catch (e) {
      if (mine !== run.current) return;
      if (!(e instanceof BleError && e.kind === 'wrongCode')) return stop(e);
      s.onDisconnect(() => stop(new BleError('closed')));
      setCode('');
      setPhase('code');
      setError(e.message);
    }
  }

  if (phase === 'code' || phase === 'working') {
    const busy = phase === 'working';
    return (
      <>
        <GlassCircle icon="keypad" />
        <Title subtitle={t.connect.codeSubtitle(picked)}>{t.connect.codeTitle}</Title>
        <Field
          label={t.connect.code}
          value={code}
          onChangeText={(text) => setCode(text.replace(/\D/g, ''))}
          keyboardType="number-pad"
          maxLength={6}
          autoFocus
        />
        <Button label={busy ? t.connect.busy : t.connect.ok} onPress={unlock} disabled={code.length !== 6 || busy} />
        <Button label={t.cancel} onPress={() => stop()} disabled={busy} />
        <ErrorText message={error} />
      </>
    );
  }

  return (
    <>
      <GlassCircle icon={icon} />
      <Title subtitle={subtitle}>{title}</Title>
      {boards.length ? <Hint>{t.connect.pick}</Hint> : null}
      {phase !== 'idle' &&
        boards.map((b) => <MenuRow key={b.id} icon="bluetooth" label={`Vindje-${b.deviceId}`} onPress={() => connect(b)} />)}
      {phase === 'idle' ? (
        <Button label={t.connect.search} onPress={search} />
      ) : (
        <>
          <Hint>{phase === 'connecting' ? t.connect.connecting : t.connect.searching}</Hint>
          <Button label={t.cancel} onPress={() => stop()} />
        </>
      )}
      <ErrorText message={error} />
    </>
  );
}
