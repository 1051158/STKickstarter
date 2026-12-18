// What the app remembers on the phone. Secrets (session, group key, the Vindje's secret) go to the Keychain on iOS and
// the Keystore on Android, the rest to localStorage.
import 'expo-sqlite/localStorage/install';
import * as SecureStore from 'expo-secure-store';

type Storage = { getItem(key: string): string | null; setItem(key: string, value: string): void };

function read<T>(storage: Storage, key: string): T | null {
  try {
    const raw = storage.getItem(key);
    return raw ? (JSON.parse(raw) as T) : null;
  } catch {
    return null; // damaged or unreadable: start again
  }
}

export const load = <T>(key: string) => read<T>(localStorage, key);
export const save = (key: string, value: unknown) => localStorage.setItem(key, JSON.stringify(value));

export const loadSecret = <T>(key: string) => read<T>(SecureStore, key);
export const saveSecret = (key: string, value: unknown) =>
  SecureStore.setItem(key, JSON.stringify(value), { keychainAccessible: SecureStore.AFTER_FIRST_UNLOCK_THIS_DEVICE_ONLY });
