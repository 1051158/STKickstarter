import { colors } from '../theme';
import { load, save } from './store';

const PROFILE_KEY = 'stk-profile-v1';
const PRESETS_KEY = 'stk-local-presets-v1';

export const NAME_LEN = 12; // what fits on the Vindje

const DEFAULT_PRESETS = ['Waar ben je?', 'Kom naar mij', 'Wacht op mij', 'Alles goed', 'Bij de bar', 'Ga naar huis'];

export type UserProfile = { displayName: string; color: string };

export const newProfile = (displayName: string): UserProfile => ({ displayName, color: colors.defaultAvatar });
export const loadProfile = () => load<UserProfile>(PROFILE_KEY);
export const saveProfile = (profile: UserProfile) => save(PROFILE_KEY, profile);

// The quick messages of someone who is not in a group yet.
export const loadLocalPresets = () => load<string[]>(PRESETS_KEY) ?? DEFAULT_PRESETS;
export const saveLocalPresets = (presets: string[]) => save(PRESETS_KEY, presets);

export function hexToRgba(hex: string, alpha: number): string {
  const n = parseInt(hex.slice(1), 16);
  return `rgba(${n >> 16}, ${(n >> 8) & 255}, ${n & 255}, ${alpha})`;
}
