import { router } from 'expo-router';
import { useState } from 'react';
import { GestureResponderEvent, Image, StyleSheet, View } from 'react-native';
import { Button, ErrorText, Field, Hint, Screen, Title } from '../components/ui';
import { t } from '../lib/i18n';
import { NAME_LEN } from '../lib/profile';
import { errorText, useApp } from '../lib/state';
import { colors, layout, size } from '../theme';

const RADIUS = size.wheel / 2;

function hsToHex(h: number, s: number): string {
  const channel = (n: number) => {
    const k = (n + h / 60) % 6;
    return Math.round((1 - s * Math.max(0, Math.min(k, 4 - k, 1))) * 255).toString(16).padStart(2, '0');
  };
  return `#${channel(5)}${channel(3)}${channel(1)}`.toUpperCase();
}

function hexToHs(hex: string): { h: number; s: number } {
  const n = parseInt(hex.slice(1), 16);
  const [r, g, b] = [n >> 16, (n >> 8) & 255, n & 255];
  const max = Math.max(r, g, b);
  const d = max - Math.min(r, g, b);
  if (!d) return { h: 0, s: 0 };
  const h = max === r ? ((g - b) / d) % 6 : max === g ? (b - r) / d + 2 : (r - g) / d + 4;
  return { h: (h * 60 + 360) % 360, s: d / max };
}

export default function Account() {
  const { profile, board, setProfile } = useApp();
  const [name, setName] = useState(profile?.displayName ?? '');
  const [{ h, s }, setHs] = useState(() => hexToHs(profile?.color ?? colors.defaultAvatar));
  const [saving, setSaving] = useState(false);
  const [error, setError] = useState<string | null>(null);
  const color = hsToHex(h, s);
  const valid = name.trim() !== '';

  function pick(e: GestureResponderEvent) {
    const dx = e.nativeEvent.locationX - RADIUS;
    const dy = e.nativeEvent.locationY - RADIUS;
    setHs({ h: ((Math.atan2(dy, dx) * 180) / Math.PI + 360) % 360, s: Math.min(Math.hypot(dx, dy) / RADIUS, 1) });
  }

  async function submit() {
    if (!valid) return;
    setSaving(true);
    try {
      await setProfile({ displayName: name.trim(), color });
      router.back();
    } catch (e) {
      setError(errorText(e));
      setSaving(false);
    }
  }

  const angle = (h * Math.PI) / 180;
  const reach = s * (RADIUS - size.wheelDot / 2);

  return (
    <Screen>
      <Title subtitle={t.account.subtitle}>{t.account.title}</Title>
      <View
        accessible
        accessibilityRole="adjustable"
        accessibilityLabel={t.account.wheel}
        accessibilityValue={{ text: color }}
        accessibilityActions={[{ name: 'increment' }, { name: 'decrement' }]}
        onAccessibilityAction={(e) =>
          setHs({ h: (h + (e.nativeEvent.actionName === 'increment' ? 30 : 330)) % 360, s: s || 1 })
        }
        onStartShouldSetResponder={() => true}
        onResponderTerminationRequest={() => false}
        onResponderGrant={pick}
        onResponderMove={pick}
        style={styles.wheel}
      >
        <View pointerEvents="none">
          <Image source={require('../../assets/wheel.png')} style={styles.wheel} />
          <View
            style={[
              styles.dot,
              {
                backgroundColor: color,
                left: RADIUS + Math.cos(angle) * reach - size.wheelDot / 2,
                top: RADIUS + Math.sin(angle) * reach - size.wheelDot / 2,
              },
            ]}
          />
        </View>
      </View>
      <Field
        label={t.welcome.name}
        value={name}
        onChangeText={setName}
        onSubmitEditing={submit}
        maxLength={NAME_LEN}
        autoComplete="given-name"
      />
      <Button label={t.account.save} onPress={submit} disabled={!valid || saving} />
      {board ? <Hint>{t.manual.steps[3][1]}</Hint> : null}
      <ErrorText message={error} />
    </Screen>
  );
}

const styles = StyleSheet.create({
  wheel: { width: size.wheel, height: size.wheel },
  dot: {
    position: 'absolute',
    width: size.wheelDot,
    height: size.wheelDot,
    borderRadius: size.wheelDot / 2,
    borderWidth: 2 * layout.borderWidth,
    borderColor: colors.text,
  },
});
