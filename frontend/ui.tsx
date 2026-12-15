import { createElement, CSSProperties, memo, ReactNode, useState } from 'react';
import { colors, font, gradients, layout, radius, size, space } from './theme';

// Inject minimal base styles once (removes default body margin, styles placeholders & focus ring).
if (typeof document !== 'undefined' && !document.getElementById('stk-base-css')) {
  const style = document.createElement('style');
  style.id = 'stk-base-css';
  style.textContent =
    'html,body,#root{margin:0;padding:0;height:100%;background:#070939}' +
    '.stk-input::placeholder{color:#FFFFFF;opacity:1}' +
    '.stk-input-muted::placeholder{color:rgba(255,255,255,0.45);opacity:1}' +
    '.stk-btn{appearance:none;background:none;padding:0;margin:0;cursor:pointer}' +
    '.stk-btn:disabled{cursor:default}';
  document.head.appendChild(style);
}

export type IconName =
  | 'home'
  | 'wifi'
  | 'bluetooth'
  | 'people'
  | 'checkmark'
  | 'keypad'
  | 'copy-outline'
  | 'create-outline'
  | 'chatbubble'
  | 'book'
  | 'chevron-forward'
  | 'chevron-back'
  | 'close'
  | 'pencil';

// Inline SVG paths for the icons used in the app — eliminates the 390 KB Ionicons.ttf font
// and 30 KB glyph map JSON while keeping crisp vector rendering at any scale.
const ICON_PATHS: Record<IconName, { fill?: boolean; paths: string[]; circles?: [number, number, number][] }> = {
  home: {
    fill: true,
    paths: ['M12 3.2 2.5 11h2.7v9.5h5.2v-6h3.2v6h5.2V11h2.7L12 3.2z'],
  },
  wifi: {
    paths: [
      'M2.4 8.8a13.6 13.6 0 0 1 19.2 0',
      'M5.8 12.4a8.8 8.8 0 0 1 12.4 0',
      'M9.2 15.9a4 4 0 0 1 5.6 0',
    ],
    circles: [[12, 19.2, 1.3]],
  },
  bluetooth: {
    paths: ['M6.5 6.5 17.5 17.5 12 22V2l5.5 4.5-11 11'],
  },
  people: {
    paths: [
      'M16 19.5v-1.2a3.5 3.5 0 0 0-3.5-3.5h-5A3.5 3.5 0 0 0 4 18.3v1.2',
      'M10 11a3.25 3.25 0 1 0 0-6.5 3.25 3.25 0 0 0 0 6.5z',
      'M20.5 19.5v-1.1a3.2 3.2 0 0 0-2.4-3.1',
      'M15.8 4.8a3.1 3.1 0 0 1 0 6',
    ],
  },
  checkmark: {
    paths: ['M4.5 12.8 9.5 17.8 19.5 6.8'],
  },
  keypad: {
    fill: true,
    paths: [],
    circles: [
      [6, 5, 1.7], [12, 5, 1.7], [18, 5, 1.7],
      [6, 10.5, 1.7], [12, 10.5, 1.7], [18, 10.5, 1.7],
      [6, 16, 1.7], [12, 16, 1.7], [18, 16, 1.7],
      [12, 21, 1.7],
    ],
  },
  'copy-outline': {
    paths: [
      'M9 9h10a2 2 0 0 1 2 2v10a2 2 0 0 1-2 2H9a2 2 0 0 1-2-2V11a2 2 0 0 1 2-2z',
      'M5 15H4a2 2 0 0 1-2-2V4a2 2 0 0 1 2-2h9a2 2 0 0 1 2 2v1',
    ],
  },
  'create-outline': {
    paths: [
      'M11 4H5a2 2 0 0 0-2 2v13a2 2 0 0 0 2 2h13a2 2 0 0 0 2-2v-6',
      'M18.5 2.5a2.1 2.1 0 0 1 3 3L12 15l-4 1 1-4 9.5-9.5z',
    ],
  },
  chatbubble: {
    paths: [
      'M4 6.5A2.5 2.5 0 0 1 6.5 4h11A2.5 2.5 0 0 1 20 6.5v8A2.5 2.5 0 0 1 17.5 17H9l-4.5 3.5V17H6.5A2.5 2.5 0 0 1 4 14.5z',
      'M8 9.2h8',
      'M8 12.6h5.5',
    ],
  },
  book: {
    paths: [
      'M2.5 5.5c2.8 0 6.2.7 9.5 2.3 3.3-1.6 6.7-2.3 9.5-2.3v12.8c-2.8 0-6.2.7-9.5 2.2-3.3-1.5-6.7-2.2-9.5-2.2z',
      'M12 7.8v12.7',
    ],
  },
  'chevron-forward': {
    paths: ['M9.5 6 15.5 12 9.5 18'],
  },
  'chevron-back': {
    paths: ['M14.5 6 8.5 12 14.5 18'],
  },
  close: {
    paths: ['M7 7 17 17', 'M17 7 7 17'],
  },
  pencil: {
    paths: ['M15.8 4.2a2 2 0 0 1 2.8 2.8L8.4 17.2 4.5 18.5l1.3-3.9z'],
  },
};

