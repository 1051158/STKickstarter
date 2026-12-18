import type { TextStyle } from 'react-native';

export const colors = {
  background: '#070939',
  text: '#FFFFFF',
  textSecondary: '#B8B8CC',
  placeholder: 'rgba(255, 255, 255, 0.55)',
  error: '#FFB4B4',
  glass: 'rgba(251, 252, 253, 0.16)',
  glassMuted: 'rgba(251, 252, 253, 0.08)',
  glassActive: 'rgba(251, 252, 253, 0.26)',
  glassBorder: 'rgba(255, 255, 255, 0.2)',
  badge: 'rgba(20, 18, 80, 0.85)',
  focusBorder: 'rgba(255, 255, 255, 0.7)',
  danger: '#FF4B6E',
  dangerBg: 'rgba(255, 75, 110, 0.14)',
  dangerBorder: 'rgba(255, 75, 110, 0.55)',
  defaultAvatar: '#7C6CE8',
};

export const gradients = {
  background: [
    'radial-gradient(70% 35% at 0% 38%, rgba(30, 60, 230, 0.9) 0%, rgba(30, 60, 230, 0) 100%)',
    'radial-gradient(60% 35% at 100% 42%, rgba(115, 8, 200, 0.9) 0%, rgba(115, 8, 200, 0) 100%)',
    'radial-gradient(80% 30% at 50% 0%, rgba(70, 10, 150, 0.8) 0%, rgba(70, 10, 150, 0) 100%)',
    'linear-gradient(180deg, #160c5c 0%, #2a2590 45%, #0b0a4c 78%, #070939 100%)',
  ].join(', '),
};

export const space = {
  xs: 4,
  s: 8,
  m: 16,
  card: 20,
  inputInset: 27,
  l: 32,
  contentTop: 48,
};

export const radius = {
  pill: 32,
  card: 24,
};

export const size = {
  maxWidth: 393,
  input: 320,
  control: 58,
  presetRow: 52,
  button: 175,
  circle: 132,
  avatar: 116,
  avatarSmall: 40,
  avatarBadge: 34,
  wheel: 216,
  wheelDot: 28,
  iconSmall: 14,
  icon: 20,
  iconLarge: 56,
  touch: 44,
};

export const font = {
  title: { fontSize: 40, lineHeight: 48 },
  heading: { fontSize: 28, lineHeight: 34 },
  subtitle: { fontSize: 15, lineHeight: 20 },
  body: { fontSize: 16, lineHeight: 21 },
  button: { fontSize: 16, lineHeight: 21, fontWeight: '600' },
  label: { fontSize: 13, lineHeight: 17 },
  pin: { fontSize: 28, lineHeight: 34, fontWeight: '700', fontVariant: ['tabular-nums'] },
} satisfies Record<string, TextStyle>;

export const layout = {
  borderWidth: 1,
  disabledOpacity: 0.4,
  pressedOpacity: 0.7,
};
