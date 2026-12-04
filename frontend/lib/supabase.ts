import { createClient } from '@supabase/supabase-js';

const url = process.env.EXPO_PUBLIC_SUPABASE_URL;
const key = process.env.EXPO_PUBLIC_SUPABASE_PUBLISHABLE_KEY;

if (!url || !key) {
  throw new Error(
    'Missing EXPO_PUBLIC_SUPABASE_URL or EXPO_PUBLIC_SUPABASE_PUBLISHABLE_KEY. Copy .env.example to .env.local and fill them in.',
  );
}

export const supabase = createClient(url, key);

export type Room = {
  id: string;
  name: string;
  pin: string;
  created_by: string;
  created_at: string;
  group_id: string; // radio group for the boards: 8 hex characters, uppercase
  group_key: string; // its AES key: 32 hex characters
  presets: string[]; // quick messages for the boards: 1 to 8, each 1 to 26 printable ASCII characters
};

export type Member = {
  user_id: string;
  display_name: string;
  joined_at: string;
  device_id: string | null; // the member's board, as in Buddy-<ID>
};

export async function ensureUserId(): Promise<string> {
  const { data } = await supabase.auth.getSession();
  if (data.session) return data.session.user.id;
  const { data: signIn, error } = await supabase.auth.signInAnonymously();
  if (error || !signIn.user) throw error ?? new Error('Sign-in failed.');
  return signIn.user.id;
}