export const Icon = memo(function Icon({ name, size: dim, color }: { name: IconName; size: number; color: string }) {
  const def = ICON_PATHS[name];
  const children: ReactNode[] = def.paths.map((d, i) =>
    createElement('path', {
      key: `p${i}`,
      d,
      fill: def.fill ? color : 'none',
      stroke: def.fill ? 'none' : color,
      strokeWidth: def.fill ? undefined : 2,
      strokeLinecap: 'round',
      strokeLinejoin: 'round',
    }),
  );
  if (def.circles) {
    def.circles.forEach(([cx, cy, r], i) => {
      children.push(createElement('circle', { key: `c${i}`, cx, cy, r, fill: color }));
    });
  }
  return createElement(
    'svg',
    {
      width: dim,
      height: dim,
      viewBox: '0 0 24 24',
      'aria-hidden': true,
      style: { display: 'block', flexShrink: 0 },
    },
    ...children,
  );
});

type ScreenProps = { children: ReactNode; nav?: ReactNode; centered?: boolean; compact?: boolean };

export function Screen({ children, nav, centered, compact }: ScreenProps) {
  const columnStyle: CSSProperties = {
    ...styles.column,
    ...(compact ? styles.compact : null),
    ...(centered ? styles.centered : null),
  };
  return (
    <div style={styles.page}>
      <div style={columnStyle}>{children}</div>
      {nav}
    </div>
  );
}

export const Title = memo(function Title({ children, subtitle }: { children: ReactNode; subtitle?: string }) {
  return (
    <div>
      <div style={styles.title}>{children}</div>
      {subtitle ? <div style={styles.subtitle}>{subtitle}</div> : null}
    </div>
  );
});

export const Body = memo(function Body({ children }: { children: ReactNode }) {
  return <div style={styles.body}>{children}</div>;
});

type ButtonProps = { label: string; onPress?: () => void; disabled?: boolean };

export const Button = memo(function Button({ label, onPress, disabled }: ButtonProps) {
  return (
    <button
      type="button"
      className="stk-btn"
      onClick={onPress}
      disabled={disabled}
      style={disabled ? { ...styles.glass, ...styles.button, ...styles.disabled } : { ...styles.glass, ...styles.button }}
    >
      <span style={styles.buttonText}>{label}</span>
    </button>
  );
});

export const Chip = memo(function Chip({ icon, label, onPress }: { icon: IconName; label: string; onPress: () => void }) {
  return (
    <button type="button" className="stk-btn" onClick={onPress} style={{ ...styles.active, ...styles.chip }}>
      <Icon name={icon} size={size.iconSmall} color={colors.text} />
      <span style={styles.label}>{label}</span>
    </button>
  );
});

type FieldProps = {
  label: string;
  value?: string;
  onChangeText?: (text: string) => void;
  onSubmitEditing?: () => void;
  maxLength?: number;
  multiline?: boolean;
  numberOfLines?: number;
  autoFocus?: boolean;
  inputMode?: 'none' | 'text' | 'tel' | 'url' | 'email' | 'numeric' | 'decimal' | 'search';
  autoComplete?: string;
  keyboardType?: string;
};

