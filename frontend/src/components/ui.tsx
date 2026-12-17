import Ionicons from '@expo/vector-icons/Ionicons';
import { ComponentProps, ReactNode, useState } from 'react';
import { Platform, Pressable, ScrollView, StyleSheet, Text, TextInput, TextInputProps, View } from 'react-native';
import { useSafeAreaInsets } from 'react-native-safe-area-context';
import { hexToRgba } from '../lib/profile';
import { colors, font, gradients, layout, radius, size, space } from '../theme';

export type IconName = ComponentProps<typeof Ionicons>['name'];

export function Screen({ children, centered }: { children: ReactNode; centered?: boolean }) {
  const insets = useSafeAreaInsets();
  // iOS adds the safe area, the header and the tab bar to a ScrollView by itself.
  const edges = Platform.OS === 'ios' ? null : { paddingTop: insets.top + space.contentTop, paddingBottom: insets.bottom + space.l };
  return (
    <ScrollView
      style={styles.page}
      contentContainerStyle={[styles.column, edges, centered && styles.centered]}
      contentInsetAdjustmentBehavior="automatic"
      automaticallyAdjustKeyboardInsets
      keyboardShouldPersistTaps="handled"
    >
      {children}
    </ScrollView>
  );
}

export function Title({ children, subtitle }: { children: ReactNode; subtitle?: string }) {
  return (
    <View style={styles.titleBox}>
      <Text accessibilityRole="header" style={styles.title}>
        {children}
      </Text>
      {subtitle ? <Text style={styles.subtitle}>{subtitle}</Text> : null}
    </View>
  );
}

export function Body({ children }: { children: ReactNode }) {
  return <Text style={styles.body}>{children}</Text>;
}

export function Hint({ children }: { children: ReactNode }) {
  return <Text style={styles.hint}>{children}</Text>;
}

type ButtonProps = { label: string; onPress: () => void; disabled?: boolean; danger?: boolean };

export function Button({ label, onPress, disabled, danger }: ButtonProps) {
  return (
    <Pressable
      accessibilityRole="button"
      onPress={onPress}
      disabled={disabled}
      style={({ pressed }) => [
        styles.glass,
        styles.button,
        danger && styles.danger,
        pressed && styles.pressed,
        disabled && styles.disabled,
      ]}
    >
      <Text style={styles.buttonText}>{label}</Text>
    </Pressable>
  );
}

export function Chip({ icon, label, onPress }: { icon: IconName; label: string; onPress: () => void }) {
  return (
    <Pressable
      accessibilityRole="button"
      onPress={onPress}
      hitSlop={space.s}
      style={({ pressed }) => [styles.glass, styles.chip, pressed && styles.pressed]}
    >
      <Ionicons name={icon} size={size.iconSmall} color={colors.text} />
      <Text style={styles.label}>{label}</Text>
    </Pressable>
  );
}

export function Field({ label, style, ...props }: TextInputProps & { label: string }) {
  const [focused, setFocused] = useState(false);
  return (
    <TextInput
      accessibilityLabel={label}
      placeholder={label}
      placeholderTextColor={colors.placeholder}
      selectionColor={colors.text}
      autoCorrect={false}
      {...props}
      style={[styles.glass, styles.input, focused && styles.inputFocused, style]}
      onFocus={() => setFocused(true)}
      onBlur={(e) => {
        setFocused(false);
        props.onBlur?.(e);
      }}
    />
  );
}

export function Card({ label, children, right }: { label: string; children: ReactNode; right?: ReactNode }) {
  return (
    <View style={[styles.glass, styles.card]}>
      <View style={styles.cardBody}>
        <Text style={[styles.label, styles.secondary]}>{label}</Text>
        {children}
      </View>
      {right}
    </View>
  );
}

export function GlassCircle({ icon }: { icon: IconName }) {
  return (
    <View style={[styles.glass, styles.circle]}>
      <Ionicons name={icon} size={size.iconLarge} color={colors.text} />
    </View>
  );
}

export function Avatar({ name, color, big }: { name: string; color: string; big?: boolean }) {
  const dim = big ? size.avatar : size.avatarSmall;
  return (
    <View
      style={[
        styles.avatar,
        { width: dim, height: dim, borderRadius: dim / 2 },
        { backgroundColor: hexToRgba(color, 0.28), borderColor: hexToRgba(color, 0.8) },
      ]}
    >
      <Text style={[big ? styles.title : styles.body]}>{name.trim().charAt(0).toUpperCase() || '?'}</Text>
    </View>
  );
}

type SegmentedProps<T extends string> = { options: { key: T; label: string }[]; value: T; onChange: (value: T) => void };

