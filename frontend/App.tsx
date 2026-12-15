import { ReactNode, useCallback, useEffect, useState } from 'react';
import { loadProfile, saveProfile, UserProfile } from './lib/profile';
import { ensureUserId, fetchLatestRoomWithMembers, Member, Room } from './lib/supabase';
import AccountScreen from './screens/AccountScreen';
import ConnectDeviceScreen from './screens/ConnectDeviceScreen';
import GroupsScreen from './screens/GroupsScreen';
import HomeScreen from './screens/HomeScreen';
import PresetMessagesScreen from './screens/PresetMessagesScreen';
import RoomScreen from './screens/RoomScreen';
import UserManualScreen from './screens/UserManualScreen';
import WelcomeScreen from './screens/WelcomeScreen';
import { colors } from './theme';
import { Body, BottomNav, ErrorText, Screen, Tab } from './ui';

type HomeView = 'menu' | 'account' | 'presets' | 'manual';

export default function App() {
  const [userId, setUserId] = useState<string | null>(null);
  const [tab, setTab] = useState<Tab>('home');
  const [homeView, setHomeView] = useState<HomeView>('menu');
  const [room, setRoom] = useState<Room | null>(null);
  const [initialMembers, setInitialMembers] = useState<Member[] | null>(null);
  const [profile, setProfile] = useState<UserProfile | null>(() => loadProfile());
  const [error, setError] = useState<string | null>(null);

  useEffect(() => {
    (async () => {
      const id = await ensureUserId();
      const latest = await fetchLatestRoomWithMembers();
      if (latest) {
        setRoom(latest.room);
        setInitialMembers(latest.members);
        const me = latest.members.find((m) => m.user_id === id);
        if (me?.display_name) {
          setProfile((prev) => {
            if (prev) return prev;
            const next = { displayName: me.display_name, color: colors.defaultAvatar };
            saveProfile(next);
            return next;
          });
        }
      }
      setUserId(id);
    })().catch((e: Error) => setError(e.message));
  }, []);

  const handleTabChange = useCallback((nextTab: Tab) => {
    setTab(nextTab);
    if (nextTab === 'home') setHomeView('menu');
  }, []);

  const handlePresetsUpdated = useCallback((presets: string[]) => {
    setRoom((prev) => (prev ? { ...prev, presets } : prev));
  }, []);

  if (!userId) {
    return (
      <Screen centered>
        {error ? <ErrorText message={error} /> : <Body>Loading...</Body>}
      </Screen>
    );
  }

  if (!profile) {
    return (
      <Screen centered>
        <WelcomeScreen
          onSubmit={(name) => {
            const next: UserProfile = { displayName: name, color: colors.defaultAvatar };
            saveProfile(next);
            setProfile(next);
            setTab('home');
            setHomeView('menu');
          }}
        />
      </Screen>
    );
  }

  let content: ReactNode;
  let centered = false;
  let compact = false;

  if (tab === 'connect') {
    content = (
      <ConnectDeviceScreen
        room={room}
        userId={userId}
        displayName={profile.displayName}
        onJoinGroup={() => setTab('group')}
      />
    );
  } else if (tab === 'group') {
    if (room) {
      content = (
        <RoomScreen
          room={room}
          userId={userId}
          initialMembers={initialMembers}
          onPresetsChanged={handlePresetsUpdated}
          onLeft={() => {
            setRoom(null);
            setInitialMembers(null);
          }}
        />
      );
    } else {
      content = (
        <GroupsScreen
          displayName={profile.displayName}
          onOpened={(opened, created) => {
            setRoom(opened);
            setInitialMembers(
              created
                ? [{ user_id: userId, display_name: profile.displayName, joined_at: new Date().toISOString(), device_id: null }]
                : null,
            );
          }}
        />
      );
    }
  } else if (homeView === 'account') {
    centered = true;
    content = (
      <AccountScreen
        displayName={profile.displayName}
        avatarColor={profile.color}
        onSave={(displayName, color) => {
          const next: UserProfile = { displayName, color };
          saveProfile(next);
          setProfile(next);
          setHomeView('menu');
        }}
        onClose={() => setHomeView('menu')}
      />
    );
  } else if (homeView === 'presets') {
    compact = true;
    content = (
      <PresetMessagesScreen
        key={room?.id ?? 'local'}
        room={room}
        onPresetsUpdated={handlePresetsUpdated}
      />
    );
  } else if (homeView === 'manual') {
    compact = true;
    content = <UserManualScreen onBack={() => setHomeView('menu')} />;
  } else {
    content = (
      <HomeScreen
        displayName={profile.displayName}
        avatarColor={profile.color}
        onOpenAccount={() => setHomeView('account')}
        onOpenGroups={() => setTab('group')}
        onOpenPresets={() => setHomeView('presets')}
        onOpenManual={() => setHomeView('manual')}
      />
    );
  }

  return (
    <Screen centered={centered} compact={compact} nav={<BottomNav active={tab} onChange={handleTabChange} />}>
      {content}
    </Screen>
  );
}