export function Field({
  label,
  value,
  onChangeText,
  onSubmitEditing,
  maxLength,
  multiline,
  numberOfLines,
  autoFocus,
  inputMode,
  autoComplete,
}: FieldProps) {
  const [focused, setFocused] = useState(false);
  const style: CSSProperties = {
    ...styles.glass,
    ...styles.input,
    ...(multiline ? styles.multiline : null),
    ...(focused ? styles.inputFocused : null),
  };

  if (multiline) {
    return (
      <textarea
        className="stk-input"
        aria-label={label}
        placeholder={label}
        value={value}
        rows={numberOfLines}
        maxLength={maxLength}
        autoFocus={autoFocus}
        style={style}
        onChange={(e) => onChangeText?.(e.target.value)}
        onFocus={() => setFocused(true)}
        onBlur={() => setFocused(false)}
      />
    );
  }

  return (
    <input
      className="stk-input"
      type="text"
      aria-label={label}
      placeholder={label}
      value={value}
      maxLength={maxLength}
      autoFocus={autoFocus}
      inputMode={inputMode}
      autoComplete={autoComplete}
      style={style}
      onChange={(e) => onChangeText?.(e.target.value)}
      onKeyDown={(e) => {
        if (e.key === 'Enter') onSubmitEditing?.();
      }}
      onFocus={() => setFocused(true)}
      onBlur={() => setFocused(false)}
    />
  );
}

export function Card({ label, children, right }: { label: string; children: ReactNode; right?: ReactNode }) {
  return (
    <div style={{ ...styles.glass, ...styles.card }}>
      <div style={styles.cardBody}>
        <div style={{ ...styles.label, ...styles.secondary }}>{label}</div>
        {children}
      </div>
      {right}
    </div>
  );
}

export const GlassCircle = memo(function GlassCircle({ icon }: { icon: IconName }) {
  return (
    <div style={{ ...styles.glass, ...styles.circle }}>
      <Icon name={icon} size={size.iconLarge} color={colors.text} />
    </div>
  );
});

type SegmentedProps<T extends string> = { options: readonly T[]; value: T; onChange: (value: T) => void };

export function SegmentedControl<T extends string>({ options, value, onChange }: SegmentedProps<T>) {
  return (
    <div role="tablist" style={{ ...styles.glass, ...styles.segmented }}>
      {options.map((o) => (
        <button
          key={o}
          type="button"
          role="tab"
          aria-selected={o === value}
          className="stk-btn"
          onClick={() => onChange(o)}
          style={o === value ? { ...styles.segment, ...styles.active } : styles.segment}
        >
          <span style={styles.buttonText}>{o}</span>
        </button>
      ))}
    </div>
  );
}

export const MenuRow = memo(function MenuRow({
  icon,
  label,
  onPress,
}: {
  icon: IconName;
  label: string;
  onPress: () => void;
}) {
  return (
    <button type="button" className="stk-btn" onClick={onPress} style={{ ...styles.glass, ...styles.menuRow }}>
      <span style={styles.menuRowLeft}>
        <Icon name={icon} size={size.icon} color={colors.text} />
        <span style={styles.body}>{label}</span>
      </span>
      <Icon name="chevron-forward" size={size.icon} color={colors.text} />
    </button>
  );
});

export type Tab = 'home' | 'group' | 'connect';

const tabs: { key: Tab; label: string; icon: IconName }[] = [
  { key: 'home', label: 'Home', icon: 'home' },
  { key: 'group', label: 'Group', icon: 'people' },
  { key: 'connect', label: 'Connect', icon: 'wifi' },
];

export const BottomNav = memo(function BottomNav({ active, onChange }: { active: Tab; onChange: (tab: Tab) => void }) {
  return (
    <div role="tablist" style={{ ...styles.glass, ...styles.nav }}>
      {tabs.map((t) => (
        <button
          key={t.key}
          type="button"
          role="tab"
          aria-selected={t.key === active}
          className="stk-btn"
          onClick={() => onChange(t.key)}
          style={t.key === active ? { ...styles.navItem, ...styles.active } : styles.navItem}
        >
          <Icon name={t.icon} size={size.icon} color={colors.text} />
          <span style={styles.navLabel}>{t.label}</span>
        </button>
      ))}
    </div>
  );
});

export const ErrorText = memo(function ErrorText({ message }: { message: string | null }) {
  return message ? <div style={{ ...styles.body, ...styles.error }}>{message}</div> : null;
});

