import { Share } from 'react-native';
import { t } from './i18n';
import type { Room } from './supabase';

// The page in invite/index.html. It opens the app, or shows the name and PIN when the app isn't there. Name and PIN
// stand behind the #, so they never reach the server.
const INVITE_PAGE = process.env.EXPO_PUBLIC_INVITE_PAGE;

export const inviteQuery = (room: Pick<Room, 'name' | 'pin'>) =>
  `name=${encodeURIComponent(room.name)}&pin=${encodeURIComponent(room.pin)}`;

export function shareInvite(room: Room) {
  const link = INVITE_PAGE ? `${INVITE_PAGE}#${inviteQuery(room)}` : `vindje://join?${inviteQuery(room)}`;
  return Share.share({ message: t.invite.message(room.name, room.pin, link) });
}