export function SegmentedControl<T extends string>({ options, value, onChange }: SegmentedProps<T>) {
  return (
    <View accessibilityRole="tablist" style={[styles.glass, styles.segmented]}>
      {options.map((o) => (
        <Pressable
          key={o.key}
          accessibilityRole="tab"
          accessibilityState={{ selected: o.key === value }}
          onPress={() => onChange(o.key)}
          style={[styles.segment, o.key === value && styles.segmentActive]}
        >
          <Text style={styles.buttonText}>{o.label}</Text>
        </Pressable>
      ))}
    </View>
  );
}

export function MenuRow({ icon, label, onPress }: { icon: IconName; label: string; onPress: () => void }) {
  return (
    <Pressable
      accessibilityRole="button"
      onPress={onPress}
      style={({ pressed }) => [styles.glass, styles.menuRow, pressed && styles.pressed]}
    >
      <Ionicons name={icon} size={size.icon} color={colors.text} />
      <Text style={[styles.body, styles.fill]}>{label}</Text>
      <Ionicons name="chevron-forward" size={size.icon} color={colors.text} />
    </Pressable>
  );
}

export function ErrorText({ message }: { message: string | null }) {
  return message ? (
    <Text accessibilityRole="alert" style={[styles.body, styles.error]}>
      {message}
    </Text>
  ) : null;
}

const styles = StyleSheet.create({
  page: { flex: 1, backgroundColor: colors.background, backgroundImage: gradients.background },
  column: {
    flexGrow: 1,
    width: '100%',
    maxWidth: size.maxWidth,
    alignSelf: 'center',
    alignItems: 'center',
    paddingHorizontal: space.m,
    paddingTop: space.contentTop,
    paddingBottom: space.l,
    gap: space.l,
  },
  centered: { justifyContent: 'center' },
  fill: { flex: 1 },
  glass: {
    backgroundColor: colors.glass,
    borderWidth: layout.borderWidth,
    borderColor: colors.glassBorder,
    borderRadius: radius.pill,
  },
  pressed: { opacity: layout.pressedOpacity },
  disabled: { opacity: layout.disabledOpacity },
  titleBox: { gap: space.s, maxWidth: size.input },
  title: { ...font.title, color: colors.text, textAlign: 'center' },
  subtitle: { ...font.subtitle, color: colors.textSecondary, textAlign: 'center' },
  body: { ...font.body, color: colors.text },
  hint: { ...font.subtitle, color: colors.textSecondary, textAlign: 'center', maxWidth: size.input },
  label: { ...font.label, color: colors.text },
  secondary: { color: colors.textSecondary },
  error: { color: colors.error, textAlign: 'center', maxWidth: size.input },
  input: {
    ...font.body,
    lineHeight: undefined, // iOS puts typed text too low with a line height
    color: colors.text,
    width: size.input,
    maxWidth: '100%',
    minHeight: size.control,
    paddingHorizontal: space.inputInset,
  },
  inputFocused: { borderColor: colors.focusBorder },
  button: {
    minWidth: size.button,
    maxWidth: '100%',
    minHeight: size.control,
    paddingHorizontal: space.inputInset,
    alignItems: 'center',
    justifyContent: 'center',
  },
  buttonText: { ...font.button, color: colors.text, textAlign: 'center' },
  danger: { backgroundColor: colors.dangerBg, borderColor: colors.dangerBorder },
  chip: {
    flexDirection: 'row',
    alignItems: 'center',
    gap: space.xs,
    paddingHorizontal: space.m,
    paddingVertical: space.s,
    backgroundColor: colors.glassActive,
  },
  card: {
    flexDirection: 'row',
    alignItems: 'center',
    gap: space.s,
    width: size.input,
    maxWidth: '100%',
    padding: space.card,
    borderRadius: radius.card,
  },
  cardBody: { flex: 1, gap: space.s },
  circle: {
    width: size.circle,
    height: size.circle,
    borderRadius: size.circle / 2,
    alignItems: 'center',
    justifyContent: 'center',
  },
  avatar: { borderWidth: layout.borderWidth, alignItems: 'center', justifyContent: 'center' },
  segmented: { flexDirection: 'row', width: size.input, maxWidth: '100%', minHeight: size.control, padding: space.xs },
  segment: { flex: 1, alignItems: 'center', justifyContent: 'center', borderRadius: radius.pill },
  segmentActive: { backgroundColor: colors.glassActive },
  menuRow: {
    width: size.input,
    maxWidth: '100%',
    minHeight: size.control,
    paddingHorizontal: space.card,
    flexDirection: 'row',
    alignItems: 'center',
    gap: space.m,
  },
});