const styles: Record<string, CSSProperties> = {
  page: {
    minHeight: '100dvh',
    width: '100%',
    backgroundImage: gradients.background,
    display: 'flex',
    flexDirection: 'column',
    alignItems: 'center',
    paddingLeft: space.m,
    paddingRight: space.m,
    boxSizing: 'border-box',
    overflowY: 'auto',
  },
  column: {
    flexGrow: 1,
    width: '100%',
    maxWidth: size.maxWidth,
    display: 'flex',
    flexDirection: 'column',
    alignItems: 'center',
    paddingTop: space.contentTop,
    gap: space.l,
    boxSizing: 'border-box',
  },
  centered: { justifyContent: 'center', paddingTop: 0 },
  compact: { paddingTop: 64, gap: space.m },
  menuRow: {
    width: size.input,
    maxWidth: '100%',
    height: size.control,
    paddingLeft: 22,
    paddingRight: 20,
    display: 'flex',
    flexDirection: 'row',
    alignItems: 'center',
    justifyContent: 'space-between',
  },
  menuRowLeft: {
    display: 'flex',
    flexDirection: 'row',
    alignItems: 'center',
    gap: 14,
  },
  glass: {
    backgroundColor: colors.glass,
    border: `${layout.borderWidth}px solid ${colors.glassBorder}`,
    borderRadius: radius.pill,
    boxSizing: 'border-box',
  },
  active: {
    backgroundColor: colors.glassActive,
    border: `${layout.borderWidth}px solid ${colors.glassBorder}`,
    borderRadius: radius.pill,
    boxSizing: 'border-box',
  },
  title: { ...font.title, color: colors.text, textAlign: 'center' },
  subtitle: { ...font.subtitle, color: colors.textSecondary, textAlign: 'center' },
  body: { ...font.body, color: colors.text },
  label: { ...font.label, color: colors.text },
  secondary: { color: colors.textSecondary },
  error: { color: colors.error, textAlign: 'center' },
  input: {
    ...font.body,
    color: colors.text,
    width: size.input,
    maxWidth: '100%',
    height: size.control,
    paddingLeft: space.inputInset,
    paddingRight: space.inputInset,
    outline: 'none',
    boxSizing: 'border-box',
  },
  multiline: {
    height: 'auto',
    paddingTop: space.m,
    paddingBottom: space.m,
    borderRadius: radius.card,
    resize: 'vertical',
  },
  inputFocused: { borderColor: colors.focusBorder },
  button: {
    width: size.button,
    height: size.control,
    display: 'flex',
    alignItems: 'center',
    justifyContent: 'center',
  },
  buttonText: { ...font.button, color: colors.text },
  disabled: { opacity: layout.disabledOpacity },
  chip: {
    display: 'flex',
    flexDirection: 'row',
    alignItems: 'center',
    gap: space.xs,
    paddingLeft: space.m,
    paddingRight: space.m,
    paddingTop: space.s,
    paddingBottom: space.s,
  },
  card: {
    display: 'flex',
    flexDirection: 'row',
    alignItems: 'center',
    width: size.input,
    maxWidth: '100%',
    padding: space.card,
    borderRadius: radius.card,
  },
  cardBody: {
    flex: 1,
    display: 'flex',
    flexDirection: 'column',
    gap: space.s,
  },
  circle: {
    width: size.circle,
    height: size.circle,
    borderRadius: size.circle / 2,
    display: 'flex',
    alignItems: 'center',
    justifyContent: 'center',
  },
  segmented: {
    display: 'flex',
    flexDirection: 'row',
    width: size.input,
    maxWidth: '100%',
    height: size.control,
    padding: space.xs,
  },
  segment: {
    flex: 1,
    display: 'flex',
    alignItems: 'center',
    justifyContent: 'center',
    border: '1px solid transparent',
    borderRadius: radius.pill,
  },
  nav: {
    display: 'flex',
    flexDirection: 'row',
    padding: space.xs,
    marginTop: space.l,
    marginBottom: space.navBottom,
  },
  navItem: {
    width: size.navItemWidth,
    height: size.navItemHeight,
    display: 'flex',
    flexDirection: 'column',
    alignItems: 'center',
    justifyContent: 'center',
    border: '1px solid transparent',
    borderRadius: radius.pill,
  },
  navLabel: { ...font.nav, color: colors.text },
};
