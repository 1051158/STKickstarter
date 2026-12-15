import { colors } from '../theme';

const PROFILE_KEY = 'stk-profile-v1';
const PRESETS_KEY = 'stk-local-presets-v1';

export const DEFAULT_PRESETS = [
  'Waar ben je?',
  'Kom naar mij',
  'Wacht op mij',
  'Alles goed',
  'Bij de bar',
  'Ga naar huis',
];

export type UserProfile = {
  displayName: string;
  color: string;
};

export function loadProfile(): UserProfile | null {
  if (typeof localStorage === 'undefined') return null;
  try {
    const raw = localStorage.getItem(PROFILE_KEY);
    if (!raw) return null;
    const parsed = JSON.parse(raw) as Partial<UserProfile>;
    if (typeof parsed.displayName === 'string' && parsed.displayName.trim()) {
      return {
        displayName: parsed.displayName.trim(),
        color: typeof parsed.color === 'string' && /^#[0-9a-fA-F]{6}$/.test(parsed.color)
          ? parsed.color
          : colors.defaultAvatar,
      };
    }
  } catch {
    // ignore corrupt storage
  }
  return null;
}

export function saveProfile(profile: UserProfile): void {
  if (typeof localStorage === 'undefined') return;
  try {
    localStorage.setItem(PROFILE_KEY, JSON.stringify(profile));
  } catch {
    // ignore storage quota/private-mode errors
  }
}

export function loadLocalPresets(): string[] {
  if (typeof localStorage === 'undefined') return DEFAULT_PRESETS;
  try {
    const raw = localStorage.getItem(PRESETS_KEY);
    if (!raw) return DEFAULT_PRESETS;
    const parsed = JSON.parse(raw) as unknown;
    if (Array.isArray(parsed) && parsed.length > 0 && parsed.every((x) => typeof x === 'string')) {
      return parsed;
    }
  } catch {
    // ignore corrupt storage
  }
  return DEFAULT_PRESETS;
}

export function saveLocalPresets(presets: string[]): void {
  if (typeof localStorage === 'undefined') return;
  try {
    localStorage.setItem(PRESETS_KEY, JSON.stringify(presets));
  } catch {
    // ignore storage quota/private-mode errors
  }
}

export function hexToRgba(hex: string, alpha: number): string {
  const clean = hex.replace('#', '');
  if (clean.length !== 6) return `rgba(124, 108, 232, ${alpha})`;
  const r = parseInt(clean.slice(0, 2), 16);
  const g = parseInt(clean.slice(2, 4), 16);
  const b = parseInt(clean.slice(4, 6), 16);
  return `rgba(${r}, ${g}, ${b}, ${alpha})`;
}
