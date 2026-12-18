import Ionicons from '@expo/vector-icons/Ionicons';
import { useState } from 'react';
import { Pressable, StyleSheet, View } from 'react-native';
import { ErrorText, Field, Screen, Title } from '../components/ui';
import { boardText, MAX_PRESETS, PRESET_LEN } from '../lib/ble';
import { t } from '../lib/i18n';
import { loadLocalPresets, saveLocalPresets } from '../lib/profile';
import { errorText, useApp } from '../lib/state';
import { setRoomPresets } from '../lib/supabase';
import { colors, layout, size, space } from '../theme';

const slots = (list: string[]) => Array.from({ length: MAX_PRESETS }, (_, i) => list[i] ?? '');

export default function Presets() {
  const { room, refresh } = useApp();
  const [local, setLocal] = useState(loadLocalPresets);
  const [draft, setDraft] = useState<string[] | null>(null); // while typing or saving
  const [error, setError] = useState<string | null>(null);
  const saved = room?.presets ?? local;
  const shown = draft ?? slots(saved);

  async function persist(next: string[]) {
    const cleaned = next.map((line) => boardText(line, PRESET_LEN)).filter(Boolean);
    setError(null);
    if (!cleaned.length) setError(t.presets.keepOne);
    else if (cleaned.join('\n') !== saved.join('\n')) {
      setDraft(slots(cleaned));
      try {
        if (room) {
          await setRoomPresets(room.id, cleaned);
          await refresh();
        }
        saveLocalPresets(cleaned);
        setLocal(cleaned);
      } catch (e) {
        setError(errorText(e));
      }
    }
    setDraft(null);
  }

  return (
    <Screen>
      <Title subtitle={t.presets.subtitle}>{t.presets.title}</Title>
      <ErrorText message={error} />
      <View style={styles.list}>
        {shown.map((text, i) => (
          <View key={i}>
            <Field
              label={t.presets.slot(i + 1)}
              placeholder={t.presets.empty}
              value={text}
              maxLength={PRESET_LEN}
              style={[styles.slot, !text && styles.empty]}
              onChangeText={(value) => setDraft(shown.map((old, k) => (k === i ? value : old)))}
              onBlur={() => draft && persist(draft)}
            />
            {text ? (
              <Pressable
                accessibilityRole="button"
                accessibilityLabel={t.presets.remove(i + 1)}
                onPress={() => persist(shown.filter((_, k) => k !== i))}
                style={styles.remove}
              >
                <Ionicons name="close" size={size.icon} color={colors.danger} />
              </Pressable>
            ) : null}
          </View>
        ))}
      </View>
    </Screen>
  );
}

const styles = StyleSheet.create({
  list: { alignSelf: 'stretch', alignItems: 'center', gap: space.s + layout.borderWidth },
  slot: { minHeight: size.presetRow, paddingRight: size.touch + space.s },
  empty: { backgroundColor: colors.glassMuted },
  remove: {
    position: 'absolute',
    right: space.xs,
    top: (size.presetRow - size.touch) / 2,
    width: size.touch,
    height: size.touch,
    alignItems: 'center',
    justifyContent: 'center',
  },
});
